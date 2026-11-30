#include "d1/gfx/material.h"

#include "d1/gfx/shader.h"
#include "d1/gfx/texture.h"

#include <cstring>

namespace d1::gfx {

MaterialValue& Material::slot(std::string_view name, MaterialValue::Kind kind) {
    for (MaterialValue& value : values_) {
        if (value.name == name) {
            value.kind = kind;
            return value;
        }
    }
    // A linear scan over a handful of entries, compared against a map: at this
    // size the scan wins, and it keeps the values in the order they were added,
    // which makes a material's list read like the shader's uniform block.
    values_.push_back({ std::string(name), kind, 0, {} });
    return values_.back();
}

void Material::set(std::string_view name, int value) {
    slot(name, MaterialValue::Kind::Int).integer = value;
}

void Material::set(std::string_view name, float value) {
    slot(name, MaterialValue::Kind::Float).floats[0] = value;
}

void Material::set(std::string_view name, Vec2 value) {
    MaterialValue& v = slot(name, MaterialValue::Kind::Vec2);
    v.floats[0]      = value.x;
    v.floats[1]      = value.y;
}

void Material::set(std::string_view name, Vec3 value) {
    MaterialValue& v = slot(name, MaterialValue::Kind::Vec3);
    v.floats[0]      = value.x;
    v.floats[1]      = value.y;
    v.floats[2]      = value.z;
}

void Material::set(std::string_view name, Vec4 value) {
    MaterialValue& v = slot(name, MaterialValue::Kind::Vec4);
    v.floats[0]      = value.x;
    v.floats[1]      = value.y;
    v.floats[2]      = value.z;
    v.floats[3]      = value.w;
}

void Material::set(std::string_view name, const Mat3& value) {
    MaterialValue& v = slot(name, MaterialValue::Kind::Mat3);
    std::memcpy(v.floats, data(value), 9 * sizeof(float));
}

void Material::set(std::string_view name, const Mat4& value) {
    MaterialValue& v = slot(name, MaterialValue::Kind::Mat4);
    std::memcpy(v.floats, data(value), 16 * sizeof(float));
}

void Material::set_texture(std::string_view name, const Texture2D* texture) {
    for (MaterialTexture& entry : textures_) {
        if (entry.name == name) {
            entry.texture = texture;  // keeps the unit it already had
            return;
        }
    }
    textures_.push_back(
        { std::string(name), texture, static_cast<unsigned>(textures_.size()) });
}

void Material::apply() const {
    if (shader_ == nullptr) return;

    gfx::apply(state);

    for (const MaterialValue& value : values_) {
        switch (value.kind) {
            case MaterialValue::Kind::Int:
                shader_->set(value.name, value.integer);
                break;
            case MaterialValue::Kind::Float:
                shader_->set(value.name, value.floats[0]);
                break;
            case MaterialValue::Kind::Vec2:
                shader_->set(value.name, Vec2{ value.floats[0], value.floats[1] });
                break;
            case MaterialValue::Kind::Vec3:
                shader_->set(value.name,
                             Vec3{ value.floats[0], value.floats[1], value.floats[2] });
                break;
            case MaterialValue::Kind::Vec4:
                shader_->set(value.name, Vec4{ value.floats[0], value.floats[1],
                                               value.floats[2], value.floats[3] });
                break;
            case MaterialValue::Kind::Mat3: {
                // The floats are already in the order a Mat3 keeps them —
                // column-major — so this copies rather than rearranges.
                Mat3 m;
                std::memcpy(data(m), value.floats, 9 * sizeof(float));
                shader_->set(value.name, m);
                break;
            }
            case MaterialValue::Kind::Mat4: {
                Mat4 m;
                std::memcpy(data(m), value.floats, 16 * sizeof(float));
                shader_->set(value.name, m);
                break;
            }
        }
    }

    for (const MaterialTexture& entry : textures_) {
        if (entry.texture == nullptr) continue;
        // Two separate things: the sampler is told a unit number, and the
        // texture is bound to that unit. Forgetting either reads unit 0.
        shader_->set(entry.name, static_cast<int>(entry.unit));
        entry.texture->bind(entry.unit);
    }

    shader_->bind();
}

}  // namespace d1::gfx
