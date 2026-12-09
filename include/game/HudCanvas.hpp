#pragma once
#include "core/Math.hpp"
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace starta {

enum class UiIcon : std::uint8_t {
    Check = 0,
    Cross,
    ChevronLeft,
    ChevronRight,
    ChevronUp,
    ChevronDown,
    Speaker,
    Gear
};

enum class TextAlign : std::uint8_t { Start = 0, Center, End };

enum class HudItemKind : std::uint8_t {
    Rect = 0,
    RoundedRect,
    Text,
    Icon,
    Line,
    PushClip,
    PopClip
};

/// Screen-space drawing commands collected each frame. Coordinates are window units from top-left.
class HudCanvas {
  public:
    struct Item {
        HudItemKind kind = HudItemKind::Rect;
        float x = 0, y = 0, w = 0, h = 0, scale = 0;
        Vec3 color{1, 1, 1};
        float alpha = 1.f;
        float radius = 0.f;
        float borderWidth = 0.f;
        Vec3 borderColor{1, 1, 1};
        float borderAlpha = 0.f;
        UiIcon iconId = UiIcon::Check;
        std::string label;
    };

    std::vector<Item> items;

    static float measureTextWidth(std::string_view value, float scale);
    static float measureTextHeight(float scale) { return 7.f * scale; }

    void text(float x, float y, std::string value, float scale = 2.f, Vec3 color = {1, 1, 1},
              float alpha = 1.f);
    void textAligned(float x, float y, float w, float h, std::string value, float scale,
                     Vec3 color = {1, 1, 1}, TextAlign hAlign = TextAlign::Start,
                     TextAlign vAlign = TextAlign::Center, float alpha = 1.f);
    void rect(float x, float y, float w, float h, Vec3 color, float alpha = 1.f);
    void roundedRect(float x, float y, float w, float h, Vec3 color, float alpha = 1.f,
                     float radius = 6.f, float borderWidth = 0.f, Vec3 borderColor = {1, 1, 1},
                     float borderAlpha = 0.f);
    void panel(float x, float y, float w, float h, std::string title = {},
               Vec3 bg = {.07, .085, .10}, float alpha = .86f, Vec3 accent = {.96, .68, .30});
    void bar(float x, float y, float w, float h, double fraction, Vec3 color, float alpha = 1.f);
    void crosshair(float x, float y, float alpha = 1.f);
    void icon(float x, float y, UiIcon id, float scale = 2.f, Vec3 color = {1, 1, 1},
              float alpha = 1.f);
    void line(float x0, float y0, float x1, float y1, float thickness, Vec3 color,
              float alpha = 1.f);
    void pushClip(float x, float y, float w, float h);
    void popClip();
};

} // namespace starta
