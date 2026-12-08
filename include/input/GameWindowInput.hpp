#pragma once
#include "game/GameInput.hpp"
#include "input/MovementKeys.hpp"
#include "input/RelativeMouse.hpp"
#include <optional>
namespace starta {
struct WindowFrame {
    GameInput game;
    bool close = false, restart = false;
    bool toggleStats = false, cycleScale = false; // F3 and Shift+F3, handled by the host
    std::optional<unsigned> selection;
};
class GameWindowInput {
    sf::Window &window;
    RelativeMouse mouse;
    MovementKeys keys;
    bool captured = false;
    void capture(bool);

  public:
    explicit GameWindowInput(sf::Window &w) : window(w), mouse(w) {}
    WindowFrame poll(bool firstPerson);
    void release();
};
} // namespace starta
