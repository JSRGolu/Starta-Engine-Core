#include "render/Renderer.hpp"
#include "scene/Scene.hpp"
#include "LightingShaders.hpp"
#include <array>
namespace starta {
namespace {
constexpr auto skyVS = R"(#version 330 core
layout(location=0) in vec3 position;out vec2 uv;
void main(){uv=position.xy;gl_Position=vec4(uv,1.,1.);})";
constexpr auto skyFS = R"(#version 330 core
in vec2 uv;out vec4 pixel;uniform vec3 forward,right,sunDirection,sunlight,horizonColor,zenithColor;uniform float aspect,focal;
void main(){vec3 ray=normalize(forward+right*uv.x*aspect/focal+cross(right,forward)*uv.y/focal);
vec3 sky=mix(horizonColor,zenithColor,smoothstep(0.,.78,ray.y));
float alignment=max(dot(ray,sunDirection),0.);
float disc=smoothstep(.99991,.99997,alignment);
vec3 linear=sky+sunlight*(.15*pow(alignment,60.)+2.*disc);
pixel=vec4(mix(12.92*linear,1.055*pow(linear,vec3(1./2.4))-.055,step(vec3(.0031308),linear)),1.);})";
} // namespace
Renderer::Renderer(GlFunctions &api)
    : gl(api), scene(api, shaders::vertex, shaders::fragment), sky(api, skyVS, skyFS),
      depthOnly(api, shaders::vertex, shaders::depthFragment), shadowMap(api), sphere(api), box(api),
      skyTriangle(api) {
    sphere.upload(ChunkMesher::sphere());
    Mesh cube;
    ChunkMesher::box(cube, {{}, {1, 1, 1}}, {.86, .48, .2});
    box.upload(cube);
    skyTriangle.upload({{-1, -1, 0, 0, 0, 0, 0, 0, 0},
                        {3, -1, 0, 0, 0, 0, 0, 0, 0},
                        {-1, 3, 0, 0, 0, 0, 0, 0, 0}});
}
void Renderer::observe(WorldState &world) {
    connections.push_back(world.loaded.observe([this](const OnChunkLoaded &e) {
        if (e.chunk.dirtyMesh && e.mesh) {
            upload(e.chunk.coord, *e.mesh);
        }
    }));
    connections.push_back(world.unloaded.observe([this](const OnChunkUnloaded &e) {
        auto node = tiles.extract(e.coord);
        if (!node.empty()) {
            // Transfer ownership of this exact generation; a reload at the same key stays alive.
            if (retirements.size() == EventQueue::Capacity)
                retirements.dispatch(1);
            auto retired = std::make_shared<decltype(node)>(std::move(node));
            retirements.post([retired] {});
        }
    }));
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
void Renderer::render(const Camera &cam, std::span<const RigidBody> bodies, unsigned width,
                      unsigned height, int radius, bool wire, const Scene *entities) {
    renderView(cam, bodies, {width, height}, double(width) / std::max(1u, height), radius, wire,
               entities);
}
void Renderer::render(const Camera &cam, std::span<const RigidBody> bodies, const FrameSize &frame,
                      int radius, bool wire, const Scene *entities) {
    renderView(cam, bodies, frame.scene, frame.aspect, radius, wire, entities);
}
void Renderer::renderView(const Camera &cam, std::span<const RigidBody> bodies, PixelSize viewport,
                          double aspect, int radius, bool wire, const Scene *entities) {
    const auto &lens = entities ? entities->rig.projection : defaultProjection;
    const auto &lighting=entities ? entities->lighting : defaultLighting;
    const auto sun=unit(lighting.sunDirection);
    const auto sunlight=lighting.sunColor*std::max(0.f,lighting.sunIntensity);
    const double range=std::max(1.f,lighting.shadowRange);
    const auto x=unit(cross(std::abs(sun.y)>.99 ? Vec3{0,0,1} : Vec3{0,1,0},sun));
    const auto y=cross(sun,x);
    // Coordinates stay camera-relative. Snap the light's XY origin to whole depth texels.
    const double texel=2*range/ShadowMap::resolution;
    Vec3 snap{std::remainder(dot(cam.position,x),texel)/range,
              std::remainder(dot(cam.position,y),texel)/range,0};
    auto projection=[&](ShaderProgram &p) {
        p.uniform("lightX",x*(1/range));
        p.uniform("lightY",y*(1/range));
        p.uniform("lightZ",sun*(-.5/range));
        p.uniform("snap",snap);
    };
    std::erase_if(assets, [](const auto &entry) { return entry.first.use_count() == 1; });
    bool shadows=lighting.shadows && lighting.sunIntensity>0;
    glEnable(GL_DEPTH_TEST);
    if(shadows) {
        if(stats)stats->begin(GpuPass::Shadow);
        GLint target;
        glGetIntegerv(0x8CA6,&target); // GL_DRAW_FRAMEBUFFER_BINDING
        shadowMap.begin();
        depthOnly.use();
        depthOnly.integer("depthPass",1);
        projection(depthOnly);
        drawGeometry(depthOnly,cam,bodies,entities,true);
        gl.BindFramebuffer(0x8CA9,target);
    }
    if(stats)stats->begin(GpuPass::Scene);
    glViewport(0,0,GLsizei(viewport.x),GLsizei(viewport.y));
    glClear(GL_DEPTH_BUFFER_BIT);
    glDisable(GL_DEPTH_TEST);
    auto view=[&](ShaderProgram &p) {
        p.use();
        p.uniform("forward",cam.forward());
        p.uniform("right",cam.right());
        p.uniform("aspect",float(aspect));
        p.uniform("focal",float(lens.focal));
        p.uniform("depthScale",lens.depthScale);
        p.uniform("depthBias",lens.depthBias);
        p.uniform("sunDirection",sun);
        p.uniform("sunlight",sunlight);
    };
    // Sun elevation and strength drive daylight; keep a small twilight floor.
    double daylight=.025+.975*smooth(-.10,.25,sun.y)*std::clamp(lighting.sunIntensity/.83f,0.f,1.f);
    view(sky);
    sky.uniform("horizonColor",lighting.horizonColor*daylight);
    sky.uniform("zenithColor",lighting.zenithColor*daylight);
    skyTriangle.draw();
    glEnable(GL_DEPTH_TEST);
    view(scene);
    projection(scene);
    scene.integer("depthPass",0);
    scene.integer("shadowEnabled",shadows);
    scene.integer("sunDepth",0);
    scene.uniform("ambient",lighting.ambient*daylight);
    scene.uniform("groundFill",lighting.groundFill*daylight);
    scene.uniform("fogColor",lighting.horizonColor*daylight);
    scene.uniform("horizon",float(radius*Side)*std::max(.01f,lighting.fogDistanceScale));
    shadowMap.sample();
    // Bounded insertion keeps the eight closest enabled lights, stable for ties.
    std::array<const Entity*,8> lights{};
    std::array<double,8> distances{};
    size_t count=0;
    if(entities)for(auto &e:entities->entities()) {
        if(!e->active() || !e->pointLight || e->pointLight->range<=0 || e->pointLight->intensity<=0)continue;
        auto delta=e->transform.position-cam.position;
        double distance=dot(delta,delta);
        auto pos=std::upper_bound(distances.begin(),distances.begin()+count,distance)-distances.begin();
        if(size_t(pos)==lights.size())continue;
        count=std::min(count+1,lights.size());
        for(size_t k=count-1;k>size_t(pos);--k) {
            lights[k]=lights[k-1];distances[k]=distances[k-1];
        }
        lights[pos]=e.get();distances[pos]=distance;
    }
    for(size_t i=0;i<count;++i) {
        auto suffix="["+std::to_string(i)+"]";
        auto &lamp=*lights[i]->pointLight;
        scene.uniform(("lampPosition"+suffix).c_str(),lights[i]->transform.position-cam.position);
        scene.uniform(("lampColor"+suffix).c_str(),lamp.color*lamp.intensity);
        scene.uniform(("lampRange"+suffix).c_str(),lamp.range);
    }
    scene.integer("lightCount",GLint(count));
    if(wire)glPolygonMode(GL_FRONT_AND_BACK,GL_LINE);
    drawGeometry(scene,cam,bodies,entities,false);
    if(wire)glPolygonMode(GL_FRONT_AND_BACK,GL_FILL);
    glBindTexture(GL_TEXTURE_2D,0);
    if(stats)stats->end();
}
void Renderer::drawGeometry(ShaderProgram &pass,const Camera &cam,std::span<const RigidBody> bodies,
                            const Scene *entities,bool depthPass) {
    pass.uniform("axisX", {1, 0, 0});
    pass.uniform("axisY", {0, 1, 0});
    pass.uniform("axisZ", {0, 0, 1});
    pass.uniform("tint", {1, 1, 1});
    pass.uniform("emission", 0.f);
    pass.uniform("scale", Vec3{1, 1, 1});
    for (auto &[coord, mesh] : tiles) {
        // Subtract in double before uploading floats, preserving nearby geometry far from spawn.
        pass.uniform("offset", origin(coord) - cam.position);
        draw(mesh);
    }
    for (size_t i = 1; i < bodies.size(); ++i) {
        auto &b = bodies[i];
        pass.uniform("offset", b.position - cam.position);
        pass.uniform("scale", b.extent());
        draw(b.shape == Shape::Box ? box : sphere);
    }
    if (entities) {
        for (auto &e : entities->entities()) {
            if (!e->active() || !e->mesh || !e->mesh->visible || !e->mesh->asset ||
                (depthPass && !e->mesh->castsShadow))
                continue;
            const auto &m = *e->mesh;
            const auto &tr = e->transform;
            auto [it, fresh] = assets.try_emplace(m.asset, gl);
            if (fresh)
                it->second.upload(*m.asset);
            auto r = tr.right(), f = tr.forward();
            pass.uniform("axisX", r);
            pass.uniform("axisY", cross(r, f));
            pass.uniform("axisZ", f * (-1));
            pass.uniform("offset", tr.position - cam.position);
            pass.uniform("scale", tr.scale);
            pass.uniform("tint", m.tint);
            pass.uniform("emission", m.emission);
            draw(it->second);
        }
    }
}
} // namespace starta
