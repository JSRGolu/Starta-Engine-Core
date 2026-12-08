#include "assets/ModelLoader.hpp"
#include "assets/TextureLoader.hpp"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <fstream>
#include <sstream>
#include <unordered_map>
namespace starta {
namespace {

std::string trim(std::string_view sv) {
    std::size_t s = 0, e = sv.size();
    while (s < e && std::isspace(static_cast<unsigned char>(sv[s])))
        ++s;
    while (e > s && std::isspace(static_cast<unsigned char>(sv[e - 1])))
        --e;
    return std::string(sv.substr(s, e - s));
}

std::string toLower(std::string s) {
    for (char &c : s)
        c = char(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

bool readFileText(const std::filesystem::path &path, std::string &out) {
    std::ifstream in(path, std::ios::binary);
    if (!in)
        return false;
    std::ostringstream ss;
    ss << in.rdbuf();
    out = ss.str();
    return true;
}

struct MtlTexArg {
    std::string filename;
    float bumpMultiplier = 1.f;
};

MtlTexArg parseMtlTextureLine(std::string_view rest) {
    MtlTexArg out;
    std::istringstream ss{std::string(rest)};
    std::string tok;
    std::vector<std::string> tokens;
    while (ss >> tok)
        tokens.push_back(tok);
    for (std::size_t i = 0; i < tokens.size();) {
        const std::string &t = tokens[i];
        if (t == "-bm" && i + 1 < tokens.size()) {
            out.bumpMultiplier = std::strtof(tokens[i + 1].c_str(), nullptr);
            i += 2;
        } else if ((t == "-o" || t == "-s" || t == "-t") && i + 1 < tokens.size()) {
            ++i;
            int consumed = 0;
            while (i < tokens.size() && consumed < 3 && !tokens[i].empty() &&
                   (std::isdigit(static_cast<unsigned char>(tokens[i][0])) || tokens[i][0] == '-' ||
                    tokens[i][0] == '.')) {
                ++i;
                ++consumed;
            }
        } else if ((t == "-blendu" || t == "-blendv" || t == "-clamp" || t == "-imfchan" ||
                    t == "-texres") &&
                   i + 1 < tokens.size()) {
            i += 2;
        } else if (t == "-mm" && i + 2 < tokens.size()) {
            i += 3;
        } else {
            for (std::size_t j = i; j < tokens.size(); ++j) {
                if (!out.filename.empty())
                    out.filename += ' ';
                out.filename += tokens[j];
            }
            break;
        }
    }
    return out;
}

void parseMtlText(std::string_view mtlText, const std::filesystem::path &baseDir,
                  std::unordered_map<std::string, std::shared_ptr<MaterialAsset>> &mats,
                  std::unordered_map<std::string, TextureImagePtr> &texMemo) {
    auto loadTex = [&](const std::string &rel, bool srgb) -> TextureImagePtr {
        if (rel.empty())
            return {};
        std::string key = rel + (srgb ? "|s" : "|l");
        if (auto it = texMemo.find(key); it != texMemo.end())
            return it->second;
        std::filesystem::path p = std::filesystem::path(rel);
        if (p.is_relative() && !baseDir.empty())
            p = baseDir / p;
        auto r = srgb ? TextureLoader::loadAlbedo(p, true) : TextureLoader::loadLinear(p, true);
        if (r) {
            texMemo[key] = r.value;
            return r.value;
        }
        return {};
    };

    std::shared_ptr<MaterialAsset> cur;
    std::istringstream in{std::string(mtlText)};
    std::string line;
    while (std::getline(in, line)) {
        if (auto hash = line.find('#'); hash != std::string::npos)
            line.resize(hash);
        line = trim(line);
        if (line.empty())
            continue;
        std::istringstream ls(line);
        std::string cmd;
        ls >> cmd;
        std::string cmdLow = toLower(cmd);
        std::string rest;
        std::getline(ls, rest);
        rest = trim(rest);

        if (cmdLow == "newmtl") {
            cur = std::make_shared<MaterialAsset>();
            cur->roughness = .75f;
            mats[rest] = cur;
            continue;
        }
        if (!cur)
            continue;
        if (cmdLow == "kd") {
            std::istringstream vs(rest);
            double r = 1, g = 1, b = 1;
            if (vs >> r >> g >> b)
                cur->baseColor = {r, g, b};
        } else if (cmdLow == "ke") {
            std::istringstream vs(rest);
            double r = 0, g = 0, b = 0;
            if (vs >> r >> g >> b) {
                double m = std::max({r, g, b});
                if (m > 1e-4) {
                    cur->emissiveColor = {r, g, b};
                    cur->emission = float(m);
                }
            }
        } else if (cmdLow == "pr") {
            cur->roughness = std::clamp(std::strtof(rest.c_str(), nullptr), .04f, 1.f);
        } else if (cmdLow == "ns") {
            float ns = std::max(0.f, std::strtof(rest.c_str(), nullptr));
            cur->roughness = std::clamp(std::sqrt(2.f / (ns + 2.f)), .04f, 1.f);
        } else if (cmdLow == "pm") {
            cur->metallic = std::clamp(std::strtof(rest.c_str(), nullptr), 0.f, 1.f);
        } else if (cmdLow == "map_kd") {
            auto arg = parseMtlTextureLine(rest);
            if (auto img = loadTex(arg.filename, true))
                cur->customAlbedo = img;
        } else if (cmdLow == "map_pr" || cmdLow == "map_ns") {
            auto arg = parseMtlTextureLine(rest);
            if (auto img = loadTex(arg.filename, false))
                cur->customRoughness = img;
        } else if (cmdLow == "map_bump" || cmdLow == "bump" || cmdLow == "norm") {
            auto arg = parseMtlTextureLine(rest);
            if (auto img = loadTex(arg.filename, false)) {
                cur->customNormal = img;
                cur->normalStrength = arg.bumpMultiplier;
            }
        } else if (cmdLow == "disp") {
            auto arg = parseMtlTextureLine(rest);
            if (auto img = loadTex(arg.filename, false)) {
                cur->customHeight = img;
                if (cur->heightScale <= 0.f)
                    cur->heightScale = .03f;
            }
        } else if (cmdLow == "map_ke") {
            auto arg = parseMtlTextureLine(rest);
            if (auto img = loadTex(arg.filename, true)) {
                cur->customEmissive = img;
                if (cur->emissiveColor.x + cur->emissiveColor.y + cur->emissiveColor.z < 1e-4)
                    cur->emissiveColor = {1, 1, 1};
            }
        } else if (cmdLow == "map_ka" || cmdLow == "map_ao") {
            auto arg = parseMtlTextureLine(rest);
            if (auto img = loadTex(arg.filename, false))
                cur->customAo = img;
        }
    }
}

struct ObjIndex {
    int v = -1, vt = -1, vn = -1;
};

int resolveObjIdx(int raw, std::size_t count) {
    if (raw > 0)
        return raw - 1;
    if (raw < 0)
        return int(count) + raw;
    return -1;
}

ObjIndex parseFaceCorner(std::string_view tok, std::size_t nv, std::size_t nvt, std::size_t nvn) {
    ObjIndex idx;
    auto s1 = tok.find('/');
    auto parseNum = [](std::string_view s) -> int {
        if (s.empty())
            return 0;
        return std::atoi(std::string(s).c_str());
    };
    if (s1 == std::string_view::npos) {
        idx.v = resolveObjIdx(parseNum(tok), nv);
        return idx;
    }
    idx.v = resolveObjIdx(parseNum(tok.substr(0, s1)), nv);
    auto s2 = tok.find('/', s1 + 1);
    if (s2 == std::string_view::npos) {
        idx.vt = resolveObjIdx(parseNum(tok.substr(s1 + 1)), nvt);
    } else {
        idx.vt = resolveObjIdx(parseNum(tok.substr(s1 + 1, s2 - s1 - 1)), nvt);
        idx.vn = resolveObjIdx(parseNum(tok.substr(s2 + 1)), nvn);
    }
    return idx;
}

struct SubBuilder {
    std::string name;
    std::string matName;
    std::shared_ptr<Mesh> mesh = std::make_shared<Mesh>();
    std::shared_ptr<std::vector<float>> uvs = std::make_shared<std::vector<float>>();
    bool hasAnyUv = false;
};

} // namespace

LoadResult<ModelAssetPtr> ModelLoader::load(const std::filesystem::path &path) {
    std::string ext = toLower(path.extension().string());
    if (ext == ".obj")
        return loadObj(path);
    if (ext == ".glb" || ext == ".gltf")
        return loadGltf(path);
    return LoadResult<ModelAssetPtr>::failure("ModelLoader: unsupported format '" + ext +
                                              "' (supported: .obj, .glb, .gltf)");
}

LoadResult<ModelAssetPtr> ModelLoader::loadObj(const std::filesystem::path &path) {
    std::string text;
    if (!readFileText(path, text))
        return LoadResult<ModelAssetPtr>::failure("ObjLoader: cannot open '" + path.string() + "'");
    return loadObjMemory(text, {}, path.parent_path());
}

LoadResult<ModelAssetPtr> ModelLoader::loadObjMemory(std::string_view objText,
                                                     std::string_view mtlText,
                                                     const std::filesystem::path &baseDir) {
    std::vector<Vec3> positions;
    std::vector<Vec3> colors;
    std::vector<Vec3> normals;
    std::vector<std::array<float, 2>> texcoords;

    std::unordered_map<std::string, std::shared_ptr<MaterialAsset>> materials;
    std::unordered_map<std::string, TextureImagePtr> texMemo;
    if (!mtlText.empty())
        parseMtlText(mtlText, baseDir, materials, texMemo);

    std::string currentObj = "mesh";
    std::string currentMat;
    std::unordered_map<std::string, std::size_t> builderIndex;
    std::vector<SubBuilder> builders;

    auto getBuilder = [&]() -> SubBuilder & {
        std::string key = currentObj + "\x1f" + currentMat;
        if (auto it = builderIndex.find(key); it != builderIndex.end())
            return builders[it->second];
        builderIndex[key] = builders.size();
        builders.push_back(SubBuilder{currentObj, currentMat});
        return builders.back();
    };

    std::istringstream in{std::string(objText)};
    std::string line;
    std::vector<ObjIndex> poly;
    while (std::getline(in, line)) {
        if (auto hash = line.find('#'); hash != std::string::npos)
            line.resize(hash);
        line = trim(line);
        if (line.empty())
            continue;
        std::istringstream ls(line);
        std::string cmd;
        ls >> cmd;
        if (cmd == "v") {
            double x = 0, y = 0, z = 0, r = 1, g = 1, b = 1;
            if (ls >> x >> y >> z) {
                positions.push_back({x, y, z});
                if (ls >> r >> g >> b)
                    colors.push_back({r, g, b});
                else
                    colors.push_back({1, 1, 1});
            }
        } else if (cmd == "vn") {
            double x = 0, y = 1, z = 0;
            if (ls >> x >> y >> z)
                normals.push_back(unit({x, y, z}));
        } else if (cmd == "vt") {
            float u = 0, v = 0;
            if (ls >> u >> v)
                texcoords.push_back({u, v});
        } else if (cmd == "o" || cmd == "g") {
            std::string rest;
            std::getline(ls, rest);
            rest = trim(rest);
            if (!rest.empty())
                currentObj = rest;
        } else if (cmd == "mtllib") {
            std::string rest;
            std::getline(ls, rest);
            rest = trim(rest);
            if (!rest.empty() && !baseDir.empty()) {
                std::string loaded;
                if (readFileText(baseDir / rest, loaded))
                    parseMtlText(loaded, baseDir, materials, texMemo);
            }
        } else if (cmd == "usemtl") {
            std::string rest;
            std::getline(ls, rest);
            currentMat = trim(rest);
        } else if (cmd == "f") {
            poly.clear();
            std::string tok;
            while (ls >> tok) {
                auto idx = parseFaceCorner(tok, positions.size(), texcoords.size(), normals.size());
                if (idx.v >= 0 && std::size_t(idx.v) < positions.size())
                    poly.push_back(idx);
            }
            if (poly.size() < 3)
                continue;
            SubBuilder &sb = getBuilder();
            for (std::size_t i = 1; i + 1 < poly.size(); ++i) {
                ObjIndex tri[3] = {poly[0], poly[i], poly[i + 1]};
                Vec3 p0 = positions[tri[0].v], p1 = positions[tri[1].v], p2 = positions[tri[2].v];
                Vec3 faceN = unit(cross(p1 - p0, p2 - p0));
                if (length(faceN) < 1e-6)
                    faceN = {0, 1, 0};
                for (const auto &c : tri) {
                    Vec3 p = positions[c.v];
                    Vec3 col = colors[c.v];
                    Vec3 n = (c.vn >= 0 && std::size_t(c.vn) < normals.size()) ? normals[c.vn]
                                                                               : faceN;
                    sb.mesh->push_back(
                        {float(p.x), float(p.y), float(p.z), float(n.x), float(n.y), float(n.z),
                         float(col.x), float(col.y), float(col.z)});
                    if (c.vt >= 0 && std::size_t(c.vt) < texcoords.size()) {
                        sb.uvs->push_back(texcoords[c.vt][0]);
                        sb.uvs->push_back(texcoords[c.vt][1]);
                        sb.hasAnyUv = true;
                    } else {
                        sb.uvs->push_back(0.f);
                        sb.uvs->push_back(0.f);
                    }
                }
            }
        }
    }

    auto model = std::make_shared<ModelAsset>();
    std::unordered_map<std::string, int> objToNode;
    for (auto &sb : builders) {
        if (sb.mesh->empty())
            continue;
        SubMesh sm;
        sm.name = sb.name;
        sm.mesh = sb.mesh;
        if (sb.hasAnyUv)
            sm.uvs = sb.uvs;
        if (auto it = materials.find(sb.matName); it != materials.end())
            sm.material = it->second;
        int subIdx = int(model->subMeshes.size());
        model->subMeshes.push_back(std::move(sm));

        auto it = objToNode.find(sb.name);
        if (it == objToNode.end()) {
            ModelNode node;
            node.name = sb.name;
            node.subMeshes.push_back(subIdx);
            objToNode[sb.name] = int(model->nodes.size());
            model->nodes.push_back(std::move(node));
        } else {
            model->nodes[it->second].subMeshes.push_back(subIdx);
        }
    }

    if (model->subMeshes.empty())
        return LoadResult<ModelAssetPtr>::failure("ObjLoader: no geometry found in OBJ data");
    model->recomputeBounds();
    return LoadResult<ModelAssetPtr>::success(std::move(model));
}
} // namespace starta
