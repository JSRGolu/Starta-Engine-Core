#include "game/HudCanvas.hpp"
namespace starta {
void HudCanvas::text(float x, float y, std::string value, float scale, Vec3 color) {
    items.push_back({x, y, 0, 0, scale, color, std::move(value)});
}
void HudCanvas::rect(float x, float y, float w, float h, Vec3 color) {
    items.push_back({x, y, w, h, 0, color, {}});
}
void HudCanvas::bar(float x, float y, float w, float h, double f, Vec3 c) {
    rect(x, y, w, h, {.18, .23, .24});
    rect(x, y, w * std::clamp(f, 0., 1.), h, c);
}
void HudCanvas::crosshair(float x, float y) {
    rect(x - 5, y - 1, 10, 2, {1, 1, 1});
    rect(x - 1, y - 5, 2, 10, {1, 1, 1});
}
} // namespace starta
