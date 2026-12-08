#include "render/HudOverlay.hpp"
#include <iomanip>
#include <sstream>
#include <string_view>
namespace starta {
namespace {
constexpr auto vs = R"(#version 330 core
layout(location=0) in vec3 position;layout(location=2) in vec3 color;
uniform vec3 viewport;out vec3 tint;
void main(){tint=color;gl_Position=vec4(position.x/viewport.x*2.-1.,1.-position.y/viewport.y*2.,0.,1.);})";
constexpr auto fs = R"(#version 330 core
in vec3 tint;out vec4 pixel;void main(){pixel=vec4(tint,1.);})";
// Five columns, seven bits per column. Text is drawn in screen space.
constexpr unsigned char font[][5] = {{0x7e, 0x11, 0x11, 0x11, 0x7e},
                                     {0x7f, 0x49, 0x49, 0x49, 0x36},
                                     {0x3e, 0x41, 0x41, 0x41, 0x22},
                                     {0x7f, 0x41, 0x41, 0x22, 0x1c},
                                     {0x7f, 0x49, 0x49, 0x49, 0x41},
                                     {0x7f, 9, 9, 9, 1},
                                     {0x3e, 0x41, 0x49, 0x49, 0x7a},
                                     {0x7f, 8, 8, 8, 0x7f},
                                     {0, 0x41, 0x7f, 0x41, 0},
                                     {0x20, 0x40, 0x41, 0x3f, 1},
                                     {0x7f, 8, 0x14, 0x22, 0x41},
                                     {0x7f, 0x40, 0x40, 0x40, 0x40},
                                     {0x7f, 2, 0xc, 2, 0x7f},
                                     {0x7f, 4, 8, 0x10, 0x7f},
                                     {0x3e, 0x41, 0x41, 0x41, 0x3e},
                                     {0x7f, 9, 9, 9, 6},
                                     {0x3e, 0x41, 0x51, 0x21, 0x5e},
                                     {0x7f, 9, 0x19, 0x29, 0x46},
                                     {0x46, 0x49, 0x49, 0x49, 0x31},
                                     {1, 1, 0x7f, 1, 1},
                                     {0x3f, 0x40, 0x40, 0x40, 0x3f},
                                     {0x1f, 0x20, 0x40, 0x20, 0x1f},
                                     {0x7f, 0x20, 0x18, 0x20, 0x7f},
                                     {0x63, 0x14, 8, 0x14, 0x63},
                                     {7, 8, 0x70, 8, 7},
                                     {0x61, 0x51, 0x49, 0x45, 0x43},
                                     {0x3e, 0x51, 0x49, 0x45, 0x3e},
                                     {0, 0x42, 0x7f, 0x40, 0},
                                     {0x42, 0x61, 0x51, 0x49, 0x46},
                                     {0x21, 0x41, 0x45, 0x4b, 0x31},
                                     {0x18, 0x14, 0x12, 0x7f, 0x10},
                                     {0x27, 0x45, 0x45, 0x45, 0x39},
                                     {0x3c, 0x4a, 0x49, 0x49, 0x30},
                                     {1, 0x71, 9, 5, 3},
                                     {0x36, 0x49, 0x49, 0x49, 0x36},
                                     {6, 0x49, 0x49, 0x29, 0x1e},
                                     {8, 8, 8, 8, 8},
                                     {0, 0x60, 0x60, 0, 0},
                                     {0, 0x36, 0x36, 0, 0},
                                     {0x23, 0x13, 8, 0x64, 0x62},
                                     {0x40, 0x30, 8, 6, 1}};
