#pragma once
#include "input/Command.hpp"
namespace starta {
struct GameInput {
    Movement movement;
    bool jump = false, interact = false, fire = false, epoch = false, cameraToggle = false,
         captured = false;
    double lookX = 0, lookY = 0, mouseX = 0, mouseY = 0;
    unsigned width = 1180, height = 740;
};
} // namespace starta
