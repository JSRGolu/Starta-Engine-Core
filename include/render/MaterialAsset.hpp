#pragma once
#include "core/Math.hpp"
#include <cstdint>
#include <memory>
#include <vector>
namespace starta {
/// Built-in seed-driven procedural surface patterns generated on CPU and cached on GPU.
enum class ProceduralTexture { None, Stone, DirtRoad, Grass, CliffRock, Brick, Metal, Checker };

/// CPU-side RGBA8 texture payload. Works identically for procedural textures or decoded image files.
/// Color contract: albedo images use srgb = true; roughness/masks/data maps use srgb = false.
struct TextureImage {
    unsigned width = 0, height = 0;
    bool srgb = true;
    std::vector<std::uint8_t> pixels; // width * height * 4 bytes, row-major RGBA8
    bool valid() const {
        return width > 0 && height > 0 && pixels.size() == std::size_t(width) * height * 4;
    }
};
using TextureImagePtr = std::shared_ptr<const TextureImage>;

/// Shareable surface material for meshes. Existing scenes without a MaterialAsset continue to work
/// using MeshComponent::tint and MeshComponent::emission.
struct MaterialAsset {
    Vec3 baseColor{1, 1, 1};
    float roughness = .82f;        // 0.04 = mirror smooth, 1.0 = completely matte
    float metallic = 0.f;          // 0.0 = dielectric, 1.0 = metal
    float emission = 0.f;
    float uvScale = 1.f;
    ProceduralTexture texture = ProceduralTexture::None;
    TextureImagePtr customAlbedo;    // Optional authored sRGB albedo texture
    TextureImagePtr customRoughness; // Optional authored linear roughness map (red channel)
    bool triplanar = false;          // Project texture in world space (avoids cliff stretching)
    bool planarReflection = false;   // Opt-in planar reflection surface (e.g. calm water)
    bool doubleSided = false;        // Disable back-face culling for thin/open surfaces

    static std::shared_ptr<MaterialAsset> stone(Vec3 tint = {.78, .75, .70}) {
        auto m = std::make_shared<MaterialAsset>();
        m->baseColor = tint;
        m->roughness = .84f;
        m->texture = ProceduralTexture::Stone;
        m->triplanar = true;
        m->uvScale = .5f;
        return m;
    }
    static std::shared_ptr<MaterialAsset> dirtRoad(Vec3 tint = {.68, .58, .46}) {
        auto m = std::make_shared<MaterialAsset>();
        m->baseColor = tint;
        m->roughness = .92f;
        m->texture = ProceduralTexture::DirtRoad;
        m->triplanar = true;
        m->uvScale = .45f;
        return m;
    }
    static std::shared_ptr<MaterialAsset> grass(Vec3 tint = {.52, .68, .42}) {
        auto m = std::make_shared<MaterialAsset>();
        m->baseColor = tint;
        m->roughness = .88f;
        m->texture = ProceduralTexture::Grass;
        m->triplanar = true;
        m->uvScale = .45f;
        return m;
    }
    static std::shared_ptr<MaterialAsset> cliffRock(Vec3 tint = {.58, .55, .52}) {
        auto m = std::make_shared<MaterialAsset>();
        m->baseColor = tint;
        m->roughness = .86f;
        m->texture = ProceduralTexture::CliffRock;
        m->triplanar = true;
        m->uvScale = .35f;
        return m;
    }
    static std::shared_ptr<MaterialAsset> metal(Vec3 tint = {.84, .86, .90},
                                                float roughness = .18f) {
        auto m = std::make_shared<MaterialAsset>();
        m->baseColor = tint;
        m->roughness = roughness;
        m->metallic = 1.f;
        m->texture = ProceduralTexture::Metal;
        return m;
    }
    static std::shared_ptr<MaterialAsset> water(Vec3 tint = {.14, .34, .42}) {
        auto m = std::make_shared<MaterialAsset>();
        m->baseColor = tint;
        m->roughness = .08f;
        m->metallic = 0.f;
        m->planarReflection = true;
        return m;
    }
};
using MaterialPtr = std::shared_ptr<const MaterialAsset>;
} // namespace starta
