#pragma once
#include "render/GlFunctions.hpp"
#include "render/MaterialAsset.hpp"
#include <cstdint>
#include <map>
#include <utility>
namespace starta {
/// Owns GPU 2D textures with mipmaps, optional anisotropic filtering and an sRGB/linear color
/// contract. Generates deterministic tileable procedural albedo, height and tangent-space normal
/// textures on demand and caches authored TextureImage payloads by weak ownership.
class TextureCache {
    GlFunctions &gl;
    GLuint white = 0, flatNormal = 0, black = 0;
    float maxAnisotropy = 1.f;
    std::map<std::pair<ProceduralTexture, std::uint64_t>, GLuint> procedural;
    std::map<std::pair<ProceduralTexture, std::uint64_t>, GLuint> proceduralNormal;
    std::map<std::pair<ProceduralTexture, std::uint64_t>, GLuint> proceduralHeight;
    std::map<TextureImagePtr, GLuint, std::owner_less<TextureImagePtr>> custom;
    GLuint upload(const TextureImage &);

  public:
    explicit TextureCache(GlFunctions &);
    ~TextureCache();
    TextureCache(const TextureCache &) = delete;
    TextureCache &operator=(const TextureCache &) = delete;
    /// Generates deterministic, tileable procedural RGBA8 images on CPU (testable without GL).
    static TextureImage generate(ProceduralTexture, std::uint64_t seed = 0, unsigned size = 256);
    static TextureImage generateHeight(ProceduralTexture, std::uint64_t seed = 0,
                                       unsigned size = 256);
    static TextureImage generateNormal(ProceduralTexture, std::uint64_t seed = 0,
                                       unsigned size = 256, float strength = 3.2f);
    GLuint whiteTexture() const { return white; }
    GLuint flatNormalTexture() const { return flatNormal; }
    GLuint blackTexture() const { return black; }
    GLuint get(ProceduralTexture, std::uint64_t seed = 0);
    GLuint getNormal(ProceduralTexture, std::uint64_t seed = 0);
    GLuint getHeight(ProceduralTexture, std::uint64_t seed = 0);
    GLuint get(const TextureImagePtr &);
    /// Releases custom textures no longer referenced by any MaterialAsset.
    void prune();
    float anisotropy() const { return maxAnisotropy; }
    std::size_t cachedCount() const {
        return procedural.size() + proceduralNormal.size() + proceduralHeight.size() + custom.size();
    }
};
} // namespace starta
