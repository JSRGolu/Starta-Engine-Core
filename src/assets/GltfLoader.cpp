#include "assets/ModelLoader.hpp"
#include "assets/TextureLoader.hpp"
#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <map>
#include <string>
#include <unordered_map>
#include <variant>
#include <vector>
namespace starta {
namespace {

// ---------------------------------------------------------------------------
// Minimal self-contained JSON parser (RFC 8259)
// ---------------------------------------------------------------------------
struct Json {
    using Array = std::vector<Json>;
    using Object = std::map<std::string, Json>;
    std::variant<std::nullptr_t, bool, double, std::string, Array, Object> data{nullptr};

    bool isNull() const { return std::holds_alternative<std::nullptr_t>(data); }
    bool isBool() const { return std::holds_alternative<bool>(data); }
    bool isNum() const { return std::holds_alternative<double>(data); }
    bool isStr() const { return std::holds_alternative<std::string>(data); }
    bool isArr() const { return std::holds_alternative<Array>(data); }
    bool isObj() const { return std::holds_alternative<Object>(data); }

    bool asBool(bool def = false) const { return isBool() ? std::get<bool>(data) : def; }
    double asNum(double def = 0.) const { return isNum() ? std::get<double>(data) : def; }
    int asInt(int def = 0) const { return isNum() ? int(std::get<double>(data)) : def; }
    const std::string &asStr() const {
        static const std::string empty;
        return isStr() ? std::get<std::string>(data) : empty;
    }
    const Array &asArr() const {
        static const Array empty;
        return isArr() ? std::get<Array>(data) : empty;
    }
    const Object &asObj() const {
        static const Object empty;
        return isObj() ? std::get<Object>(data) : empty;
    }
    const Json *get(const std::string &key) const {
        if (!isObj())
            return nullptr;
        const auto &o = std::get<Object>(data);
        auto it = o.find(key);
        return it == o.end() ? nullptr : &it->second;
    }
};

struct JsonParser {
    const char *p, *end;
    std::string err;

