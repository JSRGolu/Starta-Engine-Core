#include "input/GameWindowInput.hpp"
namespace starta {
void GameWindowInput::capture(bool active) {
    if (captured == active)
        return;
    captured = active;
    keys.clear();
    window.setMouseCursorVisible(!active);
    window.setMouseCursorGrabbed(active);
    mouse.capture(active);
}
void GameWindowInput::release() {
    capture(false);
    keys.clear();
}
WindowFrame GameWindowInput::poll(bool fps) {
    if (!fps)
        capture(false);
    WindowFrame frame;
    using K = sf::Keyboard;
    sf::Event event{};
    while (window.pollEvent(event)) {
        if (event.type == sf::Event::Closed)
            frame.close = true;
        if (event.type == sf::Event::LostFocus) {
            release();
            continue;
        }
        if (event.type == sf::Event::MouseButtonPressed &&
            event.mouseButton.button == sf::Mouse::Left) {
            if (fps)
                capture(true);
            else
                frame.game.fire = true;
        }
        if (event.type != sf::Event::KeyPressed && event.type != sf::Event::KeyReleased)
            continue;
        bool down = event.type == sf::Event::KeyPressed;
        if (captured || !fps)
            keys.set(event.key.scancode, down);
        if (!down)
            continue;
        if (event.key.code >= K::Num1 && event.key.code <= K::Num9)
            frame.selection = unsigned(event.key.code - K::Num1);
        switch (event.key.code) {
        case K::Escape:
            release();
            break;
        case K::R:
            frame.restart = true;
            break;
        case K::Space:
            frame.game.jump = captured || !fps;
            break;
        case K::E:
            frame.game.interact = true;
            break;
        case K::T:
            frame.game.epoch = true;
            break;
        case K::V:
            frame.game.cameraToggle = true;
            break;
        case K::F3:
            (event.key.shift ? frame.cycleScale : frame.toggleStats) = true;
            break;
        case K::F4:
            frame.cycleAa = true;
            break;
        default:
            break;
        }
    }
    auto size = window.getSize();
    auto pointer = sf::Mouse::getPosition(window);
    frame.game.width = size.x;
    frame.game.height = size.y;
    frame.game.mouseX = pointer.x;
    frame.game.mouseY = pointer.y;
    frame.game.captured = captured;
    if (window.hasFocus()) {
        frame.game.movement = keys.sample();
        if (captured) {
            auto delta = mouse.consume();
            frame.game.lookX = delta.x;
            frame.game.lookY = delta.y;
        }
    }
    return frame;
}
} // namespace starta
