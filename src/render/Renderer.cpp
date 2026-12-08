#include "render/Renderer.hpp"
#include "LightingShaders.hpp"
#include "scene/Scene.hpp"
#include <algorithm>
#include <array>
#include <cmath>
namespace starta {
namespace {
constexpr auto skyVS = R"(#version 330 core
layout(location=0) in vec3 position;
out vec2 uv;
void main() {
    uv = position.xy;
    gl_Position = vec4(uv, 1., 1.);
})";
constexpr auto skyFS = R"(#version 330 core
in vec2 uv;
out vec4 pixel;
uniform vec3 forward, right, sunDirection, sunlight, horizonColor, zenithColor;
uniform float aspect, focal;
uniform int linearOutput;
void main() {
    vec3 ray = normalize(forward + right * uv.x * aspect / focal + cross(right, forward) * uv.y / focal);
    vec3 sky = mix(horizonColor, zenithColor, smoothstep(0., .78, ray.y));
    float alignment = max(dot(ray, sunDirection), 0.);
    float disc = smoothstep(.99991, .99997, alignment);
    vec3 linear = sky + sunlight * (.15 * pow(alignment, 60.) + 2. * disc);
    if (linearOutput != 0) {
        pixel = vec4(linear, 1.);
        return;
    }
    pixel = vec4(mix(12.92 * linear, 1.055 * pow(max(linear, vec3(0.)), vec3(1. / 2.4)) - .055,
                     step(vec3(.0031308), linear)), 1.);
})";

constexpr double texturePeriod = 64.0;
Vec3 wrapOrigin(Vec3 p) {
    return {p.x - std::floor(p.x / texturePeriod) * texturePeriod,
            p.y - std::floor(p.y / texturePeriod) * texturePeriod,
            p.z - std::floor(p.z / texturePeriod) * texturePeriod};
}
double daylightFactor(Vec3 sun, float sunIntensity) {
    return .025 + .975 * smooth(-.10, .25, sun.y) * std::clamp(sunIntensity / .83f, 0.f, 1.f);
}
} // namespace

Renderer::Renderer(GlFunctions &api)
    : gl(api), scene(api, shaders::vertex, shaders::fragment), sky(api, skyVS, skyFS),
      depthOnly(api, shaders::vertex, shaders::depthFragment), shadowMap(api), skyProbe(api),
      textures(api), planarTarget(api), sphere(api), box(api), skyTriangle(api) {
    sphere.upload(ChunkMesher::sphere());
    Mesh cube;
    ChunkMesher::box(cube, {{}, {1, 1, 1}}, {.86, .48, .2});
    box.upload(cube);
    skyTriangle.upload({{-1, -1, 0, 0, 0, 0, 0, 0, 0},
                        {3, -1, 0, 0, 0, 0, 0, 0, 0},
                        {-1, 3, 0, 0, 0, 0, 0, 0, 0}});
}
void Renderer::observe(WorldState &world) {
    terrainSeed = world.router.seeds().world;
    connections.push_back(world.loaded.observe([this](const OnChunkLoaded &e) {
        if (e.chunk.dirtyMesh && e.mesh) {
            upload(e.chunk.coord, *e.mesh);
        }
    }));
    connections.push_back(world.unloaded.observe([this](const OnChunkUnloaded &e) {
        auto node = tiles.extract(e.coord);
        if (!node.empty()) {
            if (retirements.size() == EventQueue::Capacity)
                retirements.dispatch(1);
            auto retired = std::make_shared<decltype(node)>(std::move(node));
            retirements.post([retired] {});
        }
    }));
    connections.push_back(world.regenerated.observe(
        [this](const OnSeedsRegenerated &e) { terrainSeed = e.seeds.world; }));
}
void Renderer::upload(Coord c, const Mesh &mesh) {
    tiles.try_emplace(c, gl).first->second.upload(mesh);
}
void Renderer::release(Coord c) { tiles.erase(c); }
void Renderer::draw(const GpuMesh &mesh) {
    if (stats)
        ++stats->drawCalls;
    mesh.draw();
}
std::size_t Renderer::auxTargetBytes() const {
    std::size_t total = shadowMap.bytes() + skyProbe.bytes() + planarTarget.bytes();
    for (auto &[_, probe] : localProbes)
        total += probe->bytes();
    return total;
}

