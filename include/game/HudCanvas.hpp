#pragma once
#include "core/Math.hpp"
#include <string>
#include <vector>
namespace starta {
/// Screen-space drawing commands collected each frame. Coordinates are pixels from top left.
class HudCanvas {
  public:
    struct Item {
        float x, y, w, h, scale;
        Vec3 color;
        std::string label;
    };
    std::vector<Item> items;
    void text(float x, float y, std::string value, float scale = 2, Vec3 color = {1, 1, 1});
    void rect(float x, float y, float w, float h, Vec3 color);
    void bar(float x, float y, float w, float h, double fraction, Vec3 color);
    void crosshair(float x, float y);
};
} // namespace starta
