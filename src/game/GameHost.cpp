#include "audio/AudioDevice.hpp"
#include "game/GameHost.hpp"
#include "game/WindowSurface.hpp"
#include "input/GameWindowInput.hpp"
#include "render/DynamicScaler.hpp"
#include "render/FrameStats.hpp"
#include "render/HudOverlay.hpp"
#include "render/PresentPass.hpp"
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
Antialiasing effectiveAa(Antialiasing requested, int maxSamples) {
    if (requested == Antialiasing::Msaa4)
        return maxSamples >= 4 ? Antialiasing::Msaa4
                               : (maxSamples >= 2 ? Antialiasing::Msaa2 : Antialiasing::Off);
    if (requested == Antialiasing::Msaa2)
        return maxSamples >= 2 ? Antialiasing::Msaa2 : Antialiasing::Off;
    return requested;
}
void drawStats(HudCanvas &canvas, const FrameSize &f, const FrameStats &stats, Antialiasing activeAa,
               bool vsync, bool dynRes, const AudioTelemetry &audioStats, bool audioOpen) {
    auto ms = [&](GpuPass p) { return fixed(stats.gpuMs(p), 2); };
    float peakDb = audioStats.peakLinear > 1e-4f
                       ? 20.f * std::log10(audioStats.peakLinear)
                       : -80.f;
    std::string lines[] = {
        "SCENE " + std::to_string(int(std::lround(f.renderScale * 100))) + "%" +
            (dynRes ? " DYN" : "") + "  " + pixels(f.scene) + "   DRAWABLE " + pixels(f.drawable) +
            "   WINDOW " + pixels(f.window) + "  X" + fixed(f.contentScale, 1),
        "FRAME " + fixed(stats.medianMs(), 1) + " MS   P95 " + fixed(stats.p95Ms(), 1) +
            "   GPU SHADOW " + ms(GpuPass::Shadow) + "  SCENE " + ms(GpuPass::Scene) +
            "  POST " + ms(GpuPass::Present) + "  HUD " + ms(GpuPass::Hud),
        "DRAWS " + std::to_string(stats.lastDrawCalls) + " (SHAD " +
            std::to_string(stats.lastShadowDrawCalls) + " BATCH " +
            std::to_string(stats.lastInstancedBatches) + ")  INST " +
            std::to_string(stats.lastRenderedInstances) + "  TRIS " +
            std::to_string(stats.lastRenderedTriangles / 1000) + "K  CULL " +
            std::to_string(stats.lastCulledEntities) + "/" +
            std::to_string(stats.lastCulledChunks) + "  AA " + name(activeAa),
        "AUDIO " + std::string(audioOpen ? "48KHZ" : "OFF") + "  VOICES " +
            std::to_string(audioStats.activeVoices) + "/" + std::to_string(AudioMixer::maxVoices) +
            "  PEAK " + fixed(peakDb, 1) + " DB  DSP " + fixed(audioStats.dspMicros / 1000.0, 2) +
            " MS   SHIFT-F3 SCALE  F4 AA",
    };
    float y = float(f.window.y) - 102;
    canvas.rect(16, y - 8, 720, 76, {.06, .07, .065});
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
    PresentPass present(gl);
    FrameStats stats(gl);
    DynamicScaler scaler;
    const int maxSamples = RenderTarget::maxSupportedSamples();
    GameWindowInput input(window);
    AudioDevice audioDevice(!smoke);
    std::unique_ptr<Renderer> renderer;

    auto load = [&](size_t index) {
        input.release();
        audioDevice.mixer().stopAll(0.015f, true);
        games.load(index);
        renderer = std::make_unique<Renderer>(gl);
        renderer->stats = &stats;
        renderer->linearOutput = true; // Render linear HDR for PresentPass.
        renderer->depthPrePass = settings.depthPrePass;
        auto &s = games.scene();
        s.audio.attach(&audioDevice.mixer());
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
    scaler.reset(settings.resolvedScale(1));

    sf::Clock clock;
    unsigned frameNumber = 0;
    bool overlay = false;
    std::optional<float> chosenScale;
    Antialiasing chosenAa = settings.antialiasing;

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
            if (frame.cycleAa) {
                chosenAa = Antialiasing((int(chosenAa) + 1) % 4);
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
        double stepDt = smoke ? 1. / 60 : dt;
        s.tick(stepDt, frame.game);
        s.audio.sync(s, stepDt);
        renderer->advanceTime(stepDt);

        auto size = window.getSize();
        if (!size.x || !size.y) {
            sf::sleep(sf::milliseconds(16));
            continue;
        }
        stats.beginFrame();
        auto drawable = drawablePixels(window);
        PixelSize windowSize{size.x, size.y};
        float scale = settings.resolvedScale(double(drawable.x) / size.x);
        if (settings.dynamicResolution && !chosenScale && !smoke) {
            double gpuSceneMs = stats.gpuMs(GpuPass::Shadow) + stats.gpuMs(GpuPass::Scene) +
                                stats.gpuMs(GpuPass::Present);
            scale = scaler.update(gpuSceneMs, settings.targetGpuMs);
        }
        if (chosenScale)
            scale = *chosenScale;

        Antialiasing activeAa = effectiveAa(chosenAa, maxSamples);
        if (smoke) {
            scale = GraphicsSettings::scales[(frameNumber / 10) % GraphicsSettings::scales.size()];
            activeAa = effectiveAa(Antialiasing((frameNumber / 20) % 4), maxSamples);
        }
        auto frameSize = FrameSize::make(windowSize, drawable, scale);

        // Render linear HDR world into the (optionally multisampled) scene target.
        target.resize(frameSize.scene, msaaSamples(activeAa), true);
        target.bind();
        renderer->cleanup(8);
        renderer->render(s.rig.camera, {}, frameSize, 3, false, &s);

        stats.begin(GpuPass::Present);
        target.resolve(s.lighting.post.ambientOcclusion);
        present.run(target, 0, frameSize, s.rig.projection, s.lighting.post,
                    activeAa == Antialiasing::Fxaa);

        gl.BindFramebuffer(DrawFramebuffer, 0);
        stats.begin(GpuPass::Hud);
        HudCanvas canvas;
        s.drawHud(canvas);
        canvas.text(24, float(size.y) - 16, selector, 1, {.94, .95, .86});
        stats.targetBytes = target.bytes() + present.bytes() + renderer->auxTargetBytes();
        if (overlay)
            drawStats(canvas, frameSize, stats, activeAa, vsync,
                      settings.dynamicResolution && !chosenScale,
                      audioDevice.mixer().telemetry(), audioDevice.isOutputOpen());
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
        std::cout << "PASS native scene host: 90 HDR frames across 100/85/75/50% scale and "
                     "Off/MSAA2/MSAA4/FXAA, two scene transitions, GL_NO_ERROR\n";
    return 0;
}
} // namespace starta