void Renderer::uploadLights(const Camera &cam, Vec3 forward, const Scene *entities) {
    // Influence-ranked top-8 local lights: prioritizes strong lights illuminating visible geometry
    // in front of the camera instead of naive distance-only selection (Milestone D).
    struct Candidate {
        const Entity *entity = nullptr;
        double score = -1;
    };
    std::array<Candidate, 8> best{};
    size_t count = 0;
    if (entities) {
        for (auto &e : entities->entities()) {
            if (!e->active() || !e->pointLight || e->pointLight->range <= 0 ||
                e->pointLight->intensity <= 0)
                continue;
            const auto &lamp = *e->pointLight;
            Vec3 delta = e->transform.position - cam.position;
            double along = dot(delta, forward);
            // Reject lights whose influence sphere lies entirely behind the camera.
            if (along < -double(lamp.range))
                continue;
            // Distance to the closest point on the camera's forward look ray inside view range.
            double clampedAlong = std::clamp(along, 0., std::max(12., double(lamp.range) * 2.5));
            Vec3 closest = forward * clampedAlong;
            double distToView = length(delta - closest);
            double distCam = length(delta);
            double effDist = std::min(distToView, distCam);
            double reach = std::max(0., 1. - effDist / (double(lamp.range) * 2.2));
            double peakColor = std::max({lamp.color.x, lamp.color.y, lamp.color.z});
            double inFrontBoost = along >= 0 ? 1.5 : 0.65;
            double score =
                double(lamp.intensity) * peakColor * (reach * reach + .02) * inFrontBoost /
                (1. + .04 * distCam);
            size_t pos = 0;
            while (pos < count && best[pos].score >= score)
                ++pos;
            if (pos == best.size())
                continue;
            count = std::min(count + 1, best.size());
            for (size_t k = count - 1; k > pos; --k)
                best[k] = best[k - 1];
            best[pos] = {e.get(), score};
        }
    }
    for (size_t i = 0; i < count; ++i) {
        auto suffix = "[" + std::to_string(i) + "]";
        auto &lamp = *best[i].entity->pointLight;
        scene.uniform(("lampPosition" + suffix).c_str(),
                      best[i].entity->transform.position - cam.position);
        scene.uniform(("lampColor" + suffix).c_str(), lamp.color * lamp.intensity);
        scene.uniform(("lampRange" + suffix).c_str(), lamp.range);
        scene.uniform(("lampDir" + suffix).c_str(), unit(lamp.direction, {0, -1, 0}));
        scene.uniform(("lampCone" + suffix).c_str(), lamp.innerConeCos, lamp.outerConeCos);
    }
    scene.integer("lightCount", GLint(count));
}

void Renderer::render(const Camera &cam, std::span<const RigidBody> bodies, unsigned width,
                      unsigned height, int radius, bool wire, const Scene *entities) {
    renderView(cam, bodies, {width, height}, double(width) / std::max(1u, height), radius, wire,
               entities);
}
void Renderer::render(const Camera &cam, std::span<const RigidBody> bodies, const FrameSize &frame,
                      int radius, bool wire, const Scene *entities) {
    renderView(cam, bodies, frame.scene, frame.aspect, radius, wire, entities);
}

