#include "d1/render2d/sprite_batch.h"

#include "d1/core/file.h"
#include "d1/core/log.h"
#include "d1/math/scalar.h"

#include <glad/gl.h>

#include <array>
#include <cmath>

namespace d1::render2d {
namespace {

gfx::VertexLayout sprite_layout() {
    gfx::VertexLayout layout;
    layout.add(0, gfx::AttribType::Vec2)        // position
          .add(1, gfx::AttribType::Vec2)        // uv
          .add(2, gfx::AttribType::UByte4Norm); // colour
    return layout;
}

// Which counting-sort bucket a layer falls in. Clamped rather than rejected —
// see the header.
int bucket_of(int layer) {
    if (layer < min_layer) return 0;
    if (layer > max_layer) return layer_count - 1;
    return layer - min_layer;
}

std::uint8_t to_byte(float value) {
    const float clamped = clamp(value, 0.0f, 1.0f);
    // Rounded, not truncated: 1.0f * 255 is 255 either way, but 0.5f * 255 is
    // 127.5, and truncating makes mid grey darker than half of white.
    return static_cast<std::uint8_t>(clamped * 255.0f + 0.5f);
}

// The state every sprite draw wants. Depth testing is *off*: 2D order is the
// order the sprites are in, which is what the layer sort decided, so the depth
// buffer has no opinion to offer — and with it off, the engine's reversed-Z
// convention does not enter into any of this. Culling is off because a quad has
// no inside, and a sprite given a negative size winds the other way round.
gfx::RenderState sprite_state(gfx::BlendMode blend) {
    gfx::RenderState state;
    state.depth_test  = gfx::DepthTest::Off;
    state.depth_write = false;
    state.cull        = gfx::CullMode::None;
    state.blend       = blend;
    return state;
}

}  // namespace

// ---------------------------------------------------------------- decisions

std::uint32_t pack_colour(Vec4 colour) {
    // Little-endian, so the four bytes land in memory as r, g, b, a — which is
    // the order a four-component UByte4Norm attribute reads them back in.
    return static_cast<std::uint32_t>(to_byte(colour.x))
         | static_cast<std::uint32_t>(to_byte(colour.y)) << 8
         | static_cast<std::uint32_t>(to_byte(colour.z)) << 16
         | static_cast<std::uint32_t>(to_byte(colour.w)) << 24;
}

void sort_by_layer(std::vector<Sprite>& sprites, std::vector<Sprite>& scratch) {
    if (sprites.size() < 2) return;

    // One extra bucket at the front, so the prefix sum below turns counts into
    // *start* offsets without a separate shift.
    std::array<int, static_cast<size_t>(layer_count) + 1> counts{};
    for (const Sprite& sprite : sprites) {
        ++counts[static_cast<size_t>(bucket_of(sprite.layer)) + 1];
    }
    for (size_t bucket = 1; bucket < counts.size(); ++bucket) {
        counts[bucket] += counts[bucket - 1];
    }

    // Placing forwards is what makes this stable: two sprites in one layer are
    // written in the order they are read, so the later one stays later and
    // therefore still draws on top.
    scratch.resize(sprites.size());
    for (const Sprite& sprite : sprites) {
        const size_t bucket = static_cast<size_t>(bucket_of(sprite.layer));
        scratch[static_cast<size_t>(counts[bucket]++)] = sprite;
    }
    sprites.swap(scratch);
}

void find_runs(std::span<const Sprite> sprites, std::vector<SpriteRun>& out) {
    out.clear();

    for (size_t i = 0; i < sprites.size(); ++i) {
        const gfx::Texture2D* texture = sprites[i].texture;
        if (texture == nullptr) continue;

        // A run has to be *neighbouring* sprites as well as matching ones. The
        // second half of this test is what a skipped null sprite trips: it ends
        // the run rather than letting one span the hole, because the vertices
        // for the sprites either side of it are no longer adjacent.
        const bool extends = !out.empty() && out.back().texture == texture
                          && out.back().first + out.back().count == i;
        if (extends) {
            ++out.back().count;
        } else {
            out.push_back({ i, 1, texture });
        }
    }
}

void write_quad(const Sprite& sprite, SpriteVertex out[4]) {
    const float half_width  = sprite.size.x * 0.5f;
    const float half_height = sprite.size.y * 0.5f;

    float u0 = sprite.uv_rect.x;
    float v0 = sprite.uv_rect.y;
    float u1 = sprite.uv_rect.z;
    float v1 = sprite.uv_rect.w;
    // Flipping swaps the texture coordinates and leaves the corners where they
    // are, so a sprite that turns around does not also move.
    if (sprite.flip_x) std::swap(u0, u1);
    if (sprite.flip_y) std::swap(v0, v1);

    const std::uint32_t colour = pack_colour(sprite.colour);

    if (sprite.rotation == 0.0f) {
        // The common case, and worth its own path: measured 5x cheaper than
        // taking a sin and a cos of zero twenty thousand times.
        const float x0 = sprite.centre.x - half_width;
        const float y0 = sprite.centre.y - half_height;
        const float x1 = sprite.centre.x + half_width;
        const float y1 = sprite.centre.y + half_height;

        out[0] = { { x0, y0 }, { u0, v0 }, colour };
        out[1] = { { x1, y0 }, { u1, v0 }, colour };
        out[2] = { { x1, y1 }, { u1, v1 }, colour };
        out[3] = { { x0, y1 }, { u0, v1 }, colour };
        return;
    }

    const float cosine = std::cos(sprite.rotation);
    const float sine   = std::sin(sprite.rotation);
    const auto  corner = [&](float dx, float dy) {
        return Vec2{ sprite.centre.x + dx * cosine - dy * sine,
                     sprite.centre.y + dx * sine + dy * cosine };
    };

    out[0] = { corner(-half_width, -half_height), { u0, v0 }, colour };
    out[1] = { corner(half_width, -half_height), { u1, v0 }, colour };
    out[2] = { corner(half_width, half_height), { u1, v1 }, colour };
    out[3] = { corner(-half_width, half_height), { u0, v1 }, colour };
}

void write_quad_indices(std::uint32_t first_vertex, std::uint32_t out[6]) {
    out[0] = first_vertex + 0;
    out[1] = first_vertex + 1;
    out[2] = first_vertex + 2;
    out[3] = first_vertex + 2;
    out[4] = first_vertex + 3;
    out[5] = first_vertex + 0;
}

// ------------------------------------------------------------- the batcher

bool SpriteBatch::create(int initial_capacity) {
    shader_ = gfx::Shader::from_files(asset_path("shaders/sprite.vert"),
                                      asset_path("shaders/sprite.frag"));
    if (!shader_.ok()) {
        log_error("sprite batch: shader failed to build, so nothing will be drawn");
        return false;
    }

    array_ = gfx::VertexArray::create();
    reserve_capacity(static_cast<size_t>(initial_capacity > 0 ? initial_capacity : 1));
    return ok();
}

void SpriteBatch::reserve_capacity(size_t sprites) {
    capacity_ = sprites;

    // Stream, because every byte of this is rewritten every frame and read
    // once. The index buffer opposite is Static and is the reason a quad costs
    // four vertices rather than six: the pattern never changes, so it is built
    // here and never uploaded again.
    vertices_ = gfx::Buffer(gfx::BufferType::Vertex, nullptr,
                            capacity_ * 4 * sizeof(SpriteVertex), gfx::BufferUsage::Stream);

    std::vector<std::uint32_t> pattern(capacity_ * 6);
    for (size_t quad = 0; quad < capacity_; ++quad) {
        write_quad_indices(static_cast<std::uint32_t>(quad * 4), &pattern[quad * 6]);
    }
    indices_ = gfx::Buffer(gfx::BufferType::Index, pattern.data(),
                           pattern.size() * sizeof(std::uint32_t), gfx::BufferUsage::Static);

    array_.set_vertex_buffer(vertices_, sprite_layout());
    array_.set_index_buffer(indices_, gfx::IndexType::U32);
}

void SpriteBatch::draw(const Sprite& sprite) {
    // A sprite with no texture has nothing to sample and would otherwise end a
    // run for no reason. Dropped here, so a forgotten texture costs one missing
    // sprite rather than a draw call split in two.
    if (sprite.texture == nullptr) return;
    sprites_.push_back(sprite);
}

void SpriteBatch::flush(const gfx::Camera& camera, gfx::BlendMode blend) {
    flush(camera.view_projection(), blend);
}

void SpriteBatch::flush(const Mat4& view_projection, gfx::BlendMode blend) {
    last_draw_calls_ = 0;
    last_sprites_    = 0;

    if (sprites_.empty() || !ok()) {
        sprites_.clear();
        return;
    }

    sort_by_layer(sprites_, scratch_);
    find_runs(sprites_, runs_);

    // Every run is drawn, so the vertices needed are the sum of their counts —
    // which is every sprite, since draw() refuses the ones with no texture.
    size_t quads = 0;
    for (const SpriteRun& run : runs_) quads += run.count;
    if (quads == 0) {
        sprites_.clear();
        return;
    }

    // Grow rather than drop sprites. Doubling means a game finds its steady
    // state within a few frames and then never allocates again.
    if (quads > capacity_) {
        const size_t wanted = quads * 2;
        reserve_capacity(wanted);
        log_trace("sprite batch: grew to {} sprites", wanted);
    }

    // Pass one: build the vertices, run by run, so that a run's quads are
    // adjacent in the buffer and can be drawn as one range of the shared index
    // pattern.
    built_.resize(quads * 4);
    size_t quad = 0;
    for (const SpriteRun& run : runs_) {
        for (size_t i = run.first; i < run.first + run.count; ++i) {
            write_quad(sprites_[i], &built_[quad * 4]);
            ++quad;
        }
    }
    vertices_.update_discard(built_.data(), built_.size() * sizeof(SpriteVertex));

    // Pass two: one draw call per run, walked in the same order, so this
    // counter and the one above agree about where each run's quads landed.
    gfx::apply(sprite_state(blend));
    shader_.bind();
    shader_.set("u_view_projection", view_projection);
    shader_.set("u_texture", 0);
    array_.bind();

    quad = 0;
    for (const SpriteRun& run : runs_) {
        run.texture->bind(0);
        const std::uintptr_t offset = quad * 6 * sizeof(std::uint32_t);
        glDrawElements(GL_TRIANGLES, static_cast<GLsizei>(run.count * 6), GL_UNSIGNED_INT,
                       reinterpret_cast<const void*>(offset));
        quad += run.count;
        ++last_draw_calls_;
    }

    last_sprites_ = quads;
    sprites_.clear();
}

}  // namespace d1::render2d
