#include "render/TextureCache.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>
namespace starta {
namespace {
std::uint64_t mix64(std::uint64_t x) {
    x += 0x9e3779b97f4a7c15ull;
    x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ull;
    x = (x ^ (x >> 27)) * 0x94d049bb133111ebull;
    return x ^ (x >> 31);
}
double cellHash(int x, int y, int period, std::uint64_t seed) {
    int wx = ((x % period) + period) % period;
    int wy = ((y % period) + period) % period;
    auto h = mix64(seed ^ (std::uint64_t(wx) * 0x517cc1b727220a95ull) ^
                   (std::uint64_t(wy) * 0x2545f4914f6cdd1dull));
    return double(h >> 11) * (1.0 / 9007199254740992.0);
}
double tileNoise(double u, double v, int period, std::uint64_t seed) {
    double fx = u * period, fy = v * period;
    int x0 = int(std::floor(fx)), y0 = int(std::floor(fy));
    double tx = fx - x0, ty = fy - y0;
    tx = tx * tx * (3. - 2. * tx);
    ty = ty * ty * (3. - 2. * ty);
    double a = cellHash(x0, y0, period, seed);
    double b = cellHash(x0 + 1, y0, period, seed);
    double c = cellHash(x0, y0 + 1, period, seed);
    double d = cellHash(x0 + 1, y0 + 1, period, seed);
    return (a + (b - a) * tx) + ((c + (d - c) * tx) - (a + (b - a) * tx)) * ty;
}
double tileFbm(double u, double v, int basePeriod, int octaves, std::uint64_t seed) {
    double sum = 0, amp = .5, norm = 0;
    int p = basePeriod;
    for (int i = 0; i < octaves; ++i) {
        sum += tileNoise(u, v, p, seed + std::uint64_t(i) * 1013ull) * amp;
        norm += amp;
        amp *= .5;
        p *= 2;
    }
    return sum / norm;
}
std::uint8_t toByte(double v) {
    return std::uint8_t(std::lround(std::clamp(v, 0., 1.) * 255.));
}
bool hasExtension(GlFunctions &gl, const char *name) {
    GLint count = 0;
    glGetIntegerv(NumExtensions, &count);
    for (GLint i = 0; i < count; ++i) {
        const auto *ext = reinterpret_cast<const char *>(gl.GetStringi(GL_EXTENSIONS, GLuint(i)));
        if (ext && std::strcmp(ext, name) == 0)
            return true;
    }
    return false;
}
} // namespace

TextureCache::TextureCache(GlFunctions &api) : gl(api) {
    if (hasExtension(gl, "GL_EXT_texture_filter_anisotropic")) {
        GLfloat maxAniso = 1.f;
        glGetFloatv(MaxTextureMaxAnisotropyExt, &maxAniso);
        maxAnisotropy = std::clamp(float(maxAniso), 1.f, 8.f);
    }
    TextureImage one;
    one.width = one.height = 1;
    one.srgb = false;
    one.pixels = {255, 255, 255, 255};
    white = upload(one);
}
TextureCache::~TextureCache() {
    for (auto &[_, id] : procedural)
        glDeleteTextures(1, &id);
    for (auto &[_, id] : custom)
        glDeleteTextures(1, &id);
    if (white)
        glDeleteTextures(1, &white);
}
GLuint TextureCache::upload(const TextureImage &img) {
    GLint bound = 0;
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &bound);
    GLuint id = 0;
    glGenTextures(1, &id);
    glBindTexture(GL_TEXTURE_2D, id);
    const GLenum internalFormat = img.srgb ? Srgb8Alpha8 : GL_RGBA8;
    glTexImage2D(GL_TEXTURE_2D, 0, GLint(internalFormat), GLsizei(img.width), GLsizei(img.height),
                 0, GL_RGBA, GL_UNSIGNED_BYTE, img.pixels.data());
    gl.GenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    if (maxAnisotropy > 1.f)
        glTexParameterf(GL_TEXTURE_2D, TextureMaxAnisotropyExt, maxAnisotropy);
    glBindTexture(GL_TEXTURE_2D, GLuint(bound));
    return id;
}
TextureImage TextureCache::generate(ProceduralTexture kind, std::uint64_t seed, unsigned size) {
    TextureImage img;
    img.width = img.height = std::max(16u, size);
    img.srgb = true;
    img.pixels.resize(std::size_t(img.width) * img.height * 4);
    auto write = [&](unsigned x, unsigned y, Vec3 c) {
        auto idx = (std::size_t(y) * img.width + x) * 4;
        img.pixels[idx] = toByte(c.x);
        img.pixels[idx + 1] = toByte(c.y);
        img.pixels[idx + 2] = toByte(c.z);
        img.pixels[idx + 3] = 255;
    };
    const double inv = 1.0 / double(img.width);
    for (unsigned y = 0; y < img.height; ++y) {
        for (unsigned x = 0; x < img.width; ++x) {
            double u = (x + .5) * inv, v = (y + .5) * inv;
            Vec3 col{1, 1, 1};
            switch (kind) {
            case ProceduralTexture::None:
                col = {1, 1, 1};
                break;
            case ProceduralTexture::Stone: {
                // Coursed stone blocks with mortar lines and mineral grain.
                int rows = 6, cols = 3;
                double ry = v * rows;
                int row = int(std::floor(ry));
                double rx = u * cols + (row % 2 ? .5 : 0.);
                int colIdx = int(std::floor(rx));
                double fu = rx - colIdx, fv = ry - row;
                double wobble = (tileFbm(u, v, 8, 3, seed + 17) - .5) * .045;
                double edgeX = std::min(fu, 1. - fu) + wobble;
                double edgeY = std::min(fv, 1. - fv) + wobble;
                double mortar = 1. - smooth(.02, .055, std::min(edgeX * .65, edgeY));
                double blockTone = .82 + .24 * cellHash(colIdx, row, cols * rows, seed + 3);
                double grain = tileFbm(u, v, 16, 4, seed + 91);
                double fine = tileNoise(u, v, 64, seed + 211);
                double shade = blockTone * (.80 + .28 * grain + .08 * (fine - .5));
                Vec3 stone{shade * .96, shade * .94, shade * .90};
                Vec3 seam{.42, .41, .39};
                col = stone * (1. - mortar) + seam * mortar;
                break;
            }
            case ProceduralTexture::DirtRoad: {
                // Compacted earth with subtle wheel tracks, grit and scattered pebbles.
                double base = tileFbm(u, v, 8, 4, seed + 31);
                double tracks = .5 + .5 * std::cos(u * 4 * pi);
                double grit = tileNoise(u, v, 48, seed + 77);
                double pebble = tileNoise(u, v, 32, seed + 149);
                double speck = pebble > .84 ? .16 : 0.;
                double shade = .72 + .26 * base - .08 * tracks + .10 * (grit - .5) + speck;
                col = {shade * .98, shade * .84, shade * .68};
                break;
            }
            case ProceduralTexture::Grass: {
                // Multi-scale tufted blades with organic clumping and warm soil undertone.
                double macro = tileFbm(u, v, 6, 3, seed + 53);
                double tuft = tileFbm(u, v, 24, 3, seed + 131);
                double blade = tileNoise(u, v, 64, seed + 257);
                double lush = .68 + .32 * macro + .18 * (tuft - .5) + .14 * (blade - .5);
                col = {lush * .66, lush * .94, lush * .54};
                break;
            }
            case ProceduralTexture::CliffRock: {
                // Stratified sedimentary rock layers and vertical fracture crevices.
                double warp = tileFbm(u, v, 6, 3, seed + 67) * .16;
                double strata = .5 + .5 * std::sin((v + warp) * 14 * pi);
                double cracks = tileFbm(u, v, 16, 4, seed + 193);
                double detail = tileNoise(u, v, 48, seed + 307);
                double crevice = smooth(.18, .35, cracks);
                double shade = (.55 + .30 * strata + .15 * detail) * (.68 + .32 * crevice);
                col = {shade * .92, shade * .88, shade * .84};
                break;
            }
            case ProceduralTexture::Brick: {
                int rows = 8, cols = 4;
                double ry = v * rows;
                int row = int(std::floor(ry));
                double rx = u * cols + (row % 2 ? .5 : 0.);
                int colIdx = int(std::floor(rx));
                double fu = rx - colIdx, fv = ry - row;
                double mortar =
                    1. - smooth(.025, .055, std::min(std::min(fu, 1. - fu) * .7, std::min(fv, 1. - fv)));
                double var = .85 + .22 * cellHash(colIdx, row, 32, seed + 41);
                double grain = tileFbm(u, v, 24, 3, seed + 89);
                Vec3 brick{var * (.88 + .16 * grain), var * (.48 + .10 * grain),
                           var * (.36 + .08 * grain)};
                Vec3 seam{.72, .70, .65};
                col = brick * (1. - mortar) + seam * mortar;
                break;
            }
            case ProceduralTexture::Metal: {
                // Brushed directional metallic sheen with fine micro-scratches.
                double streak = tileNoise(u, v * .25, 32, seed + 113);
                double fine = tileNoise(u, v, 64, seed + 229);
                double vShade = .84 + .12 * streak + .05 * (fine - .5);
                col = {vShade, vShade, vShade * 1.02};
                break;
            }
            case ProceduralTexture::Checker: {
                int cx = int(std::floor(u * 8)), cy = int(std::floor(v * 8));
                double s = ((cx + cy) & 1) ? .88 : .32;
                col = {s, s, s};
                break;
            }
            }
            write(x, y, col);
        }
    }
    return img;
}
GLuint TextureCache::get(ProceduralTexture kind, std::uint64_t seed) {
    if (kind == ProceduralTexture::None)
        return white;
    auto key = std::make_pair(kind, seed);
    if (auto it = procedural.find(key); it != procedural.end())
        return it->second;
    auto id = upload(generate(kind, seed, 256));
    procedural.emplace(key, id);
    return id;
}
GLuint TextureCache::get(const TextureImagePtr &image) {
    if (!image || !image->valid())
        return white;
    if (auto it = custom.find(image); it != custom.end())
        return it->second;
    auto id = upload(*image);
    custom.emplace(image, id);
    return id;
}
void TextureCache::prune() {
    for (auto it = custom.begin(); it != custom.end();) {
        if (it->first.use_count() == 1) {
            glDeleteTextures(1, &it->second);
            it = custom.erase(it);
        } else {
            ++it;
        }
    }
}
} // namespace starta