void Renderer::updateLocalProbes(const Scene *entities, std::span<const RigidBody> bodies,
                                 int radius) {
    if (!entities) {
        localProbes.clear();
        return;
    }
    // Prune probes whose entities were destroyed or lost their probe component.
    for (auto it = localProbes.begin(); it != localProbes.end();) {
        auto *e = entities->find(it->first);
        if (!e || !e->reflectionProbe)
            it = localProbes.erase(it);
        else
            ++it;
    }
    // Capture any dirty local reflection probe (on demand, never every frame unless marked dirty).
    GLint prevDraw = 0;
    glGetIntegerv(DrawFramebufferBinding, &prevDraw);
    Projection cubeProj = Projection::perspective(1.0, .08, 250.);
    for (auto &e : entities->entities()) {
        if (!e->active() || !e->reflectionProbe)
            continue;
        auto &rp = *e->reflectionProbe;
        auto [it, created] = localProbes.try_emplace(e->id, nullptr);
        if (created)
            it->second = std::make_unique<SkyProbe>(gl, SkyProbe::resolution);
        if (!rp.dirty && !created)
            continue;
        rp.dirty = false;
        Camera probeCam;
        probeCam.position = e->transform.position;
        for (int f = 0; f < 6; ++f) {
            Vec3 fwd, rgt;
            it->second->beginFace(f, fwd, rgt);
            renderPass(probeCam, fwd, rgt, bodies,
                       {unsigned(SkyProbe::resolution), unsigned(SkyProbe::resolution)}, 1.0,
                       cubeProj, radius, false, entities, true, true, true, {0, 0, 0, 1}, false,
                       false);
        }
        it->second->finishMipmaps();
    }
    gl.BindFramebuffer(DrawFramebuffer, GLuint(prevDraw));
}

void Renderer::updatePlanarReflection(const Camera &cam, std::span<const RigidBody> bodies,
                                      PixelSize sceneSize, double aspect, const Projection &lens,
                                      int radius, const Scene *entities, double waterY) {
    const auto &lighting = entities ? entities->lighting : defaultLighting;
    PixelSize refSize{std::max(1u, sceneSize.x / 2), std::max(1u, sceneSize.y / 2)};
    bool resized = planarTarget.resize(refSize, 1, true);
    unsigned interval = std::max(1u, lighting.planarReflectionInterval);
    bool shouldUpdate = resized || !hasPlanarImage || (planarCounter % interval == 0);
    ++planarCounter;
    if (!shouldUpdate)
        return;

    GLint prevDraw = 0;
    glGetIntegerv(DrawFramebufferBinding, &prevDraw);
    Camera refCam = cam;
    refCam.position.y = 2. * waterY - cam.position.y;
    refCam.pitch = -cam.pitch;
    planarTarget.bind();
    // Keep geometry above the water plane (y >= waterY - 0.02) in camera-relative space.
    Vec4Clip clip{0.f, 1.f, 0.f, float(refCam.position.y - waterY + .02)};
    renderPass(refCam, refCam.forward(), refCam.right(), bodies, refSize, aspect, lens, radius,
               false, entities, true, true, true, clip, true, false);
    gl.BindFramebuffer(DrawFramebuffer, GLuint(prevDraw));
    hasPlanarImage = true;
}

void Renderer::renderView(const Camera &cam, std::span<const RigidBody> bodies, PixelSize viewport,
                          double aspect, int radius, bool wire, const Scene *entities) {
    const auto &lighting = entities ? entities->lighting : defaultLighting;
    const auto &lens = entities ? entities->rig.projection : defaultProjection;
    std::erase_if(assets, [](const auto &entry) { return entry.first.use_count() == 1; });
    textures.prune();

    // Update sky environment cubemap when sky/sun parameters change (Milestone D).
    const auto sun = unit(lighting.sunDirection);
    const auto sunlight = lighting.sunColor * std::max(0.f, lighting.sunIntensity);
    const double daylight = daylightFactor(sun, lighting.sunIntensity);
    skyProbe.updateSky(sky, skyTriangle, sun, sunlight, lighting.horizonColor * daylight,
                       lighting.zenithColor * daylight);

    // Capture any dirty local reflection probes (Milestone E).
    updateLocalProbes(entities, bodies, radius);

    // Check whether any visible planar-reflective water surface exists in this scene (Milestone E).
    bool needsPlanar = false;
    double waterY = 0;
    if (entities) {
        for (auto &e : entities->entities()) {
            if (e->active() && e->mesh && e->mesh->visible && e->mesh->material &&
                e->mesh->material->planarReflection) {
                needsPlanar = true;
                waterY = e->transform.position.y;
                break;
            }
        }
    }
    if (needsPlanar) {
        updatePlanarReflection(cam, bodies, viewport, aspect, lens, radius, entities, waterY);
    } else if (!planarTarget.size().empty()) {
        planarTarget.resize({});
        hasPlanarImage = false;
    }

    renderPass(cam, cam.forward(), cam.right(), bodies, viewport, aspect, lens, radius, wire,
               entities, linearOutput, linearOutput, false, {0, 0, 0, 1}, false, true);
}

