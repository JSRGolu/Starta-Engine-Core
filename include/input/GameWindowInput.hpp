#pragma once
#include "game/GameInput.hpp"
#include "input/MovementKeys.hpp"
#include "input/RelativeMouse.hpp"
#include <optional>
namespace starta {
struct WindowFrame {
    GameInput game;
    bool close = false, restart = false;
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
