// d1/gfx/material.h
//
// What it does: a shader together with everything it needs to run — the values
// its uniforms want, the textures it samples, and the depth, culling and
// blending state it should be drawn under.
//
// Why it exists: "what shape is it" and "how does it look" are different
// questions, and keeping them apart is what lets one mesh be drawn in three
// styles, or three meshes share one style. Without it, every draw site repeats
// the same run of set() calls and hopes none of them drifts.
//
// It also closes a gap that is easy to leave open. A shader's uniforms are
// global to the program: set u_tint for one object and it stays set for the
// next one that forgets to. Applying a material sets *all* of its values every
// time, so an object's appearance comes from its own material rather than from
// whatever was drawn before it — the same argument as RenderState, for the
// same reason.
//
// **It points at its shader and textures rather than owning them.** Many
// materials share one shader, and hot-reloading that shader has to reach all of
// them at once; one texture atlas serves a whole scene. So the shader and every
// texture must outlive the material. Assets will hold them once assets/ exists.
//
// How storage works: a uniform value can be an int, a float, a vector or a
// matrix, and they all have to live in one list. Each one records what it is
// and keeps its numbers in a fixed block big enough for the largest case — a
// Mat4's sixteen floats. That wastes a few dozen bytes per value and is
// readable by anyone; the alternatives were a variant with std::visit, which is
// the template machinery this project bans, and one list per type, which is
// seven containers doing one container's job.
//
// How it connects: Mesh is the other half. Renderer3D will take pairs of them.

#pragma once

#include "d1/gfx/render_state.h"
#include "d1/math/mat.h"
#include "d1/math/vec.h"

#include <string>
#include <string_view>
#include <vector>

namespace d1::gfx {

class Shader;
class Texture2D;

struct MaterialValue {
    enum class Kind { Int, Float, Vec2, Vec3, Vec4, Mat3, Mat4 };

    std::string name;
    Kind        kind = Kind::Float;

    int   integer    = 0;
    float floats[16] = {};  // a Mat4 is the largest thing that goes in here
};

struct MaterialTexture {
    std::string      name;
    const Texture2D* texture = nullptr;
    unsigned         unit    = 0;
};

class Material {
public:
    Material() = default;
    explicit Material(Shader* shader) : shader_(shader) {}

    // Setting a name that is already there replaces it rather than adding a
    // second copy, so a material's values can be updated every frame without
    // the list growing forever.
    void set(std::string_view name, int value);
    void set(std::string_view name, float value);
    void set(std::string_view name, Vec2 value);
    void set(std::string_view name, Vec3 value);
    void set(std::string_view name, Vec4 value);
    void set(std::string_view name, const Mat3& value);
    void set(std::string_view name, const Mat4& value);

    // Texture units are handed out in the order textures are added, and a
    // texture replaced under the same name keeps the unit it already had — so
    // swapping one out mid-frame cannot renumber the others.
    void set_texture(std::string_view name, const Texture2D* texture);

    // Binds the shader, applies the render state, sets every value and binds
    // every texture. Everything, every time, on purpose.
    void apply() const;

    Shader* shader() const { return shader_; }
    void    set_shader(Shader* shader) { shader_ = shader; }

    // How it is drawn, rather than what with. Public because it is a plain
    // bundle of switches with nothing to maintain.
    RenderState state;

    const std::vector<MaterialValue>&   values() const { return values_; }
    const std::vector<MaterialTexture>& textures() const { return textures_; }

private:
    // Finds an existing entry by name or appends a blank one, and sets its kind.
    MaterialValue& slot(std::string_view name, MaterialValue::Kind kind);

    Shader*                      shader_ = nullptr;
    std::vector<MaterialValue>   values_;
    std::vector<MaterialTexture> textures_;
};

}  // namespace d1::gfx
