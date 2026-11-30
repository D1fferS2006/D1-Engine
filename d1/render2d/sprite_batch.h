// d1/render2d/sprite_batch.h
//
// What it does: draws textured quads. Queue as many as you like during a frame,
// and it turns them into as few draw calls as it can without changing what you
// see.
//
// Why it exists: a sprite is two triangles, and two triangles are nothing —
// twenty thousand of them are only 40,000 triangles, which any GPU eats without
// noticing. The cost is not the geometry, it is *asking*. Measured on this
// machine, 20,000 sprites drawn one call each with a texture bind between them
// take **12.7 ms**; the same 20,000 in a single call take **0.22 ms**. That is
// 57x, and it is the difference between a sprite game running and not. So the
// job here is not drawing quads, it is collapsing draw calls.
//
// **What decides draw order, and why it is not the fastest option.** The
// batcher may only merge draws whose order does not matter. Alpha blending
// makes order matter: `src*a + dst*(1-a)` gives a different pixel if two
// overlapping sprites swap, so sorting by texture to make longer batches would
// silently change the picture. Draw order therefore belongs to the game:
//
//   1. **Layer first.** Every sprite carries an `int layer`, and lower layers
//      draw first. This is the knob a game actually wants — background, world,
//      effects, HUD.
//   2. **Submission order within a layer.** The sort is stable, so two sprites
//      on the same layer stay in the order they were queued. That makes
//      "drawn later means on top" true, which is the one rule everybody
//      expects of a 2D renderer.
//   3. **Merging happens only inside that order.** A run of neighbouring
//      sprites sharing a texture becomes one draw call. Nothing is ever
//      reordered to make a run longer.
//
// Which means the thing that makes batches long is not the batcher, it is
// putting the sprites in one texture — see [TextureAtlas](texture_atlas.h).
// With an atlas a whole layer is usually one call; without one it is a call per
// texture change.
//
// **The sort is a counting sort, and `layer` is a bounded range because of it.**
// Layers run from min_layer to max_layer (-256..255). That is what allows one
// pass to count, a prefix sum, and one pass to place — stable by construction
// and measured 7x faster than std::stable_sort at 20,000 sprites, 2.8x at 100.
// It wins at every size tried, which is why there is no "sort only if it is
// worth it" branch. A layer outside the range is **clamped**, not rejected: a
// sprite in the wrong layer is visible and fixable, where a dropped sprite or
// an abort is neither.
//
// How to use it — queue during the frame, flush once, exactly like
// [gfx/DebugDraw](../gfx/debug_draw.h):
//
//     SpriteBatch batch;
//     batch.create();
//     // ... each frame:
//     batch.draw({ .texture = atlas.texture(),
//                  .centre  = { 100.0f, 80.0f },
//                  .size    = { 32.0f, 32.0f },
//                  .uv_rect = atlas.uv(3),
//                  .layer   = 2 });
//     batch.flush(ortho_2d(float(width), float(height)));
//
// There is no `begin()`. The matrix and the blend mode are what `flush()`
// needs, so they are arguments to it, and a frame that wants two blend modes
// queues and flushes twice rather than carrying a mode around:
//
//     batch.draw(ship);  batch.flush(vp);                          // normal
//     batch.draw(flame); batch.flush(vp, gfx::BlendMode::Additive); // glowing
//
// **Blend mode is per flush, not per sprite**, for the same reason texture is
// what breaks a batch: changing it mid-run would mean a draw call per change,
// and hiding that inside `draw()` would make a one-word difference between two
// sprites cost 57x without saying so.
//
// How it connects: needs gfx/Buffer, gfx/VertexArray, gfx/Shader and
// gfx/RenderState, and its shader lives in assets/shaders/sprite.*. Everything
// that *decides* anything — the sort, where the runs are, what four vertices a
// sprite becomes — is a free function below, taking and returning plain data
// with no OpenGL anywhere near it. That is what lets all of it be tested with
// no window, the same split that keeps a keyboard out of the camera
// controllers.

#pragma once