void Renderer::renderPass(const Camera &cam, Vec3 forward, Vec3 right,
                          std::span<const RigidBody> bodies, PixelSize viewport, double aspect,
                          const Projection &lens, int radius, bool wire, const Scene *entities,
                          bool outputLinear, bool allowPbr, bool skipPlanar, Vec4Clip clipPlane,
                          bool useClipPlane, bool useShadows) {
    const auto &lighting = entities ? entities->lighting : defaultLighting;
    const auto sun = unit(lighting.sunDirection);
    const auto sunlight = lighting.sunColor * std::max(0.f, lighting.sunIntensity);
    const double daylight = daylightFactor(sun, lighting.sunIntensity);
    const int cascadeCount = std::clamp(lighting.shadowCascades, 1, ShadowMap::maxCascades);

    auto makeBasis = [&](double range) {
        range = std::max(1., range);
        auto lx = unit(cross(std::abs(sun.y) > .99 ? Vec3{0, 0, 1} : Vec3{0, 1, 0}, sun));
        auto ly = cross(sun, lx);
        const double texel = 2 * range / double(shadowMap.resolution());
        Vec3 snap{std::remainder(dot(cam.position, lx), texel) / range,
                  std::remainder(dot(cam.position, ly), texel) / range, 0};
        return LightBasis{lx * (1 / range), ly * (1 / range), sun * (-.5 / range), snap, range};
    };

    bool shadows = useShadows && lighting.shadows && lighting.sunIntensity > 0;
    if (shadows)
        shadowMap.resize(GLsizei(lighting.shadowResolution), cascadeCount);
    double farRange = std::max(1., double(lighting.shadowRange));
    double nearRange =
        cascadeCount == 2 ? std::clamp(double(lighting.shadowNearRange), 2., farRange * .6)
                          : farRange;
    LightBasis basis0 = makeBasis(nearRange);
    LightBasis basis1 = makeBasis(farRange);

    auto uploadBasis0 = [&](ShaderProgram &p, const LightBasis &b) {
        p.uniform("lightX0", b.x);
        p.uniform("lightY0", b.y);
        p.uniform("lightZ0", b.z);
        p.uniform("snap0", b.snap);
    };
    auto uploadBasis1 = [&](ShaderProgram &p, const LightBasis &b) {
        p.uniform("lightX1", b.x);
        p.uniform("lightY1", b.y);
        p.uniform("lightZ1", b.z);
        p.uniform("snap1", b.snap);
    };

    glEnable(GL_DEPTH_TEST);
    if (shadows) {
        if (stats && !skipPlanar)
            stats->begin(GpuPass::Shadow);
        GLint target = 0;
        glGetIntegerv(DrawFramebufferBinding, &target);
        depthOnly.use();
        depthOnly.integer("depthPass", 1);
        depthOnly.uniform("clipPlane", 0.f, 0.f, 0.f, 1.f);
        for (int c = 0; c < cascadeCount; ++c) {
            const auto &b = c == 0 ? basis0 : basis1;
            shadowMap.begin(c);
            uploadBasis0(depthOnly, b);
            drawGeometry(depthOnly, cam, bodies, entities, true, &b, true, false, nullptr, {}, 0,
                         0);
        }
        gl.BindFramebuffer(DrawFramebuffer, GLuint(target));
    }

    if (stats && !skipPlanar)
        stats->begin(GpuPass::Scene);
    glViewport(0, 0, GLsizei(viewport.x), GLsizei(viewport.y));
    glClear(GL_DEPTH_BUFFER_BIT);
    glDisable(GL_DEPTH_TEST);

    auto setupView = [&](ShaderProgram &p) {
        p.use();
        p.uniform("forward", forward);
        p.uniform("right", right);
        p.uniform("aspect", float(aspect));
        p.uniform("focal", float(lens.focal));
        p.uniform("depthScale", lens.depthScale);
        p.uniform("depthBias", lens.depthBias);
        p.uniform("sunDirection", sun);
        p.uniform("sunlight", sunlight);
        p.integer("linearOutput", outputLinear ? 1 : 0);
    };

    setupView(sky);
    sky.uniform("horizonColor", lighting.horizonColor * daylight);
    sky.uniform("zenithColor", lighting.zenithColor * daylight);
    skyTriangle.draw();

    glEnable(GL_DEPTH_TEST);
    if (useClipPlane)
        glEnable(ClipDistance0);
    setupView(scene);
    uploadBasis0(scene, basis0);
    uploadBasis1(scene, basis1);
    scene.uniform("clipPlane", clipPlane.x, clipPlane.y, clipPlane.z, clipPlane.w);
    scene.integer("depthPass", 0);
    scene.integer("shadowEnabled", shadows ? 1 : 0);
    scene.integer("cascadeCount", cascadeCount);
    scene.integer("sunDepth0", 0);
    scene.integer("sunDepth1", 1);
    scene.integer("albedoMap", 2);
    scene.integer("roughnessMap", 3);
    scene.integer("detailMap", 4);
    scene.integer("skyEnv", 5);
    scene.integer("localEnv", 6);
    scene.integer("planarTex", 7);
    scene.uniform("invViewport", 1.f / float(std::max(1u, viewport.x)),
                  1.f / float(std::max(1u, viewport.y)));
    scene.uniform("timeSec", float(elapsedTime));
    scene.uniform("ambient", lighting.ambient * daylight);
    scene.uniform("groundFill", lighting.groundFill * daylight);
    scene.uniform("fogColor", lighting.horizonColor * daylight);
    scene.uniform("horizon", float(radius * Side) * std::max(.01f, lighting.fogDistanceScale));
    scene.uniform("envIntensity", std::max(0.f, lighting.environmentReflections));

    shadowMap.sample(0, Texture0);
    shadowMap.sample(cascadeCount > 1 ? 1 : 0, Texture0 + 1);
    for (GLenum u = 2; u <= 4; ++u) {
        gl.ActiveTexture(Texture0 + u);
        glBindTexture(GL_TEXTURE_2D, textures.whiteTexture());
    }
    skyProbe.bind(Texture0 + 5);

    // Find the nearest active local reflection probe to the camera, if any (Milestone E).
    const SkyProbe *activeLocal = nullptr;
    Vec3 probePos{};
    float probeRadius = 0, probeIntensity = 0;
    if (entities && !localProbes.empty() && !skipPlanar) {
        double bestDist = 1e18;
        for (auto &[id, probe] : localProbes) {
            auto *e = entities->find(id);
            if (!e || !e->reflectionProbe)
                continue;
            double d = length(e->transform.position - cam.position);
            if (d < bestDist) {
                bestDist = d;
                activeLocal = probe.get();
                probePos = e->transform.position;
                probeRadius = e->reflectionProbe->radius;
                probeIntensity = e->reflectionProbe->intensity;
            }
        }
    }
    if (activeLocal)
        activeLocal->bind(Texture0 + 6);
    else
        skyProbe.bind(Texture0 + 6);

    gl.ActiveTexture(Texture0 + 7);
    glBindTexture(GL_TEXTURE_2D,
                  (!skipPlanar && hasPlanarImage) ? planarTarget.colorTexture()
                                                  : textures.whiteTexture());

    uploadLights(cam, forward, entities);
    if (wire)
        glPolygonMode(GL_FRONT_AND_BACK, GL_LINE);
    drawGeometry(scene, cam, bodies, entities, false, nullptr, skipPlanar, allowPbr, activeLocal,
                 probePos, probeRadius, probeIntensity);
    if (wire)
        glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
    if (useClipPlane)
        glDisable(ClipDistance0);
    gl.ActiveTexture(Texture0);
    glBindTexture(GL_TEXTURE_2D, 0);
    if (stats && !skipPlanar)
        stats->end();
}

