#include "render/HudOverlay.hpp"
#include "render/Renderer.hpp"
#include "mesh/PrimitiveFactory.hpp"
#include "scene/SceneManager.hpp"
#include <SFML/Window/Window.hpp>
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
std::set<GLuint> framebuffers, textures;
void APIENTRY framebufferNames(GLsizei n,GLuint *ids) {
    driver->GenFramebuffers(n,ids);
    framebuffers.insert(ids,ids+n);
}
void APIENTRY attachment(GLenum target,GLenum point,GLenum kind,GLuint id,GLint level) {
    driver->FramebufferTexture2D(target,point,kind,id,level);
    textures.insert(id);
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
        gl.FramebufferTexture2D=attachment;
        lightingChecks(gl);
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
        verifyDeleted("glIsTexture",textures);
        verifyDeleted("glIsShader", shaders);
        verifyDeleted("glIsProgram", programs);
        if (glGetError() != GL_NO_ERROR)
            throw std::runtime_error("OpenGL error");
        std::cout << "PASS driver queries: 0 live engine VAOs, VBOs, shaders or programs after 54 "
                     "tile uploads, four fixture scene loads and shutdown\n";
    } catch (const std::exception &e) {
        std::cerr << "FAIL " << e.what() << '\n';
        return 1;
    }
}
