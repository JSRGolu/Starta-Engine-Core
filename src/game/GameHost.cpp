#include "game/GameHost.hpp"
#include "game/WindowSurface.hpp"
#include "input/GameWindowInput.hpp"
#include "render/FrameStats.hpp"
#include "render/HudOverlay.hpp"
#include "render/RenderTarget.hpp"
#include "render/Renderer.hpp"
#include <iomanip>
#include <iostream>
#include <optional>
#include <sstream>
namespace starta {
namespace {
std::string fixed(double value, int digits) {
    std::ostringstream out;
    out << std::fixed << std::setprecision(digits) << value;
    return out.str();
}
std::string pixels(PixelSize s) { return std::to_string(s.x) + "X" + std::to_string(s.y); }
void drawStats(HudCanvas &canvas, const FrameSize &f, const FrameStats &stats,
               const GraphicsSettings &settings, bool vsync) {
    auto ms = [&](GpuPass p) { return fixed(stats.gpuMs(p), 2); };
    std::string lines[] = {
        "SCENE " + std::to_string(int(std::lround(f.renderScale * 100))) + "%  " +
            pixels(f.scene) + "   DRAWABLE " + pixels(f.drawable) + "   WINDOW " +
            pixels(f.window) + "  X" + fixed(f.contentScale, 1),
        "FRAME " + fixed(stats.medianMs(), 1) + " MS   P95 " + fixed(stats.p95Ms(), 1) +
            "   GPU SHADOW " + ms(GpuPass::Shadow) + "  SCENE " + ms(GpuPass::Scene) +
            "  UPSCALE " + ms(GpuPass::Present) + "  HUD " + ms(GpuPass::Hud),
        "DRAWS " + std::to_string(stats.lastDrawCalls) + "   TARGET " +
            fixed(double(stats.targetBytes) / (1 << 20), 1) + " MB   AA " +
            name(Antialiasing::Off) +
            (settings.antialiasing != Antialiasing::Off
                 ? std::string(" (") + name(settings.antialiasing) + " IN MILESTONE B)"
                 : std::string()) +
            "   VSYNC " + (vsync ? "ON" : "OFF") + "   SHIFT F3 SCALE",
    };
    float y = float(f.window.y) - 86;
    canvas.rect(16, y - 8, 610, 60, {.06, .07, .065});
    for (auto &line : lines) {
        canvas.text(24, y, line, 1, {.86, .93, .80});
        y += 16;
    }
}
} // namespace
int GameHost::run(SceneManager &games, bool smoke) {
    const bool fullscreen = settings.mode == WindowMode::Fullscreen;
    sf::Window window(fullscreen ? sf::VideoMode::getDesktopMode()
                                 : sf::VideoMode(settings.width, settings.height),
                      "Starta", fullscreen ? sf::Style::Fullscreen : sf::Style::Default,
                      sf::ContextSettings(24, 0, 0, 3, 3, sf::ContextSettings::Core));
    auto context = window.getSettings();
    if (!window.isOpen() || !(context.attributeFlags & sf::ContextSettings::Core) ||
        context.majorVersion * 10 + context.minorVersion < 33)
        throw std::runtime_error("OpenGL 3.3 Core required");
    window.setKeyRepeatEnabled(false);
    requestHighDpi(window, settings.highDpi);
    // One pacing mechanism at a time: VSync, or else the optional frame cap.
    const bool vsync = !smoke && settings.vsync;
    window.setVerticalSyncEnabled(vsync);
    window.setFramerateLimit(!smoke && !vsync ? settings.frameCap : 0);
    GlFunctions gl;
    HudOverlay hud(gl);
    RenderTarget target(gl); // Owned here so scene switches keep the allocation.
    FrameStats stats(gl);
    GameWindowInput input(window);
    std::unique_ptr<Renderer> renderer;
    auto load = [&](size_t index) {
        input.release();
        games.load(index);
        renderer = std::make_unique<Renderer>(gl);
        renderer->stats = &stats;
        auto &s = games.scene();
        renderer->observe(s.terrain);
        for (auto &c : s.terrain.residents())
            renderer->upload(c.coord, ChunkMesher::build(c, s.terrain.router.seeds()));
        window.setTitle("Starta  /  " + games.title());
    };
    std::string selector;
    for (size_t i = 0; i < std::min<size_t>(9, games.count()); ++i)
        selector += std::to_string(i + 1) + " " + games.title(i) + "    ";
    selector += "R RESTART";
    load(0);
    sf::Clock clock;
    unsigned frameNumber = 0;
    bool overlay = false;
    std::optional<float> chosenScale; // Set by Shift+F3; otherwise follow the settings.
    for (;;) {
        auto frame = input.poll(games.scene().rig.mode == CameraMode::FirstPerson);
        if (frame.close)
            break;
        if (settings.debugOverlay) {
            overlay ^= frame.toggleStats;
            if (frame.cycleScale) {
                float current = chosenScale.value_or(settings.resolvedScale(1));
                size_t k = 0;
                while (k < GraphicsSettings::scales.size() && GraphicsSettings::scales[k] != current)
                    ++k;
                chosenScale = GraphicsSettings::scales[(k + 1) % GraphicsSettings::scales.size()];
                overlay = true;
            }
        }
        if (frame.selection && *frame.selection < games.count()) {
            load(*frame.selection);
            clock.restart();
            continue;
        }
        if (frame.restart) {
            load(games.index());
            clock.restart();
            continue;
        }
        auto &s = games.scene();
        double dt = clock.restart().asSeconds();
        s.tick(smoke ? 1. / 60 : dt, frame.game);
        auto size = window.getSize();
        if (!size.x || !size.y) {
            sf::sleep(sf::milliseconds(16));
            continue;
        }
        stats.beginFrame();
        auto drawable = drawablePixels(window);
        PixelSize windowSize{size.x, size.y};
        float scale = settings.resolvedScale(double(drawable.x) / size.x);
        if (chosenScale)
            scale = *chosenScale;
        if (smoke) // Exercise every scale, including the direct 100% path.
            scale = GraphicsSettings::scales[(frameNumber / 10) % GraphicsSettings::scales.size()];
        auto frameSize = FrameSize::make(windowSize, drawable, scale);
        // At full scale the world is drawn straight into the window, exactly as before.
        bool offscreen = frameSize.scene != frameSize.drawable;
        target.resize(offscreen ? frameSize.scene : PixelSize{});
        if (offscreen)
            target.bind();
        else
            gl.BindFramebuffer(DrawFramebuffer, 0);
        renderer->cleanup(8);
        renderer->render(s.rig.camera, {}, frameSize, 3, false, &s);
        if (offscreen) {
            stats.begin(GpuPass::Present);
            target.present(0, frameSize.drawable);
        }
        gl.BindFramebuffer(DrawFramebuffer, 0);
        stats.begin(GpuPass::Hud);
        HudCanvas canvas;
        s.drawHud(canvas);
        canvas.text(24, float(size.y) - 16, selector, 1, {.94, .95, .86});
        stats.targetBytes = target.bytes();
        if (overlay)
            drawStats(canvas, frameSize, stats, settings, vsync);
        hud.draw(canvas, frameSize);
        stats.end();
        window.display();
        stats.endFrame(dt * 1000);
        if (smoke) {
            if (glGetError() != GL_NO_ERROR)
                throw std::runtime_error("Scene draw failed");
            ++frameNumber;
            if (frameNumber == 90)
                break;
            if (frameNumber % 30 == 0)
                load((games.index() + 1) % games.count());
        }
    }
    if (smoke)
        std::cout << "PASS native scene host: 90 rendered frames at 100/85/75/50% scale, two "
                     "scene transitions, GL_NO_ERROR\n";
    return 0;
}
} // namespace starta