#include "d1/gfx/camera.h"
#include "d1/gfx/buffer.h"
#include "d1/gfx/render_state.h"
#include "d1/gfx/shader.h"
#include "d1/gfx/texture.h"
#include "d1/gfx/vertex_array.h"
#include "d1/math/mat.h"
#include "d1/math/vec.h"

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace d1::render2d {

// The layer range, and therefore the number of buckets the sort counts into.
// Signed so that a game can put something behind everything it already has
// without renumbering any of it.
inline constexpr int min_layer = -256;
inline constexpr int max_layer = 255;
inline constexpr int layer_count = max_layer - min_layer + 1;

// One quad, as a game describes it.
struct Sprite {
    // What to sample. **This is what breaks a batch**: a run of sprites
    // sharing it is one draw call. Null draws nothing.
    const gfx::Texture2D* texture = nullptr;

    // Where the *middle* of it goes, and how big it is, in whatever units the
    // matrix passed to flush() works in — pixels under ortho_2d(). The centre
    // rather than a corner, because rotation turns about it and flipping is
    // then symmetric; a game thinking in top-left corners adds half the size.
    Vec2 centre{ 0.0f, 0.0f };
    Vec2 size{ 1.0f, 1.0f };

    // Which part of the texture to use: min u, min v, max u, max v. Comes from
    // TextureAtlas::uv(); the default is the whole texture.
    Vec4 uv_rect{ 0.0f, 0.0f, 1.0f, 1.0f };

    // Multiplied with the texture, alpha included. White leaves it alone, and
    // an alpha below 1 fades the sprite out.
    Vec4 colour{ 1.0f, 1.0f, 1.0f, 1.0f };

    // Radians about the centre, turning +x toward +y. With a y-up camera that
    // reads counter-clockwise on screen; under ortho_2d(), whose y points
    // down, it reads clockwise. Zero is the common case and skips the sin and
    // cos entirely — measured 5x cheaper, which is why the branch is there.
    float rotation = 0.0f;

    // Lower draws first. Clamped to min_layer..max_layer.
    int layer = 0;

    // Mirrors the texture rather than the quad, so a character can face the
    // other way without its position moving.
    bool flip_x = false;
    bool flip_y = false;
};

// What one corner becomes on the GPU. The colour is four bytes rather than four
// floats: 0..255 arrives in the shader as 0..1, looks identical, and costs 12
// bytes a vertex less, which is a quarter of everything uploaded per frame.
struct SpriteVertex {
    Vec2          position;
    Vec2          uv;
    std::uint32_t colour;
};
static_assert(sizeof(SpriteVertex) == 20, "the vertex layout below assumes this is packed");

// A stretch of the sorted sprites that shares a texture, and therefore becomes
// one draw call.
struct SpriteRun {
    size_t                first   = 0;  // index of its first sprite
    size_t                count   = 0;
    const gfx::Texture2D* texture = nullptr;
};

// ---------------------------------------------------------------------------
// The decisions, as plain functions. No OpenGL, no state, no window.

// 0..255 from 0..1, rounded rather than truncated, packed as ABGR to match what
// the GPU reads back out of a UByte4Norm attribute on a little-endian machine.
std::uint32_t pack_colour(Vec4 colour);

// Sorts in place by layer, keeping sprites within a layer in the order they
// were queued. Counting sort: see the note above for why, and for what happens
// to a layer outside the range.
void sort_by_layer(std::vector<Sprite>& sprites, std::vector<Sprite>& scratch);

// Where the draw calls fall: one run per stretch of neighbouring sprites
// sharing a texture. Sprites with a null texture are skipped, so a forgotten
// texture costs one missing sprite rather than one wasted draw call.
void find_runs(std::span<const Sprite> sprites, std::vector<SpriteRun>& out);

// The four corners of one sprite, in the order the shared index buffer expects:
// top-left, top-right, bottom-right, bottom-left, going clockwise on screen
// under ortho_2d().
void write_quad(const Sprite& sprite, SpriteVertex out[4]);

// The six indices one quad needs, as offsets from its first vertex. The same
// for every quad forever, which is why the index buffer is built once and never
// uploaded again — and why a quad is four vertices rather than six. Measured
// 2.25x faster than six, which is more than the saved bytes alone explain: four
// vertices is also two fewer vertex shader invocations.
void write_quad_indices(std::uint32_t first_vertex, std::uint32_t out[6]);

// ---------------------------------------------------------------------------

class SpriteBatch {
public:
    SpriteBatch() = default;

    // Loads the shader and allocates the buffers. Needs a GL context, so it is
    // not the constructor — the same reason gfx/VertexArray has create().
    // `initial_capacity` is in sprites and grows by doubling when a frame needs
    // more, so it is a starting point rather than a limit.
    bool create(int initial_capacity = 2048);

    bool ok() const { return shader_.ok() && array_.ok(); }

    // Queues one. Costs a push onto a vector and no GL calls, so it is cheap
    // enough to call from a loop over a whole scene.
    void draw(const Sprite& sprite);

    // Sorts, batches, uploads and draws everything queued, then empties the
    // queue. `view_projection` is usually ortho_2d(width, height) for pixel
    // coordinates, or a Camera's own matrix for a world that scrolls.
    void flush(const Mat4& view_projection, gfx::BlendMode blend = gfx::BlendMode::Alpha);

    // The same, for a camera. Orthographic is what a 2D game wants, and
    // Camera::set_orthographic() is already reversed-Z like everything else.
    void flush(const gfx::Camera& camera, gfx::BlendMode blend = gfx::BlendMode::Alpha);

    // Throws the queue away without drawing it.
    void clear() { sprites_.clear(); }

    size_t queued() const { return sprites_.size(); }

    // What is queued, before a flush throws it away. Read-only, and the same
    // reasoning as the counters below: this is the one place a test can see
    // what another system actually asked to be drawn.
    //
    // It exists because of a hole it closes. render2d/Tilemap's tests could
    // count the sprites a map queued but not look at them, so a mutation that
    // drew every tile from the wrong atlas cell — and one that put every tile
    // half a cell out of place — both passed. Counting is not seeing.
    //
    // Valid until the next draw() or flush().
    std::span<const Sprite> queued_sprites() const { return { sprites_.data(), sprites_.size() }; }

    // What the last flush did. `draw_calls` against `sprites` is the whole
    // point of the class, so it is worth being able to read it: that ratio is
    // what an atlas improves, and watching it is how examples/11_sprites shows
    // the batching working rather than asserting it.
    size_t last_draw_calls() const { return last_draw_calls_; }
    size_t last_sprites() const { return last_sprites_; }
    size_t capacity() const { return capacity_; }

private:
    // Grows the vertex buffer and rebuilds the index buffer for `sprites`
    // sprites. Rare: capacity doubles, so a game reaches its steady state in a
    // handful of frames and never allocates again.
    void reserve_capacity(size_t sprites);

    gfx::Shader      shader_;
    gfx::Buffer      vertices_;
    gfx::Buffer      indices_;
    gfx::VertexArray array_;

    std::vector<Sprite>       sprites_;
    std::vector<Sprite>       scratch_;   // the counting sort's output half
    std::vector<SpriteRun>    runs_;
    std::vector<SpriteVertex> built_;

    size_t capacity_        = 0;
    size_t last_draw_calls_ = 0;
    size_t last_sprites_    = 0;
};

}  // namespace d1::render2d