void Renderer::drawGeometry(ShaderProgram &pass, const Camera &cam, std::span<const RigidBody> bodies,
                            const Scene *entities, bool depthPass, const LightBasis *cullBasis,
                            bool skipPlanar, bool forcePbr, const SkyProbe *activeLocalProbe,
                            Vec3 localProbePos, float localProbeRadius, float localProbeIntensity) {
    auto visibleInShadow = [&](Vec3 relPos, double boundRadius) {
        if (!cullBasis)
            return true;
        double pad = boundRadius / cullBasis->range;
        double lx = dot(relPos, cullBasis->x) + cullBasis->snap.x;
        double ly = dot(relPos, cullBasis->y) + cullBasis->snap.y;
        double lz = dot(relPos, cullBasis->z) + cullBasis->snap.z;
        return std::abs(lx) <= 1. + pad && std::abs(ly) <= 1. + pad && std::abs(lz) <= 1. + pad;
    };

    pass.uniform("axisX", {1, 0, 0});
    pass.uniform("axisY", {0, 1, 0});
    pass.uniform("axisZ", {0, 0, 1});
    pass.uniform("tint", {1, 1, 1});
    pass.uniform("emission", 0.f);
    pass.uniform("scale", Vec3{1, 1, 1});

    // 1. Streamed procedural terrain chunks (world-space triplanar mapping in Milestone C).
    if (!depthPass) {
        pass.integer("terrainMode", forcePbr ? 1 : 0);
        pass.integer("pbrEnabled", forcePbr ? 1 : 0);
        pass.integer("useTriplanar", 1);
        pass.integer("hasAlbedoMap", 0);
        pass.integer("hasRoughnessMap", 0);
        pass.integer("hasUv", 0);
        pass.integer("planarWater", 0);
        pass.uniform("roughness", .88f);
        pass.uniform("metallic", 0.f);
        pass.uniform("uvScale", .22f);
        pass.uniform("localProbeBlend", 0.f);
        if (forcePbr) {
            gl.ActiveTexture(Texture0 + 2);
            glBindTexture(GL_TEXTURE_2D, textures.get(ProceduralTexture::Grass, terrainSeed));
            gl.ActiveTexture(Texture0 + 3);
            glBindTexture(GL_TEXTURE_2D, textures.get(ProceduralTexture::CliffRock, terrainSeed));
            gl.ActiveTexture(Texture0 + 4);
            glBindTexture(GL_TEXTURE_2D, textures.get(ProceduralTexture::DirtRoad, terrainSeed));
        }
    }
    const double chunkRadius = double(Side) * 1.3;
    for (auto &[coord, mesh] : tiles) {
        Vec3 worldOrigin = origin(coord);
        Vec3 rel = worldOrigin - cam.position;
        if (!visibleInShadow(rel + Vec3{Side * .5, 16, Side * .5}, chunkRadius))
            continue;
        pass.uniform("offset", rel);
        if (!depthPass)
            pass.uniform("worldOriginMod", wrapOrigin(worldOrigin));
        draw(mesh);
    }

    // 2. Standalone RigidBody debug shapes.
    if (!depthPass) {
        pass.integer("terrainMode", 0);
        pass.integer("useTriplanar", 0);
        pass.uniform("roughness", .75f);
        pass.uniform("metallic", 0.f);
    }
    for (size_t i = 1; i < bodies.size(); ++i) {
        auto &b = bodies[i];
        Vec3 rel = b.position - cam.position;
        auto ext = b.extent();
        if (!visibleInShadow(rel, length(ext)))
            continue;
        pass.uniform("offset", rel);
        pass.uniform("scale", ext);
        if (!depthPass)
            pass.uniform("worldOriginMod", wrapOrigin(b.position));
        draw(b.shape == Shape::Box ? box : sphere);
    }

    // 3. Scene entities (with interpolation, materials, probes and planar water).
    if (entities) {
        const double alpha = entities->interpolationAlpha();
        for (auto &e : entities->entities()) {
            if (!e->active() || !e->mesh || !e->mesh->visible || !e->mesh->asset ||
                (depthPass && !e->mesh->castsShadow))
                continue;
            const auto &m = *e->mesh;
            bool isWater = m.material && m.material->planarReflection;
            if (skipPlanar && isWater)
                continue;

            const TransformComponent tr =
                (entities->interpolateTransforms && e->body) ? e->transform.interpolated(alpha)
                                                             : e->transform;
            Vec3 rel = tr.position - cam.position;
            double boundRadius = std::max({std::abs(tr.scale.x), std::abs(tr.scale.y),
                                           std::abs(tr.scale.z)}) *
                                 1.75;
            if (!visibleInShadow(rel, boundRadius))
                continue;

            auto [it, fresh] = assets.try_emplace(m.asset, gl);
            if (fresh)
                it->second.upload(*m.asset);
            auto r = tr.right(), f = tr.forward();
            pass.uniform("axisX", r);
            pass.uniform("axisY", cross(r, f));
            pass.uniform("axisZ", f * (-1));
            pass.uniform("offset", rel);
            pass.uniform("scale", tr.scale);
            if (!depthPass) {
                pass.uniform("worldOriginMod", wrapOrigin(tr.position));
                const MaterialAsset *mat = m.material.get();
                bool usePbr = forcePbr || mat != nullptr;
                Vec3 combinedTint = mat ? Vec3{m.tint.x * mat->baseColor.x,
                                               m.tint.y * mat->baseColor.y,
                                               m.tint.z * mat->baseColor.z}
                                        : m.tint;
                pass.uniform("tint", combinedTint);
                pass.uniform("emission", m.emission + (mat ? mat->emission : 0.f));
                pass.integer("pbrEnabled", usePbr ? 1 : 0);
                pass.integer("terrainMode", 0);
                pass.integer("hasUv", it->second.hasUvs() ? 1 : 0);
                pass.integer("planarWater", (!skipPlanar && isWater && hasPlanarImage) ? 1 : 0);
                if (mat) {
                    pass.uniform("roughness", mat->roughness);
                    pass.uniform("metallic", mat->metallic);
                    pass.uniform("uvScale", mat->uvScale);
                    pass.integer("useTriplanar", mat->triplanar ? 1 : 0);
                    GLuint albedoId = mat->customAlbedo
                                          ? textures.get(mat->customAlbedo)
                                          : (mat->texture != ProceduralTexture::None
                                                 ? textures.get(mat->texture, terrainSeed)
                                                 : 0);
                    pass.integer("hasAlbedoMap", albedoId ? 1 : 0);
                    if (albedoId) {
                        gl.ActiveTexture(Texture0 + 2);
                        glBindTexture(GL_TEXTURE_2D, albedoId);
                    }
                    GLuint roughId =
                        mat->customRoughness ? textures.get(mat->customRoughness) : 0;
                    pass.integer("hasRoughnessMap", roughId ? 1 : 0);
                    if (roughId) {
                        gl.ActiveTexture(Texture0 + 3);
                        glBindTexture(GL_TEXTURE_2D, roughId);
                    }
                } else {
                    pass.uniform("roughness", .85f);
                    pass.uniform("metallic", 0.f);
                    pass.uniform("uvScale", 1.f);
                    pass.integer("useTriplanar", 0);
                    pass.integer("hasAlbedoMap", 0);
                    pass.integer("hasRoughnessMap", 0);
                }
                float probeBlend = 0.f;
                if (activeLocalProbe && localProbeRadius > 0.f) {
                    double d = length(tr.position - localProbePos);
                    probeBlend =
                        float(smooth(double(localProbeRadius), double(localProbeRadius) * .35, d)) *
                        localProbeIntensity;
                }
                pass.uniform("localProbeBlend", std::clamp(probeBlend, 0.f, 1.f));
            }
            draw(it->second);
        }
    }
}
} // namespace starta