int glyph(char ch) {
    constexpr std::string_view extra = "-.:%/";
    if (ch >= 'A' && ch <= 'Z')
        return ch - 'A';
    if (ch >= '0' && ch <= '9')
        return 26 + ch - '0';
    auto k = extra.find(ch);
    return k == extra.npos ? -1 : int(36 + k);
}
} // namespace
HudOverlay::HudOverlay(GlFunctions &gl) : program(gl, vs, fs), gpu(gl) {}
void HudOverlay::rect(float x, float y, float w, float h, Vec3 c) {
    auto vertex = [&](float a, float b) {
        vertices.push_back({a, b, 0, 0, 0, 1, float(c.x), float(c.y), float(c.z)});
    };
    vertex(x, y);
    vertex(x + w, y);
    vertex(x + w, y + h);
    vertex(x, y);
    vertex(x + w, y + h);
    vertex(x, y + h);
}
void HudOverlay::text(float x, float y, const std::string &s, float scale, Vec3 color) {
    for (char ch : s) {
        int index = glyph(ch);
        if (index >= 0) {
            for (int col = 0; col < 5; ++col) {
                for (int row = 0; row < 7; ++row) {
                    if (font[index][col] & (1 << row)) {
                        rect(x + col * scale, y + row * scale, scale, scale, color);
                    }
                }
            }
        }
        x += 6 * scale;
    }
}
void HudOverlay::draw(const HudCanvas &canvas, unsigned w, unsigned h) {
    draw(canvas, FrameSize::make({w, h}, {w, h}, 1));
}
void HudOverlay::draw(const HudCanvas &canvas, const FrameSize &frame) {
    vertices.clear();
    for (const auto &item : canvas.items) {
        if (item.scale > 0)
            text(item.x, item.y, item.label, item.scale, item.color);
        else
            rect(item.x, item.y, item.w, item.h, item.color);
    }
    flush(frame);
}
void HudOverlay::flush(const FrameSize &frame) {
    // Layout is in window units; the viewport covers every drawable pixel, so text is
    // rasterized at native resolution regardless of the scene's render scale.
    glViewport(0, 0, GLsizei(frame.drawable.x), GLsizei(frame.drawable.y));
    glDisable(GL_DEPTH_TEST);
    program.use();
    program.uniform("viewport", {double(frame.window.x), double(frame.window.y), 1});
    gpu.upload(vertices, DynamicDraw);
    gpu.draw();
}
void HudOverlay::observe(WorldState &world, TemporalEngine &time) {
    seeds = world.router.seeds();
    chunks = int(world.residents().size());
    epoch = time.epoch();
    connections.push_back(world.loaded.observe([this](const OnChunkLoaded &e) {
        if (e.inserted) {
            ++chunks;
        }
    }));
    connections.push_back(world.unloaded.observe([this](const OnChunkUnloaded &) { --chunks; }));
    connections.push_back(
        world.regenerated.observe([this](const OnSeedsRegenerated &e) { seeds = e.seeds; }));
    connections.push_back(
        time.changed.observe([this](const OnEpochChanged &e) { epoch = e.epoch; }));
}
void HudOverlay::draw(unsigned w, unsigned h, const Camera &camera, int fps, bool captured,
                      bool flying, const char *biome, const SeedEditor &editor) {
    vertices.clear();
    Vec3 ink{.94, .94, .88}, muted{.68, .73, .66}, amber{.95, .68, .36}, panel{.095, .12, .105};
    rect(16, 16, 306, 98, panel);
    rect(16, 16, 3, 98, amber);
    text(30, 27, "STARTA", 3, ink);
    text(154, 33, "WORLD ENGINE", 1.5, amber);
    text(30, 60,
         std::string(biome) + "   T" + std::to_string(epoch) + "   " +
             (flying ? "FREE FLY" : "FIRST PERSON"),
         1.35, ink);
    auto c = locate(camera.position.x, camera.position.z);
    text(30, 79,
         "CHUNK " + std::to_string(c.x) + " " + std::to_string(c.z) + "    " +
             std::to_string(chunks) + " LOADED",
         1.25, muted);
    std::ostringstream seed;
    seed << "SEED " << std::hex << std::uppercase << seeds.world;
    text(30, 96, seed.str() + "   " + std::to_string(fps) + " FPS", 1, muted);
    std::string hint = captured ? "WASD MOVE   SHIFT SPRINT   SPACE JUMP   F FLY   T EPOCH   B "
                                  "BODY   R RESEED   ESC RELEASE"
                                : "CLICK TO LOOK AROUND   TAB SEEDS";
    float scale = w < 700 ? 1 : 1.35f;
    rect(16, float(h) - 40, float(hint.size()) * 6 * scale + 22, 25, panel);
    text(27, float(h) - 32, hint, scale, ink);
    if (captured) {
        rect(w * .5f - 6, h * .5f - 1, 12, 2, ink);
        rect(w * .5f - 1, h * .5f - 6, 2, 12, ink);
    }
    if (editor.open()) {
        constexpr std::array names{"WORLD", "BIOME", "TERRAIN", "CAVES", "STRUCTURES", "FLORA"};
        float x = std::max(16.f, float(w) - 322);
        rect(x, 16, 306, 214, panel);
        text(x + 14, 29, "SEED INSPECTOR", 2, ink);
        for (unsigned i = 0; i < names.size(); ++i) {
            float y = 62 + i * 20;
            bool active = i == editor.row();
            if (active) {
                rect(x + 7, y - 4, 292, 17, {.21, .24, .2});
            }
            std::ostringstream hex;
            hex << std::hex << std::uppercase << (i ? seeds.algorithm[i - 1] : seeds.world);
            text(x + 14, y, names[i], 1.25, active ? amber : muted);
            text(x + 117, y, active && !editor.input().empty() ? editor.input() : hex.str(), 1.5,
                 ink);
        }
        text(x + 14, 193, "UP DOWN SELECT   TYPE HEX", 1.25, muted);
        text(x + 14, 211, "ENTER APPLY   TAB CLOSE", 1.25, muted);
    }
    flush(FrameSize::make({w, h}, {w, h}, 1));
}
} // namespace starta