    void skipWs() {
        while (p < end && (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n'))
            ++p;
    }
    bool parseString(std::string &out) {
        if (p >= end || *p != '"')
            return err = "expected '\"'", false;
        ++p;
        out.clear();
        while (p < end) {
            char c = *p++;
            if (c == '"')
                return true;
            if (c == '\\') {
                if (p >= end)
                    return err = "unterminated escape", false;
                char e = *p++;
                switch (e) {
                case '"': out.push_back('"'); break;
                case '\\': out.push_back('\\'); break;
                case '/': out.push_back('/'); break;
                case 'b': out.push_back('\b'); break;
                case 'f': out.push_back('\f'); break;
                case 'n': out.push_back('\n'); break;
                case 'r': out.push_back('\r'); break;
                case 't': out.push_back('\t'); break;
                case 'u': {
                    if (end - p < 4)
                        return err = "short \\u escape", false;
                    unsigned cp = 0;
                    for (int i = 0; i < 4; ++i) {
                        char h = *p++;
                        cp <<= 4;
                        if (h >= '0' && h <= '9') cp |= unsigned(h - '0');
                        else if (h >= 'a' && h <= 'f') cp |= unsigned(h - 'a' + 10);
                        else if (h >= 'A' && h <= 'F') cp |= unsigned(h - 'A' + 10);
                        else return err = "bad hex in \\u", false;
                    }
                    if (cp < 0x80) {
                        out.push_back(char(cp));
                    } else if (cp < 0x800) {
                        out.push_back(char(0xC0 | (cp >> 6)));
                        out.push_back(char(0x80 | (cp & 0x3F)));
                    } else {
                        out.push_back(char(0xE0 | (cp >> 12)));
                        out.push_back(char(0x80 | ((cp >> 6) & 0x3F)));
                        out.push_back(char(0x80 | (cp & 0x3F)));
                    }
                    break;
                }
                default: out.push_back(e); break;
                }
            } else {
                out.push_back(c);
            }
        }
        return err = "unterminated string", false;
    }
    bool parseValue(Json &out, int depth = 0) {
        if (depth > 64)
            return err = "JSON nesting too deep", false;
        skipWs();
        if (p >= end)
            return err = "unexpected end of JSON", false;
        char c = *p;
        if (c == '"') {
            std::string s;
            if (!parseString(s))
                return false;
            out.data = std::move(s);
            return true;
        }
        if (c == '{') {
            ++p;
            Json::Object obj;
            skipWs();
            if (p < end && *p == '}') {
                ++p;
                out.data = std::move(obj);
                return true;
            }
            while (p < end) {
                skipWs();
                std::string k;
                if (!parseString(k))
                    return false;
                skipWs();
                if (p >= end || *p != ':')
                    return err = "expected ':'", false;
                ++p;
                Json v;
                if (!parseValue(v, depth + 1))
                    return false;
                obj.emplace(std::move(k), std::move(v));
                skipWs();
                if (p < end && *p == ',') {
                    ++p;
                    continue;
                }
                if (p < end && *p == '}') {
                    ++p;
                    out.data = std::move(obj);
                    return true;
                }
                return err = "expected ',' or '}'", false;
            }
            return err = "unterminated object", false;
        }
        if (c == '[') {
            ++p;
            Json::Array arr;
            skipWs();
            if (p < end && *p == ']') {
                ++p;
                out.data = std::move(arr);
                return true;
            }
            while (p < end) {
                Json v;
                if (!parseValue(v, depth + 1))
                    return false;
                arr.push_back(std::move(v));
                skipWs();
                if (p < end && *p == ',') {
                    ++p;
                    continue;
                }
                if (p < end && *p == ']') {
                    ++p;
                    out.data = std::move(arr);
                    return true;
                }
                return err = "expected ',' or ']'", false;
            }
            return err = "unterminated array", false;
        }
        if (c == 't' && end - p >= 4 && std::memcmp(p, "true", 4) == 0) {
            p += 4;
            out.data = true;
            return true;
        }
        if (c == 'f' && end - p >= 5 && std::memcmp(p, "false", 5) == 0) {
            p += 5;
            out.data = false;
            return true;
        }
        if (c == 'n' && end - p >= 4 && std::memcmp(p, "null", 4) == 0) {
            p += 4;
            out.data = nullptr;
            return true;
        }
        if (c == '-' || (c >= '0' && c <= '9')) {
            const char *start = p;
            if (*p == '-') ++p;
            while (p < end && *p >= '0' && *p <= '9') ++p;
            if (p < end && *p == '.') {
                ++p;
                while (p < end && *p >= '0' && *p <= '9') ++p;
            }
            if (p < end && (*p == 'e' || *p == 'E')) {
                ++p;
                if (p < end && (*p == '+' || *p == '-')) ++p;
                while (p < end && *p >= '0' && *p <= '9') ++p;
            }
            std::string numStr(start, p);
            out.data = std::strtod(numStr.c_str(), nullptr);
            return true;
        }
        return err = std::string("unexpected token '") + c + "'", false;
    }
};

// ---------------------------------------------------------------------------
// Base64 & Binary helpers
// ---------------------------------------------------------------------------
bool readFileBytes(const std::filesystem::path &path, std::vector<std::uint8_t> &out) {
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    if (!in)
        return false;
    auto sz = in.tellg();
    if (sz < 0)
        return false;
    out.resize(std::size_t(sz));
    in.seekg(0);
    return bool(in.read(reinterpret_cast<char *>(out.data()), sz));
}

bool decodeBase64(std::string_view src, std::vector<std::uint8_t> &out) {
    auto val = [](unsigned char c) -> int {
        if (c >= 'A' && c <= 'Z') return c - 'A';
        if (c >= 'a' && c <= 'z') return c - 'a' + 26;
        if (c >= '0' && c <= '9') return c - '0' + 52;
        if (c == '+') return 62;
        if (c == '/') return 63;
        return -1;
    };
    out.clear();
    out.reserve((src.size() * 3) / 4);
    int acc = 0, bits = 0;
    for (unsigned char c : src) {
        if (c == '=')
            break;
        int v = val(c);
        if (v < 0)
            continue;
        acc = (acc << 6) | v;
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            out.push_back(std::uint8_t((acc >> bits) & 0xFF));
        }
    }
    return true;
}

bool decodeDataUri(std::string_view uri, std::vector<std::uint8_t> &out) {
    if (uri.rfind("data:", 0) != 0)
        return false;
    auto comma = uri.find(',');
    if (comma == std::string_view::npos)
        return false;
    return decodeBase64(uri.substr(comma + 1), out);
}

std::uint32_t readU32Le(const std::uint8_t *p) {
    return std::uint32_t(p[0]) | (std::uint32_t(p[1]) << 8) | (std::uint32_t(p[2]) << 16) |
           (std::uint32_t(p[3]) << 24);
}

int numComponents(const std::string &type) {
    if (type == "SCALAR") return 1;
    if (type == "VEC2") return 2;
    if (type == "VEC3") return 3;
    if (type == "VEC4") return 4;
    if (type == "MAT4") return 16;
    return 0;
}

int componentBytes(int compType) {
    switch (compType) {
    case 5120: // BYTE
    case 5121: return 1; // UNSIGNED_BYTE
    case 5122: // SHORT
    case 5123: return 2; // UNSIGNED_SHORT
    case 5125: // UNSIGNED_INT
    case 5126: return 4; // FLOAT
    default: return 0;
    }
}

struct GltfDoc {
    Json root;
    std::vector<std::vector<std::uint8_t>> buffers;
    std::filesystem::path baseDir;
    std::unordered_map<std::string, TextureImagePtr> texCache;

    struct AccessorView {
        const std::uint8_t *base = nullptr;
        std::size_t count = 0;
        std::size_t stride = 0;
        int compType = 0;
        int compCount = 0;
        bool normalized = false;

        bool valid() const { return base != nullptr && count > 0 && compCount > 0; }

        double readFloat(std::size_t elem, int comp) const {
            const std::uint8_t *ptr = base + elem * stride + std::size_t(comp) * componentBytes(compType);
            switch (compType) {
            case 5126: {
                float f = 0;
                std::memcpy(&f, ptr, 4);
                return double(f);
            }
            case 5121: {
                std::uint8_t v = *ptr;
                return normalized ? double(v) / 255. : double(v);
            }
            case 5120: {
                std::int8_t v = std::int8_t(*ptr);
                return normalized ? std::max(-1., double(v) / 127.) : double(v);
            }
            case 5123: {
                std::uint16_t v = 0;
                std::memcpy(&v, ptr, 2);
                return normalized ? double(v) / 65535. : double(v);
            }
            case 5122: {
                std::int16_t v = 0;
                std::memcpy(&v, ptr, 2);
                return normalized ? std::max(-1., double(v) / 32767.) : double(v);
            }
            case 5125: {
                std::uint32_t v = 0;
                std::memcpy(&v, ptr, 4);
                return double(v);
            }
            default: return 0.;
            }
        }
        std::uint32_t readUint(std::size_t elem, int comp = 0) const {
            const std::uint8_t *ptr = base + elem * stride + std::size_t(comp) * componentBytes(compType);
            switch (compType) {
            case 5121: return *ptr;
            case 5123: {
                std::uint16_t v = 0;
                std::memcpy(&v, ptr, 2);
                return v;
            }
            case 5125: {
                std::uint32_t v = 0;
                std::memcpy(&v, ptr, 4);
                return v;
            }
            default: return std::uint32_t(readFloat(elem, comp));
            }
        }
    };

