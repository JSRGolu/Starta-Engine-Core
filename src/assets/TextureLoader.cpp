#include "assets/TextureLoader.hpp"
#define STB_IMAGE_IMPLEMENTATION
#define STBI_FAILURE_USERMSG
#include "../../third_party/stb/stb_image.h"
#include <cstring>
#include <fstream>
namespace starta {
namespace {
LoadResult<TextureImagePtr> decodeMemory(std::span<const std::uint8_t> bytes, bool srgb,
                                         bool flipY) {
    if (bytes.empty())
        return LoadResult<TextureImagePtr>::failure("Empty image buffer");
    stbi_set_flip_vertically_on_load_thread(flipY ? 1 : 0);
    int w = 0, h = 0, channels = 0;
    stbi_uc *raw =
        stbi_load_from_memory(bytes.data(), int(bytes.size()), &w, &h, &channels, 4);
    if (!raw || w <= 0 || h <= 0) {
        const char *reason = stbi_failure_reason();
        return LoadResult<TextureImagePtr>::failure(reason ? reason : "Failed to decode image");
    }
    auto img = std::make_shared<TextureImage>();
    img->width = unsigned(w);
    img->height = unsigned(h);
    img->srgb = srgb;
    img->pixels.resize(std::size_t(w) * std::size_t(h) * 4);
    std::memcpy(img->pixels.data(), raw, img->pixels.size());
    stbi_image_free(raw);
    return LoadResult<TextureImagePtr>::success(std::move(img));
}
LoadResult<TextureImagePtr> decodeFile(const std::filesystem::path &path, bool srgb, bool flipY) {
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    if (!in)
        return LoadResult<TextureImagePtr>::failure("Could not open image: " + path.string());
    auto sz = in.tellg();
    if (sz <= 0)
        return LoadResult<TextureImagePtr>::failure("Empty image file: " + path.string());
    std::vector<std::uint8_t> bytes(static_cast<std::size_t>(sz));
    in.seekg(0);
    if (!in.read(reinterpret_cast<char *>(bytes.data()), sz))
        return LoadResult<TextureImagePtr>::failure("Could not read image: " + path.string());
    return decodeMemory(bytes, srgb, flipY);
}
} // namespace

LoadResult<TextureImagePtr> TextureLoader::loadAlbedo(const std::filesystem::path &path,
                                                      bool flipY) {
    return decodeFile(path, true, flipY);
}
LoadResult<TextureImagePtr> TextureLoader::loadLinear(const std::filesystem::path &path,
                                                      bool flipY) {
    return decodeFile(path, false, flipY);
}
LoadResult<TextureImagePtr> TextureLoader::loadAlbedoMemory(std::span<const std::uint8_t> bytes,
                                                            bool flipY) {
    return decodeMemory(bytes, true, flipY);
}
LoadResult<TextureImagePtr> TextureLoader::loadLinearMemory(std::span<const std::uint8_t> bytes,
                                                            bool flipY) {
    return decodeMemory(bytes, false, flipY);
}
TextureImagePtr TextureLoader::swizzleGltfMetallicRoughness(const TextureImagePtr &src) {
    if (!src || !src->valid())
        return {};
    auto out = std::make_shared<TextureImage>();
    out->width = src->width;
    out->height = src->height;
    out->srgb = false;
    out->pixels.resize(src->pixels.size());
    for (std::size_t i = 0; i < src->pixels.size(); i += 4) {
        out->pixels[i] = src->pixels[i + 1];     // R = glTF G (roughness)
        out->pixels[i + 1] = src->pixels[i + 2]; // G = glTF B (metallic)
        out->pixels[i + 2] = 255;
        out->pixels[i + 3] = 255;
    }
    return out;
}
} // namespace starta
