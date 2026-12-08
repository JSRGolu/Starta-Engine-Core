#include "assets/ModelAsset.hpp"
#include "scene/AnimationPlayer.hpp"
#include "scene/Entity.hpp"
#include "scene/Scene.hpp"
#include <algorithm>
#include <cmath>
namespace starta {
void ModelAsset::recomputeBounds() {
    bool any = false;
    Vec3 lo{}, hi{};
    auto include = [&](Vec3 p) {
        if (!any) {
            lo = hi = p;
            any = true;
        } else {
            lo.x = std::min(lo.x, p.x);
            lo.y = std::min(lo.y, p.y);
            lo.z = std::min(lo.z, p.z);
            hi.x = std::max(hi.x, p.x);
            hi.y = std::max(hi.y, p.y);
            hi.z = std::max(hi.z, p.z);
        }
    };
    for (auto &sm : subMeshes) {
        bool smAny = false;
        Vec3 sLo{}, sHi{};
        if (sm.mesh) {
            for (const auto &v : *sm.mesh) {
                Vec3 p{v.x, v.y, v.z};
                if (!smAny) {
                    sLo = sHi = p;
                    smAny = true;
                } else {
                    sLo.x = std::min(sLo.x, p.x);
                    sLo.y = std::min(sLo.y, p.y);
                    sLo.z = std::min(sLo.z, p.z);
                    sHi.x = std::max(sHi.x, p.x);
                    sHi.y = std::max(sHi.y, p.y);
                    sHi.z = std::max(sHi.z, p.z);
                }
            }
        }
        sm.boundsMin = sLo;
        sm.boundsMax = sHi;
    }
    // Compute world bounds across all nodes.
    std::vector<WorldTransform> world(nodes.size());
    std::vector<bool> ready(nodes.size(), false);
    auto resolve = [&](auto &&self, size_t idx) -> WorldTransform {
        if (ready[idx])
            return world[idx];
        const auto &n = nodes[idx];
        TransformComponent tc;
        tc.position = n.position;
        tc.orientation = n.rotation;
        tc.scale = n.scale;
        WorldTransform local = tc.toWorld();
        if (n.parentIndex >= 0 && size_t(n.parentIndex) < nodes.size())
            world[idx] = WorldTransform::compose(self(self, size_t(n.parentIndex)), local);
        else
            world[idx] = local;
        ready[idx] = true;
        return world[idx];
    };
    if (nodes.empty()) {
        for (const auto &sm : subMeshes) {
            include(sm.boundsMin);
            include(sm.boundsMax);
        }
    } else {
        for (size_t i = 0; i < nodes.size(); ++i) {
            WorldTransform wt = resolve(resolve, i);
            for (int smIdx : nodes[i].subMeshes) {
                if (smIdx < 0 || size_t(smIdx) >= subMeshes.size())
                    continue;
                const auto &sm = subMeshes[size_t(smIdx)];
                Vec3 corners[2] = {sm.boundsMin, sm.boundsMax};
                for (int cx = 0; cx < 2; ++cx)
                    for (int cy = 0; cy < 2; ++cy)
                        for (int cz = 0; cz < 2; ++cz)
                            include(wt.transformPoint(
                                {corners[cx].x, corners[cy].y, corners[cz].z}));
            }
        }
    }
    boundsMin = lo;
    boundsMax = hi;
    boundingRadius = any ? std::max(length(lo), length(hi)) : 1.;
}

Entity &ModelAsset::spawnInto(Scene &scene, std::string name, Vec3 position) const {
    auto selfPtr = std::make_shared<ModelAsset>(*this);
    Entity &root = scene.spawn(std::move(name), position);
    const std::uint64_t rootId = root.id;

    std::vector<std::uint64_t> nodeIds(nodes.size(), 0);
    std::vector<std::uint64_t> skinnedIds;

    auto attachSubMesh = [&](Entity &target, const SubMesh &sm) {
        MeshComponent mc;
        mc.asset = sm.mesh;
        mc.uvs = sm.uvs;
        mc.skin = sm.skin;
        mc.material = sm.material;
        mc.doubleSided = sm.doubleSided || (sm.material && sm.material->doubleSided);
        target.mesh = std::move(mc);
        if (sm.skin && sm.skeletonIndex >= 0 && size_t(sm.skeletonIndex) < skeletons.size()) {
            SkinnedMeshComponent sk;
            sk.skeleton = skeletons[size_t(sm.skeletonIndex)];
            target.skinnedMesh = std::move(sk);
            skinnedIds.push_back(target.id);
        }
    };

    if (nodes.empty()) {
        for (size_t i = 0; i < subMeshes.size(); ++i) {
            const auto &sm = subMeshes[i];
            if (subMeshes.size() == 1) {
                attachSubMesh(root, sm);
            } else {
                auto &child = scene.spawn(sm.name.empty() ? "SubMesh_" + std::to_string(i) : sm.name);
                child.setParent(rootId);
                attachSubMesh(child, sm);
            }
        }
    } else {
        // First pass: spawn every node entity with its local transform.
        for (size_t i = 0; i < nodes.size(); ++i) {
            const auto &n = nodes[i];
            auto &ne = scene.spawn(n.name.empty() ? "Node_" + std::to_string(i) : n.name,
                                   n.position);
            ne.transform.orientation = n.rotation;
            ne.transform.scale = n.scale;
            nodeIds[i] = ne.id;
        }
        // Second pass: link parent-child hierarchy (handles any node ordering in glTF).
        for (size_t i = 0; i < nodes.size(); ++i) {
            auto *ne = scene.find(nodeIds[i]);
            if (!ne)
                continue;
            int p = nodes[i].parentIndex;
            if (p >= 0 && size_t(p) < nodeIds.size() && nodeIds[size_t(p)] != 0)
                ne->setParent(nodeIds[size_t(p)]);
            else
                ne->setParent(rootId);
        }
        // Third pass: attach sub-meshes to their owning nodes.
        for (size_t i = 0; i < nodes.size(); ++i) {
            const auto &n = nodes[i];
            auto *ne = scene.find(nodeIds[i]);
            if (!ne || n.subMeshes.empty())
                continue;
            if (n.subMeshes.size() == 1) {
                int smIdx = n.subMeshes[0];
                if (smIdx >= 0 && size_t(smIdx) < subMeshes.size())
                    attachSubMesh(*ne, subMeshes[size_t(smIdx)]);
            } else {
                for (int smIdx : n.subMeshes) {
                    if (smIdx < 0 || size_t(smIdx) >= subMeshes.size())
                        continue;
                    const auto &sm = subMeshes[size_t(smIdx)];
                    auto &sub = scene.spawn(sm.name.empty() ? n.name + "_part" : sm.name);
                    sub.setParent(nodeIds[i]);
                    attachSubMesh(sub, sm);
                }
            }
        }
        // Fourth pass: map every skeleton bone to its spawned node entity.
        for (auto sid : skinnedIds) {
            auto *se = scene.find(sid);
            if (!se || !se->skinnedMesh || !se->skinnedMesh->skeleton)
                continue;
            auto &sk = *se->skinnedMesh;
            sk.boneEntities.resize(sk.skeleton->bones.size(), 0);
            sk.palette.resize(std::min(sk.skeleton->bones.size(), Skeleton::maxBones),
                              Mat4::identity());
            for (size_t b = 0; b < sk.skeleton->bones.size(); ++b) {
                int ni = sk.skeleton->bones[b].nodeIndex;
                if (ni >= 0 && size_t(ni) < nodeIds.size())
                    sk.boneEntities[b] = nodeIds[size_t(ni)];
            }
        }
    }

    if (!clips.empty() || !skinnedIds.empty()) {
        if (auto *r = scene.find(rootId))
            r->attach<AnimationPlayer>(std::move(selfPtr), std::move(nodeIds),
                                       std::move(skinnedIds));
    }
    return *scene.find(rootId);
}
} // namespace starta