    AccessorView accessor(int index) const {
        AccessorView v;
        const Json *accs = root.get("accessors");
        const Json *bvs = root.get("bufferViews");
        if (!accs || !bvs || index < 0 || std::size_t(index) >= accs->asArr().size())
            return v;
        const Json &acc = accs->asArr()[index];
        const Json *bvIdxJ = acc.get("bufferView");
        if (!bvIdxJ)
            return v;
        int bvIdx = bvIdxJ->asInt(-1);
        if (bvIdx < 0 || std::size_t(bvIdx) >= bvs->asArr().size())
            return v;
        const Json &bv = bvs->asArr()[bvIdx];
        int bufIdx = bv.get("buffer") ? bv.get("buffer")->asInt(-1) : -1;
        if (bufIdx < 0 || std::size_t(bufIdx) >= buffers.size())
            return v;
        const auto &buf = buffers[bufIdx];
        std::size_t bvOff = std::size_t(bv.get("byteOffset") ? bv.get("byteOffset")->asInt(0) : 0);
        std::size_t bvLen = std::size_t(bv.get("byteLength") ? bv.get("byteLength")->asInt(0) : 0);
        std::size_t accOff = std::size_t(acc.get("byteOffset") ? acc.get("byteOffset")->asInt(0) : 0);
        std::size_t count = std::size_t(acc.get("count") ? acc.get("count")->asInt(0) : 0);
        int compType = acc.get("componentType") ? acc.get("componentType")->asInt(0) : 0;
        int compCount = acc.get("type") ? numComponents(acc.get("type")->asStr()) : 0;
        int cBytes = componentBytes(compType);
        if (count == 0 || compCount == 0 || cBytes == 0)
            return v;
        std::size_t elemSize = std::size_t(compCount) * std::size_t(cBytes);
        std::size_t stride = std::size_t(bv.get("byteStride") ? bv.get("byteStride")->asInt(0) : 0);
        if (stride == 0)
            stride = elemSize;
        if (bvOff + bvLen > buf.size())
            return v;
        if (accOff + (count - 1) * stride + elemSize > bvLen)
            return v;
        v.base = buf.data() + bvOff + accOff;
        v.count = count;
        v.stride = stride;
        v.compType = compType;
        v.compCount = compCount;
        v.normalized = acc.get("normalized") ? acc.get("normalized")->asBool(false) : false;
        return v;
    }

