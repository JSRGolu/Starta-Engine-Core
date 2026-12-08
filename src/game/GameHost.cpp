#include "game/GameHost.hpp"
#include "input/GameWindowInput.hpp"
#include "render/HudOverlay.hpp"
#include "render/Renderer.hpp"
#include <iostream>
namespace starta {
int GameHost::run(SceneManager &games, bool smoke) {
    sf::Window window(sf::VideoMode(1180, 740), "Starta", sf::Style::Default,
                      sf::ContextSettings(24, 0, 0, 3, 3, sf::ContextSettings::Core));
    auto settings = window.getSettings();
    if (!window.isOpen() || !(settings.attributeFlags & sf::ContextSettings::Core) ||
        settings.majorVersion * 10 + settings.minorVersion < 33)
        throw std::runtime_error("OpenGL 3.3 Core required");
    window.setKeyRepeatEnabled(false);
    window.setVerticalSyncEnabled(!smoke);
    GlFunctions gl;
    HudOverlay hud(gl);
    GameWindowInput input(window);
    std::unique_ptr<Renderer> renderer;
    auto load = [&](size_t index) {
        input.release();
        games.load(index);
        renderer = std::make_unique<Renderer>(gl);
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
    for (;;) {
        auto frame = input.poll(games.scene().rig.mode == CameraMode::FirstPerson);
        if (frame.close)
            break;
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
        renderer->cleanup(8);
        renderer->render(s.rig.camera, {}, size.x, size.y, 3, false, &s);
        HudCanvas canvas;
        s.drawHud(canvas);
        canvas.text(24, float(size.y) - 16, selector, 1, {.94, .95, .86});
        hud.draw(canvas, size.x, size.y);
        window.display();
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
        std::cout
            << "PASS native scene host: 90 rendered frames, two scene transitions, GL_NO_ERROR\n";
    return 0;
}
} // namespace starta
