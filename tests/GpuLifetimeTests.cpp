#include "game/GameHost.hpp"
#include "render/FrameStats.hpp"
#include "render/HudOverlay.hpp"
#include "render/RenderTarget.hpp"
#include "render/Renderer.hpp"
#include "mesh/PrimitiveFactory.hpp"
#include "scene/SceneManager.hpp"
#include <SFML/Window/Window.hpp>
#include <cmath>
#include <iostream>
#include <set>

using namespace starta;
namespace {
/// Record the actual driver names allocated by the engine while forwarding every call.
GlFunctions *driver;
std::set<GLuint> vaos, buffers, shaders, programs;
void APIENTRY arrays(GLsizei n, GLuint *ids) {
    driver->GenVertexArrays(n, ids);
    vaos.insert(ids, ids + n);
}
void APIENTRY storage(GLsizei n, GLuint *ids) {
    driver->GenBuffers(n, ids);
    buffers.insert(ids, ids + n);
}
GLuint APIENTRY shader(GLenum type) {
    auto id = driver->CreateShader(type);
    shaders.insert(id);
    return id;
}
GLuint APIENTRY program() {
    auto id = driver->CreateProgram();
    programs.insert(id);
    return id;
}
std::set<GLuint> framebuffers, textures, renderbuffers, queries;
void APIENTRY framebufferNames(GLsizei n,GLuint *ids) {
    driver->GenFramebuffers(n,ids);
    framebuffers.insert(ids,ids+n);
}
void APIENTRY renderbufferNames(GLsizei n, GLuint *ids) {
    driver->GenRenderbuffers(n, ids);
    renderbuffers.insert(ids, ids + n);
}
void APIENTRY queryNames(GLsizei n, GLuint *ids) {
    driver->GenQueries(n, ids);
    queries.insert(ids, ids + n);
}
void APIENTRY attachment(GLenum target,GLenum point,GLenum kind,GLuint id,GLint level) {
    driver->FramebufferTexture2D(target,point,kind,id,level);
    textures.insert(id);
}
void presentationChecks(GlFunctions &gl) {
    struct Stage : Scene {
        void build() override {}
    } stage;
    Renderer renderer(gl);
    HudOverlay hud(gl);
    RenderTarget target(gl);
    FrameStats stats(gl);
    renderer.stats = &stats;

    // 1. Picking accuracy across 100/85/75/50% scales and simulated 2x content scale.
    stage.rig.camera.position = {0, 0, 0};
    stage.rig.camera.yaw = 0;
    stage.rig.camera.pitch = 0;
    stage.lighting.sunIntensity = 0;
    stage.lighting.ambient = {0, 0, 0};
    stage.lighting.groundFill = {0, 0, 0};
    stage.lighting.horizonColor = {0, 0, 0};
    stage.lighting.zenithColor = {0, 0, 0};
    auto &box = stage.spawn("Target", {-1.4, .65, -5.5});
    box.transform.scale = {.35, .35, .02};
    box.mesh = MeshComponent{PrimitiveFactory::createCube(), {1, 0, 1}, 4.f, true, false};
    box.collider = ColliderComponent{Shape::Box, {.35, .35, .05}, 1, 1};

    struct Case {
        PixelSize window, drawable;
        float scale;
    };
    const std::array<Case, 5> cases{{
        {{320, 240}, {320, 240}, 1.f},
        {{320, 240}, {320, 240}, .85f},
        {{320, 240}, {320, 240}, .75f},
        {{320, 240}, {320, 240}, .5f},
        {{160, 120}, {320, 240}, .75f}, // Simulated 2x Retina drawable
    }};
    std::vector<GLubyte> pixels(320 * 240 * 4);
    for (const auto &c : cases) {
        stats.beginFrame();
        auto frame = FrameSize::make(c.window, c.drawable, c.scale);
        bool offscreen = frame.scene != frame.drawable;
        target.resize(offscreen ? frame.scene : PixelSize{});
        if (offscreen)
            target.bind();
        else
            gl.BindFramebuffer(DrawFramebuffer, 0);
        renderer.render(stage.rig.camera, {}, frame, 3, false, &stage);
        if (offscreen) {
            stats.begin(GpuPass::Present);
            target.present(0, frame.drawable);
        }
        stats.end();
        gl.BindFramebuffer(ReadFramebuffer, 0);
        glReadPixels(0, 0, 320, 240, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
        double sumX = 0, sumY = 0;
        int hits = 0;
        for (int y = 0; y < 240; ++y) {
            for (int x = 0; x < 320; ++x) {
                auto *p = &pixels[(size_t(y) * 320 + size_t(x)) * 4];
                if (p[0] > 180 && p[2] > 180 && p[1] < 60) {
                    sumX += x + .5;
                    sumY += (240 - 1 - y) + .5; // top-left drawable pixels
                    ++hits;
                }
            }
        }
        if (hits < 20)
            throw std::runtime_error("Target cube not visible in picking test");
        double cx = sumX / hits, cy = sumY / hits;
        auto projected =
            stage.rig.projection.project(stage.rig.camera, box.transform.position, frame.aspect);
        if (!projected)
            throw std::runtime_error("Target failed to project");
        double px = (projected->x * .5 + .5) * frame.drawable.x;
        double py = (.5 - projected->y * .5) * frame.drawable.y;
        if (std::abs(cx - px) > 1.0 || std::abs(cy - py) > 1.0)
            throw std::runtime_error("Projected center disagrees with rendered centroid");
        double wx = cx / frame.contentScale, wy = cy / frame.contentScale;
        auto ray = stage.rig.screenToWorldRay(wx, wy, frame);
        auto hit = stage.physics.raycast(stage, ray, 20);
        if (!hit || hit->entity != &box)
            throw std::runtime_error("screenToWorldRay missed rendered target");
        stats.endFrame(16.0);
    }

    // 2. HUD sharpness at 75% scene render scale.
    auto frame75 = FrameSize::make({320, 240}, {320, 240}, .75f);
    target.resize(frame75.scene);
    target.bind();
    renderer.render(stage.rig.camera, {}, frame75, 3, false, &stage);
    target.present(0, frame75.drawable);
    gl.BindFramebuffer(DrawFramebuffer, 0);
    HudCanvas canvas;
    canvas.rect(20, 20, 40, 30, {0, 0, 0});
    canvas.text(28, 28, "H", 2, {1, 1, 1});
    hud.draw(canvas, frame75);
    gl.BindFramebuffer(ReadFramebuffer, 0);
    std::array<GLubyte, 40 * 30 * 4> patch{};
    glReadPixels(20, 240 - 20 - 30, 40, 30, GL_RGBA, GL_UNSIGNED_BYTE, patch.data());
    int blacks = 0, whites = 0;
    for (size_t i = 0; i < patch.size(); i += 4) {
        GLubyte r = patch[i], g = patch[i + 1], b = patch[i + 2];
        if (r == 0 && g == 0 && b == 0)
            ++blacks;
        else if (r == 255 && g == 255 && b == 255)
            ++whites;
        else
            throw std::runtime_error("HUD glyph blurred or blended at 75% scene scale");
    }
    if (!blacks || !whites)
        throw std::runtime_error("HUD glyph missing in sharpness test");

    // 3. Resize churn: 200 sizes including 1x1, 0x0 and repeated identical sizes.
    unsigned state = 0x12345678u;
    auto next = [&] {
        state = state * 1664525u + 1013904223u;
        return state;
    };
    unsigned gen = target.generation();
    PixelSize prev = target.size();
    for (int i = 0; i < 200; ++i) {
        PixelSize s = i == 0    ? PixelSize{1, 1}
                      : i == 1  ? PixelSize{0, 0}
                      : i == 2  ? PixelSize{1, 1}
                      : i % 7 == 0 ? prev
                                : PixelSize{1 + (next() % 512), 1 + (next() % 384)};
        bool changed = target.resize(s);
        if (s == prev && changed)
            throw std::runtime_error("RenderTarget reallocated for identical size");
        if (!s.empty() && s != prev) {
            if (!changed || target.generation() != gen + 1)
                throw std::runtime_error("RenderTarget generation mismatch");
            ++gen;
        }
        prev = s;
    }
    if (glGetError() != GL_NO_ERROR)
        throw std::runtime_error("OpenGL error during presentation checks");
    std::cout << "PASS presentation checks: picking within 1px at 100/85/75/50% & 2x DPI, "
                 "sharp native HUD at 75%, 200-resize churn\n";
}
void lightingChecks(GlFunctions &gl) {
    struct Stage : Scene {void build() override {}} stage;
    Renderer renderer(gl);
    Camera camera;
    camera.yaw=0;
    camera.pitch=-pi/2;
    // Large coordinates exercise double-precision positioning in both passes.
    Vec3 origin{1.e8,0,-1.e8};
    camera.position=origin+Vec3{0,10,0};
    auto &floor=stage.spawn("Ground",origin);
    floor.mesh=MeshComponent{PrimitiveFactory::createPlane()};
    floor.transform.scale={8,1,8};
    auto &cube=stage.spawn("Caster",origin+Vec3{0,2,0});
    cube.mesh=MeshComponent{PrimitiveFactory::createCube()};
    cube.transform.scale={.65,.65,.65};
    stage.lighting.ambient={.1,.1,.1};
    stage.lighting.shadowRange=16;
    auto render=[&]{renderer.render(camera,{},320,240,3,false,&stage);};
    auto pixel=[](int x) {
        std::array<GLubyte,4> rgba{};
        glReadPixels(x,120,1,1,GL_RGBA,GL_UNSIGNED_BYTE,rgba.data());
        return rgba;
    };
    // A lone planar receiver must agree with the unshadowed reference across the full PCF footprint.
    cube.mesh->visible=false;
    stage.lighting.shadowRange=48;
    for(Vec3 sun:{stage.lighting.sunDirection,Vec3{1,.35,.2},Vec3{1,.15,.2}}) {
        stage.lighting.sunDirection=sun;
        std::array<GLubyte,120*80*4> reference{}, actual{};
        stage.lighting.shadows=false;
        render();
        glReadPixels(100,80,120,80,GL_RGBA,GL_UNSIGNED_BYTE,reference.data());
        stage.lighting.shadows=true;
        render();
        glReadPixels(100,80,120,80,GL_RGBA,GL_UNSIGNED_BYTE,actual.data());
        for(size_t i=0;i<actual.size();++i)
            if(std::abs(int(reference[i])-int(actual[i]))>2)
                throw std::runtime_error("Unobstructed plane shadowed itself");
    }
    cube.mesh->visible=true;
    stage.lighting.shadowRange=16;
    stage.lighting.sunDirection={1,1,0};
    render();
    if(pixel(122)[0]+50>=pixel(198)[0]) throw std::runtime_error("Missing west shadow");
    stage.lighting.sunDirection={-1,1,0};
    render();
    if(pixel(198)[0]+50>=pixel(122)[0]) throw std::runtime_error("Shadow failed to rotate");
    auto dark=pixel(198);
    cube.mesh->castsShadow=false;
    render();
    if(pixel(198)[0]<dark[0]+50)throw std::runtime_error("Disabled caster still occludes ground");
    stage.lighting.sunIntensity=0;
    auto &lamp=stage.spawn("Lamp",origin+Vec3{2,2,0});
    lamp.pointLight=PointLightComponent{{1,0,0},1,5};
    render();
    auto red=pixel(198);
    if(red[0]<red[1]+50)throw std::runtime_error("Missing red point light");
    lamp.transform.position.x-=4;
    render();
    if(pixel(122)[0]<pixel(198)[0]+50)throw std::runtime_error("Light did not follow entity");
    camera.pitch=0;
    stage.lighting.sunDirection=camera.forward();
    stage.lighting.sunIntensity=1;
    render();
    if(pixel(160)[0]<pixel(185)[0]+15)throw std::runtime_error("Missing sky sun disc");
    std::cout<<"PASS lighting readback: rotating sun, cast shadows, caster opt-out, moving lamp and sun disc\n";
}
void verifyDeleted(const char *query, const std::set<GLuint> &ids) {
    auto exists = reinterpret_cast<GLboolean(APIENTRY *)(GLuint)>(sf::Context::getFunction(query));
    if (!exists || ids.empty() || ids.contains(0))
        throw std::runtime_error(query);
    for (auto id : ids)
        if (exists(id))
            throw std::runtime_error(std::string("Live name: ") + query);
}
} // namespace
int main() {
    try {
        sf::Window window(sf::VideoMode(320, 240), "Starta GPU lifetime check", sf::Style::Default,
                          sf::ContextSettings(24, 0, 0, 3, 3, sf::ContextSettings::Core));
        GlFunctions original;
        driver = &original;
        auto gl = original;
        gl.GenVertexArrays = arrays;
        gl.GenBuffers = storage;
        gl.CreateProgram = program;
        gl.CreateShader = shader;
        gl.GenFramebuffers=framebufferNames;
        gl.GenRenderbuffers = renderbufferNames;
        gl.GenQueries = queryNames;
        gl.FramebufferTexture2D=attachment;
        lightingChecks(gl);
        presentationChecks(gl);
        WorldState world;
        TemporalEngine time;
        {
            Renderer renderer(gl);
            HudOverlay hud(gl);
            renderer.observe(world);
            hud.observe(world, time);
            auto mesh = ChunkMesher::sphere();
            ChunkData tile;
            for (int cycle = 0; cycle < 6; ++cycle) {
                for (int x = -4; x <= 4; ++x) {
                    tile.coord = {x, cycle};
                    world.publish(tile, &mesh);
                }
                renderer.render(Camera{}, {}, 320, 240, 2, false);
                hud.draw(320, 240, Camera{}, 60, false, false, "Grassland", SeedEditor{});
                world.regenerate({});
                renderer.cleanup(2); // Leave pending releases for the destructor.
            }
            bool rejected = false;
            try {
                ShaderProgram bad(gl, "invalid shader", "invalid shader");
            } catch (const std::runtime_error &) {
                rejected = true;
            }
            if (!rejected)
                throw std::runtime_error("Invalid shader compiled");
        }
        SceneManager scenes;
        struct MeshScene final : Scene {
            void build() override {
                spawn("Test cube", {0, 0, -4}).mesh = MeshComponent{PrimitiveFactory::createCube()};
                rig.camera.yaw = rig.camera.pitch = 0;
            }
        };
        struct TerrainScene final : Scene {
            void build() override {
                enableWorld({}, 1, 1);
                rig.camera.position = {0, 20, 0};
                rig.camera.pitch = -pi / 2;
            }
        };
        scenes.add("TERRAIN", [] { return std::make_unique<TerrainScene>(); });
        scenes.add("MESH", [] { return std::make_unique<MeshScene>(); });
        for (int i = 0; i < 4; ++i) {
            scenes.load(i % 2);
            Renderer renderer(gl);
            auto &scene = scenes.scene();
            renderer.observe(scene.terrain);
            for (auto &c : scene.terrain.residents())
                renderer.upload(c.coord, scene.procedural->mesh(c));
            scene.tick(1. / 60, {});
            renderer.render(scene.rig.camera, {}, 320, 240, 3, false, &scene);
            std::array<float, 320> depth{};
            glReadPixels(0, 80, 320, 1, GL_DEPTH_COMPONENT, GL_FLOAT, depth.data());
            if (std::none_of(depth.begin(), depth.end(), [](float d) { return d < 1.f; }))
                throw std::runtime_error("No visible scene geometry");
        }
        gl.UseProgram(0);
        gl.BindVertexArray(0);
        gl.BindBuffer(ArrayBuffer, 0);
        glFinish();
        verifyDeleted("glIsVertexArray", vaos);
        verifyDeleted("glIsBuffer", buffers);
        verifyDeleted("glIsFramebuffer",framebuffers);
        verifyDeleted("glIsRenderbuffer", renderbuffers);
        verifyDeleted("glIsQuery", queries);
        verifyDeleted("glIsTexture",textures);
        verifyDeleted("glIsShader", shaders);
        verifyDeleted("glIsProgram", programs);
        if (glGetError() != GL_NO_ERROR)
            throw std::runtime_error("OpenGL error");
        std::cout << "PASS driver queries: 0 live engine VAOs, VBOs, FBOs, RBOs, queries, "
                     "textures, shaders or programs after shutdown\n";
        window.close();
        // 4. GameHost smoke test exercising 100/85/75/50% scales and scene transitions.
        GraphicsSettings gs;
        gs.width = 320;
        gs.height = 240;
        gs.renderScale = .75f;
        GameHost host(gs);
        if (host.run(scenes, true) != 0)
            throw std::runtime_error("GameHost smoke test failed");
    } catch (const std::exception &e) {
        std::cerr << "FAIL " << e.what() << '\n';
        return 1;
    }
}