    TextureImagePtr loadTexture(int texIndex, bool srgb) {
        const Json *textures = root.get("textures");
        const Json *images = root.get("images");
        if (!textures || !images || texIndex < 0 ||
            std::size_t(texIndex) >= textures->asArr().size())
            return {};
        const Json &tex = textures->asArr()[texIndex];
        int src = tex.get("source") ? tex.get("source")->asInt(-1) : -1;
        if (src < 0 || std::size_t(src) >= images->asArr().size())
            return {};
        std::string key = std::to_string(src) + (srgb ? "|s" : "|l");
        if (auto it = texCache.find(key); it != texCache.end())
            return it->second;

        const Json &img = images->asArr()[src];
        TextureImagePtr result;
        // All Starta textures use OpenGL bottom-up row order (flipY = true) and glTF UVs flip v=1-v.
        if (const Json *bvIdxJ = img.get("bufferView")) {
            const Json *bvs = root.get("bufferViews");
            int bvIdx = bvIdxJ->asInt(-1);
            if (bvs && bvIdx >= 0 && std::size_t(bvIdx) < bvs->asArr().size()) {
                const Json &bv = bvs->asArr()[bvIdx];
                int bufIdx = bv.get("buffer") ? bv.get("buffer")->asInt(-1) : -1;
                std::size_t off = std::size_t(bv.get("byteOffset") ? bv.get("byteOffset")->asInt(0) : 0);
                std::size_t len = std::size_t(bv.get("byteLength") ? bv.get("byteLength")->asInt(0) : 0);
                if (bufIdx >= 0 && std::size_t(bufIdx) < buffers.size() &&
                    off + len <= buffers[bufIdx].size()) {
                    std::span<const std::uint8_t> slice(buffers[bufIdx].data() + off, len);
                    auto r = srgb ? TextureLoader::loadAlbedoMemory(slice, true)
                                  : TextureLoader::loadLinearMemory(slice, true);
                    if (r)
                        result = r.value;
                }
            }
        } else if (const Json *uriJ = img.get("uri")) {
            const std::string &uri = uriJ->asStr();
            if (uri.rfind("data:", 0) == 0) {
                std::vector<std::uint8_t> decoded;
                if (decodeDataUri(uri, decoded)) {
                    auto r = srgb ? TextureLoader::loadAlbedoMemory(decoded, true)
                                  : TextureLoader::loadLinearMemory(decoded, true);
                    if (r)
                        result = r.value;
                }
            } else if (!uri.empty()) {
                std::filesystem::path p = std::filesystem::path(uri);
                if (p.is_relative() && !baseDir.empty())
                    p = baseDir / p;
                auto r = srgb ? TextureLoader::loadAlbedo(p, true)
                              : TextureLoader::loadLinear(p, true);
                if (r)
                    result = r.value;
            }
        }
        if (result)
            texCache[key] = result;
        return result;
    }
};

void decomposeMatrix(const std::array<double, 16> &m, Vec3 &pos, Quat &rot, Vec3 &scale) {
    pos = {m[12], m[13], m[14]};
    Vec3 c0{m[0], m[1], m[2]}, c1{m[4], m[5], m[6]}, c2{m[8], m[9], m[10]};
    double sx = length(c0), sy = length(c1), sz = length(c2);
    double det = dot(c0, cross(c1, c2));
    if (det < 0.)
        sz = -sz;
    scale = {sx > 1e-8 ? sx : 1., sy > 1e-8 ? sy : 1., std::abs(sz) > 1e-8 ? sz : 1.};
    Vec3 r0 = sx > 1e-8 ? c0 * (1. / sx) : Vec3{1, 0, 0};
    Vec3 r1 = sy > 1e-8 ? c1 * (1. / sy) : Vec3{0, 1, 0};
    Vec3 r2 = std::abs(sz) > 1e-8 ? c2 * (1. / sz) : Vec3{0, 0, 1};
    rot = Quat::fromBasis(r0, r1, r2);
}

LoadResult<ModelAssetPtr> parseGltfDocument(GltfDoc &doc) {
    // 1. Parse materials
    std::vector<MaterialPtr> materials;
    if (const Json *matsJ = doc.root.get("materials")) {
        for (const Json &mj : matsJ->asArr()) {
            auto m = std::make_shared<MaterialAsset>();
            m->roughness = 1.f;
            m->metallic = 0.f;
            if (const Json *pbr = mj.get("pbrMetallicRoughness")) {
                if (const Json *bcf = pbr->get("baseColorFactor"); bcf && bcf->asArr().size() >= 3) {
                    m->baseColor = {bcf->asArr()[0].asNum(1.), bcf->asArr()[1].asNum(1.),
                                    bcf->asArr()[2].asNum(1.)};
                    if (bcf->asArr().size() >= 4)
                        m->opacity = std::clamp(float(bcf->asArr()[3].asNum(1.)), 0.f, 1.f);
                }
                if (const Json *mf = pbr->get("metallicFactor"))
                    m->metallic = std::clamp(float(mf->asNum(1.)), 0.f, 1.f);
                else
                    m->metallic = 1.f; // glTF default when metallicFactor omitted
                if (const Json *rf = pbr->get("roughnessFactor"))
                    m->roughness = std::clamp(float(rf->asNum(1.)), .04f, 1.f);
                if (const Json *bct = pbr->get("baseColorTexture"))
                    if (const Json *idx = bct->get("index"))
                        m->customAlbedo = doc.loadTexture(idx->asInt(-1), true);
                if (const Json *mrt = pbr->get("metallicRoughnessTexture"))
                    if (const Json *idx = mrt->get("index")) {
                        if (auto raw = doc.loadTexture(idx->asInt(-1), false)) {
                            m->customRoughness = TextureLoader::swizzleGltfMetallicRoughness(raw);
                            m->metallicRoughnessPacked = true;
                        }
                    }
                // If no metallicFactor AND no metallicRoughnessTexture, keep dielectric default 0
                // unless metallicFactor was explicitly authored (many simple glTFs omit it expecting 1
                // only when paired with a texture; preserve glTF spec when metallicFactor is present).
                if (!pbr->get("metallicFactor") && !m->customRoughness)
                    m->metallic = 0.f;
            }
            if (const Json *nt = mj.get("normalTexture")) {
                if (const Json *idx = nt->get("index"))
                    m->customNormal = doc.loadTexture(idx->asInt(-1), false);
                if (const Json *sc = nt->get("scale"))
                    m->normalStrength = float(sc->asNum(1.));
            }
            if (const Json *ot = mj.get("occlusionTexture")) {
                if (const Json *idx = ot->get("index"))
                    m->customAo = doc.loadTexture(idx->asInt(-1), false);
                if (const Json *st = ot->get("strength"))
                    m->aoStrength = float(st->asNum(1.));
            }
            if (const Json *ef = mj.get("emissiveFactor"); ef && ef->asArr().size() >= 3) {
                Vec3 ec{ef->asArr()[0].asNum(0.), ef->asArr()[1].asNum(0.), ef->asArr()[2].asNum(0.)};
                double maxE = std::max({ec.x, ec.y, ec.z});
                if (maxE > 1e-4) {
                    m->emissiveColor = ec;
                    if (!mj.get("emissiveTexture"))
                        m->emission = float(maxE);
                }
            }
            if (const Json *et = mj.get("emissiveTexture")) {
                if (const Json *idx = et->get("index")) {
                    m->customEmissive = doc.loadTexture(idx->asInt(-1), true);
                    if (m->emissiveColor.x + m->emissiveColor.y + m->emissiveColor.z < 1e-4)
                        m->emissiveColor = {1, 1, 1};
                }
            }
            if (const Json *ds = mj.get("doubleSided"))
                m->doubleSided = ds->asBool(false);
            if (const Json *am = mj.get("alphaMode")) {
                const std::string &mode = am->asStr();
                if (mode == "MASK")
                    m->alphaMode = AlphaMode::Mask;
                else if (mode == "BLEND")
                    m->alphaMode = AlphaMode::Blend;
                else
                    m->alphaMode = AlphaMode::Opaque;
            }
            if (const Json *ac = mj.get("alphaCutoff"))
                m->alphaCutoff = std::clamp(float(ac->asNum(0.5)), 0.f, 1.f);
            if (const Json *ex = mj.get("extras")) {
                if (const Json *ht = ex->get("heightTexture"))
                    if (const Json *idx = ht->get("index")) {
                        m->customHeight = doc.loadTexture(idx->asInt(-1), false);
                        m->heightScale = .03f;
                    }
                if (const Json *hs = ex->get("heightScale"))
                    m->heightScale = float(hs->asNum(.03));
            }
            materials.push_back(std::move(m));
        }
    }

    auto model = std::make_shared<ModelAsset>();

    // 2. Parse meshes -> vector of SubMesh templates per glTF mesh index
    std::vector<std::vector<SubMesh>> meshPrimitives;
    if (const Json *meshesJ = doc.root.get("meshes")) {
        meshPrimitives.resize(meshesJ->asArr().size());
        for (std::size_t mi = 0; mi < meshesJ->asArr().size(); ++mi) {
            const Json &mj = meshesJ->asArr()[mi];
            std::string meshName = mj.get("name") ? mj.get("name")->asStr()
                                                  : ("mesh_" + std::to_string(mi));
            const Json *primsJ = mj.get("primitives");
            if (!primsJ)
                continue;
            for (std::size_t pi = 0; pi < primsJ->asArr().size(); ++pi) {
                const Json &pj = primsJ->asArr()[pi];
                int mode = pj.get("mode") ? pj.get("mode")->asInt(4) : 4;
                if (mode != 4)
                    continue; // Only TRIANGLES
                const Json *attrs = pj.get("attributes");
                if (!attrs || !attrs->get("POSITION"))
                    continue;
                auto posV = doc.accessor(attrs->get("POSITION")->asInt(-1));
                if (!posV.valid() || posV.compCount < 3)
                    continue;
                auto normV = attrs->get("NORMAL") ? doc.accessor(attrs->get("NORMAL")->asInt(-1))
                                                  : GltfDoc::AccessorView{};
                auto uvV = attrs->get("TEXCOORD_0")
                               ? doc.accessor(attrs->get("TEXCOORD_0")->asInt(-1))
                               : GltfDoc::AccessorView{};
                auto colV = attrs->get("COLOR_0") ? doc.accessor(attrs->get("COLOR_0")->asInt(-1))
                                                  : GltfDoc::AccessorView{};
                auto jntV = attrs->get("JOINTS_0") ? doc.accessor(attrs->get("JOINTS_0")->asInt(-1))
                                                   : GltfDoc::AccessorView{};
                auto wgtV = attrs->get("WEIGHTS_0")
                                ? doc.accessor(attrs->get("WEIGHTS_0")->asInt(-1))
                                : GltfDoc::AccessorView{};

                std::vector<std::uint32_t> indices;
                if (const Json *idxJ = pj.get("indices")) {
                    auto idxV = doc.accessor(idxJ->asInt(-1));
                    if (!idxV.valid())
                        continue;
                    indices.resize(idxV.count);
                    for (std::size_t k = 0; k < idxV.count; ++k)
                        indices[k] = idxV.readUint(k);
                } else {
                    indices.resize(posV.count);
                    for (std::size_t k = 0; k < posV.count; ++k)
                        indices[k] = std::uint32_t(k);
                }
                if (indices.size() < 3)
                    continue;

                auto mesh = std::make_shared<Mesh>();
                mesh->reserve(indices.size());
                std::shared_ptr<std::vector<float>> uvs;
                if (uvV.valid() && uvV.compCount >= 2) {
                    uvs = std::make_shared<std::vector<float>>();
                    uvs->reserve(indices.size() * 2);
                }
                std::shared_ptr<SkinData> skin;
                if (jntV.valid() && wgtV.valid() && jntV.compCount == 4 && wgtV.compCount == 4) {
                    skin = std::make_shared<SkinData>();
                    skin->joints.reserve(indices.size() * 4);
                    skin->weights.reserve(indices.size() * 4);
                }

                for (std::size_t k = 0; k + 2 < indices.size(); k += 3) {
                    std::uint32_t tri[3] = {indices[k], indices[k + 1], indices[k + 2]};
                    if (tri[0] >= posV.count || tri[1] >= posV.count || tri[2] >= posV.count)
                        continue;
                    Vec3 p[3];
                    for (int c = 0; c < 3; ++c)
                        p[c] = {posV.readFloat(tri[c], 0), posV.readFloat(tri[c], 1),
                                posV.readFloat(tri[c], 2)};
                    Vec3 faceN = unit(cross(p[1] - p[0], p[2] - p[0]));
                    if (length(faceN) < 1e-6)
                        faceN = {0, 1, 0};

                    for (int c = 0; c < 3; ++c) {
                        std::uint32_t vi = tri[c];
                        Vec3 n = faceN;
                        if (normV.valid() && vi < normV.count && normV.compCount >= 3) {
                            n = unit({normV.readFloat(vi, 0), normV.readFloat(vi, 1),
                                      normV.readFloat(vi, 2)});
                            if (length(n) < 1e-6)
                                n = faceN;
                        }
                        Vec3 col{1, 1, 1};
                        if (colV.valid() && vi < colV.count && colV.compCount >= 3)
                            col = {colV.readFloat(vi, 0), colV.readFloat(vi, 1),
                                   colV.readFloat(vi, 2)};
                        mesh->push_back(
                            {float(p[c].x), float(p[c].y), float(p[c].z), float(n.x), float(n.y),
                             float(n.z), float(col.x), float(col.y), float(col.z)});
                        if (uvs) {
                            float u = vi < uvV.count ? float(uvV.readFloat(vi, 0)) : 0.f;
                            float v = vi < uvV.count ? float(uvV.readFloat(vi, 1)) : 0.f;
                            uvs->push_back(u);
                            uvs->push_back(1.f - v); // Flip glTF top-down V -> OpenGL bottom-up V
                        }
                        if (skin) {
                            float w[4]{1, 0, 0, 0};
                            std::uint8_t j[4]{0, 0, 0, 0};
                            if (vi < jntV.count && vi < wgtV.count) {
                                float sum = 0.f;
                                for (int b = 0; b < 4; ++b) {
                                    std::uint32_t jid = jntV.readUint(vi, b);
                                    j[b] = std::uint8_t(
                                        std::min<std::uint32_t>(jid, Skeleton::maxBones - 1));
                                    w[b] = std::max(0.f, float(wgtV.readFloat(vi, b)));
                                    sum += w[b];
                                }
                                if (sum > 1e-5f) {
                                    for (int b = 0; b < 4; ++b)
                                        w[b] /= sum;
                                } else {
                                    w[0] = 1.f;
                                    w[1] = w[2] = w[3] = 0.f;
                                }
                            }
                            for (int b = 0; b < 4; ++b) {
                                skin->joints.push_back(j[b]);
                                skin->weights.push_back(w[b]);
                            }
                        }
                    }
                }
                if (mesh->empty())
                    continue;
                SubMesh sm;
                sm.name = primsJ->asArr().size() > 1 ? (meshName + "_" + std::to_string(pi))
                                                     : meshName;
                sm.mesh = std::move(mesh);
                sm.uvs = std::move(uvs);
                sm.skin = std::move(skin);
                if (const Json *matJ = pj.get("material")) {
                    int matIdx = matJ->asInt(-1);
                    if (matIdx >= 0 && std::size_t(matIdx) < materials.size()) {
                        sm.material = materials[matIdx];
                        sm.doubleSided = sm.material->doubleSided;
                    }
                }
                meshPrimitives[mi].push_back(std::move(sm));
            }
        }
    }

    // 3. Parse skins
    if (const Json *skinsJ = doc.root.get("skins")) {
        for (const Json &sj : skinsJ->asArr()) {
            auto skel = std::make_shared<Skeleton>();
            const Json *jointsJ = sj.get("joints");
            GltfDoc::AccessorView ibmV;
            if (const Json *ibmJ = sj.get("inverseBindMatrices"))
                ibmV = doc.accessor(ibmJ->asInt(-1));
            if (jointsJ) {
                std::size_t count = std::min<std::size_t>(jointsJ->asArr().size(), Skeleton::maxBones);
                skel->bones.resize(count);
                for (std::size_t b = 0; b < count; ++b) {
                    Bone &bone = skel->bones[b];
                    bone.nodeIndex = jointsJ->asArr()[b].asInt(-1);
                    if (ibmV.valid() && b < ibmV.count && ibmV.compCount == 16) {
                        for (int k = 0; k < 16; ++k)
                            bone.inverseBind.m[k] = ibmV.readFloat(b, k);
                    }
                }
            }
            model->skeletons.push_back(std::move(skel));
        }
    }

    // 4. Parse nodes & hierarchy
    if (const Json *nodesJ = doc.root.get("nodes")) {
        const auto &arr = nodesJ->asArr();
        model->nodes.resize(arr.size());
        for (std::size_t ni = 0; ni < arr.size(); ++ni) {
            const Json &nj = arr[ni];
            ModelNode &node = model->nodes[ni];
            node.name = nj.get("name") ? nj.get("name")->asStr() : ("node_" + std::to_string(ni));
            if (const Json *matJ = nj.get("matrix"); matJ && matJ->asArr().size() == 16) {
                std::array<double, 16> m{};
                for (int k = 0; k < 16; ++k)
                    m[k] = matJ->asArr()[k].asNum(k % 5 == 0 ? 1. : 0.);
                decomposeMatrix(m, node.position, node.rotation, node.scale);
            } else {
                if (const Json *tJ = nj.get("translation"); tJ && tJ->asArr().size() == 3)
                    node.position = {tJ->asArr()[0].asNum(0.), tJ->asArr()[1].asNum(0.),
                                     tJ->asArr()[2].asNum(0.)};
                if (const Json *rJ = nj.get("rotation"); rJ && rJ->asArr().size() == 4)
                    node.rotation = Quat::normalize(
                        {rJ->asArr()[0].asNum(0.), rJ->asArr()[1].asNum(0.),
                         rJ->asArr()[2].asNum(0.), rJ->asArr()[3].asNum(1.)});
                if (const Json *sJ = nj.get("scale"); sJ && sJ->asArr().size() == 3)
                    node.scale = {sJ->asArr()[0].asNum(1.), sJ->asArr()[1].asNum(1.),
                                  sJ->asArr()[2].asNum(1.)};
            }
            if (const Json *meshJ = nj.get("mesh")) {
                int mi = meshJ->asInt(-1);
                int skinIdx = nj.get("skin") ? nj.get("skin")->asInt(-1) : -1;
                if (mi >= 0 && std::size_t(mi) < meshPrimitives.size()) {
                    for (const SubMesh &tmpl : meshPrimitives[mi]) {
                        SubMesh sm = tmpl;
                        if (skinIdx >= 0 && std::size_t(skinIdx) < model->skeletons.size() && sm.skin)
                            sm.skeletonIndex = skinIdx;
                        node.subMeshes.push_back(int(model->subMeshes.size()));
                        model->subMeshes.push_back(std::move(sm));
                    }
                }
            }
        }
        // Wire parent indices from children lists
        for (std::size_t ni = 0; ni < arr.size(); ++ni) {
            if (const Json *chJ = arr[ni].get("children")) {
                for (const Json &c : chJ->asArr()) {
                    int ci = c.asInt(-1);
                    if (ci >= 0 && std::size_t(ci) < model->nodes.size())
                        model->nodes[ci].parentIndex = int(ni);
                }
            }
        }
        // Populate bone names from their target nodes
        for (auto &skelPtr : model->skeletons) {
            auto *skel = const_cast<Skeleton *>(skelPtr.get());
            for (Bone &bone : skel->bones) {
                if (bone.nodeIndex >= 0 && std::size_t(bone.nodeIndex) < model->nodes.size())
                    bone.name = model->nodes[bone.nodeIndex].name;
            }
        }
    } else {
        // Mesh-only glTF without a nodes array: create one node per mesh
        for (std::size_t mi = 0; mi < meshPrimitives.size(); ++mi) {
            ModelNode node;
            node.name = "mesh_" + std::to_string(mi);
            for (SubMesh &sm : meshPrimitives[mi]) {
                node.subMeshes.push_back(int(model->subMeshes.size()));
                model->subMeshes.push_back(std::move(sm));
            }
            if (!node.subMeshes.empty())
                model->nodes.push_back(std::move(node));
        }
    }

    // 5. Parse animations
    if (const Json *animsJ = doc.root.get("animations")) {
        for (std::size_t ai = 0; ai < animsJ->asArr().size(); ++ai) {
            const Json &aj = animsJ->asArr()[ai];
            AnimationClip clip;
            clip.name = aj.get("name") ? aj.get("name")->asStr() : ("clip_" + std::to_string(ai));
            const Json *samplersJ = aj.get("samplers");
            const Json *channelsJ = aj.get("channels");
            if (!samplersJ || !channelsJ)
                continue;
            std::unordered_map<int, std::size_t> nodeToChannel;
            auto getChannel = [&](int nodeIdx) -> NodeChannel & {
                auto it = nodeToChannel.find(nodeIdx);
                if (it != nodeToChannel.end())
                    return clip.channels[it->second];
                nodeToChannel[nodeIdx] = clip.channels.size();
                NodeChannel nc;
                nc.nodeIndex = nodeIdx;
                clip.channels.push_back(std::move(nc));
                return clip.channels.back();
            };

            for (const Json &cj : channelsJ->asArr()) {
                const Json *target = cj.get("target");
                if (!target || !target->get("node") || !target->get("path"))
                    continue;
                int nodeIdx = target->get("node")->asInt(-1);
                if (nodeIdx < 0 || std::size_t(nodeIdx) >= model->nodes.size())
                    continue;
                int sampIdx = cj.get("sampler") ? cj.get("sampler")->asInt(-1) : -1;
                if (sampIdx < 0 || std::size_t(sampIdx) >= samplersJ->asArr().size())
                    continue;
                const Json &samp = samplersJ->asArr()[sampIdx];
                auto inV = doc.accessor(samp.get("input") ? samp.get("input")->asInt(-1) : -1);
                auto outV = doc.accessor(samp.get("output") ? samp.get("output")->asInt(-1) : -1);
                if (!inV.valid() || !outV.valid())
                    continue;
                std::string interpStr =
                    samp.get("interpolation") ? samp.get("interpolation")->asStr() : "LINEAR";
                bool cubic = (interpStr == "CUBICSPLINE");
                InterpMode mode = (interpStr == "STEP") ? InterpMode::Step : InterpMode::Linear;
                std::size_t nKeys = cubic ? std::min(inV.count, outV.count / 3)
                                          : std::min(inV.count, outV.count);
                const std::string &path = target->get("path")->asStr();
                NodeChannel &nc = getChannel(nodeIdx);

                auto outIndex = [&](std::size_t k) { return cubic ? (k * 3 + 1) : k; };
                if (path == "translation" && outV.compCount == 3) {
                    nc.posInterp = mode;
                    nc.positions.reserve(nKeys);
                    for (std::size_t k = 0; k < nKeys; ++k) {
                        double t = inV.readFloat(k, 0);
                        std::size_t oi = outIndex(k);
                        nc.positions.push_back(
                            {t, {outV.readFloat(oi, 0), outV.readFloat(oi, 1), outV.readFloat(oi, 2)}});
                        clip.duration = std::max(clip.duration, t);
                    }
                } else if (path == "rotation" && outV.compCount == 4) {
                    nc.rotInterp = mode;
                    nc.rotations.reserve(nKeys);
                    for (std::size_t k = 0; k < nKeys; ++k) {
                        double t = inV.readFloat(k, 0);
                        std::size_t oi = outIndex(k);
                        nc.rotations.push_back(
                            {t, Quat::normalize({outV.readFloat(oi, 0), outV.readFloat(oi, 1),
                                                 outV.readFloat(oi, 2), outV.readFloat(oi, 3)})});
                        clip.duration = std::max(clip.duration, t);
                    }
                } else if (path == "scale" && outV.compCount == 3) {
                    nc.scaleInterp = mode;
                    nc.scales.reserve(nKeys);
                    for (std::size_t k = 0; k < nKeys; ++k) {
                        double t = inV.readFloat(k, 0);
                        std::size_t oi = outIndex(k);
                        nc.scales.push_back(
                            {t, {outV.readFloat(oi, 0), outV.readFloat(oi, 1), outV.readFloat(oi, 2)}});
                        clip.duration = std::max(clip.duration, t);
                    }
                }
            }
            if (!clip.channels.empty())
                model->clips.push_back(std::move(clip));
        }
    }

    if (model->subMeshes.empty())
        return LoadResult<ModelAssetPtr>::failure("GltfLoader: model contains no triangle primitives");
    model->recomputeBounds();
    return LoadResult<ModelAssetPtr>::success(std::move(model));
}

LoadResult<ModelAssetPtr> loadBuffersAndParse(GltfDoc &doc,
                                              std::vector<std::uint8_t> embeddedBin) {
    if (const Json *bufsJ = doc.root.get("buffers")) {
        const auto &arr = bufsJ->asArr();
        doc.buffers.resize(arr.size());
        for (std::size_t i = 0; i < arr.size(); ++i) {
            const Json &bj = arr[i];
            if (const Json *uriJ = bj.get("uri")) {
                const std::string &uri = uriJ->asStr();
                if (uri.rfind("data:", 0) == 0) {
                    decodeDataUri(uri, doc.buffers[i]);
                } else if (!uri.empty()) {
                    std::filesystem::path p = std::filesystem::path(uri);
                    if (p.is_relative() && !doc.baseDir.empty())
                        p = doc.baseDir / p;
                    if (!readFileBytes(p, doc.buffers[i]))
                        return LoadResult<ModelAssetPtr>::failure("GltfLoader: missing external buffer '" +
                                                                  p.string() + "'");
                }
            } else if (i == 0 && !embeddedBin.empty()) {
                doc.buffers[i] = std::move(embeddedBin);
            }
        }
    }
    return parseGltfDocument(doc);
}

} // namespace

LoadResult<ModelAssetPtr> ModelLoader::loadGlbMemory(std::span<const std::uint8_t> bytes,
                                                     const std::filesystem::path &baseDir) {
    if (bytes.size() < 20)
        return LoadResult<ModelAssetPtr>::failure("GltfLoader: GLB buffer too small");
    if (readU32Le(bytes.data()) != 0x46546C67u) // "glTF"
        return LoadResult<ModelAssetPtr>::failure("GltfLoader: invalid GLB magic header");
    std::uint32_t version = readU32Le(bytes.data() + 4);
    if (version != 2)
        return LoadResult<ModelAssetPtr>::failure("GltfLoader: unsupported glTF version " +
                                                  std::to_string(version));
    std::uint32_t totalLen = readU32Le(bytes.data() + 8);
    if (totalLen > bytes.size())
        return LoadResult<ModelAssetPtr>::failure("GltfLoader: truncated GLB payload");

    std::string_view jsonChunk;
    std::vector<std::uint8_t> binChunk;
    std::size_t off = 12;
    while (off + 8 <= totalLen) {
        std::uint32_t chunkLen = readU32Le(bytes.data() + off);
        std::uint32_t chunkType = readU32Le(bytes.data() + off + 4);
        off += 8;
        if (off + chunkLen > totalLen)
            return LoadResult<ModelAssetPtr>::failure("GltfLoader: GLB chunk exceeds file length");
        if (chunkType == 0x4E4F534Au && jsonChunk.empty()) { // "JSON"
            jsonChunk = std::string_view(reinterpret_cast<const char *>(bytes.data() + off), chunkLen);
        } else if (chunkType == 0x004E4942u && binChunk.empty()) { // "BIN\0"
            binChunk.assign(bytes.data() + off, bytes.data() + off + chunkLen);
        }
        off += chunkLen;
    }
    if (jsonChunk.empty())
        return LoadResult<ModelAssetPtr>::failure("GltfLoader: GLB missing JSON chunk");

    GltfDoc doc;
    doc.baseDir = baseDir;
    JsonParser parser{jsonChunk.data(), jsonChunk.data() + jsonChunk.size(), {}};
    if (!parser.parseValue(doc.root))
        return LoadResult<ModelAssetPtr>::failure("GltfLoader: JSON parse error: " + parser.err);
    return loadBuffersAndParse(doc, std::move(binChunk));
}

LoadResult<ModelAssetPtr> ModelLoader::loadGltf(const std::filesystem::path &path) {
    std::vector<std::uint8_t> bytes;
    if (!readFileBytes(path, bytes))
        return LoadResult<ModelAssetPtr>::failure("GltfLoader: cannot open '" + path.string() + "'");
    if (bytes.size() >= 4 && readU32Le(bytes.data()) == 0x46546C67u)
        return loadGlbMemory(bytes, path.parent_path());

    GltfDoc doc;
    doc.baseDir = path.parent_path();
    JsonParser parser{reinterpret_cast<const char *>(bytes.data()),
                      reinterpret_cast<const char *>(bytes.data() + bytes.size()),
                      {}};
    if (!parser.parseValue(doc.root))
        return LoadResult<ModelAssetPtr>::failure("GltfLoader: JSON parse error: " + parser.err);
    return loadBuffersAndParse(doc, {});
}
} // namespace starta
