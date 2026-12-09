#include "game/HudCanvas.hpp"
#include <algorithm>

namespace starta {

float HudCanvas::measureTextWidth(std::string_view value, float scale) {
    if (value.empty() || scale <= 0.f)
        return 0.f;
    return float(value.size()) * 6.f * scale - scale;
}

void HudCanvas::text(float x, float y, std::string value, float scale, Vec3 color, float alpha) {
    Item it;
    it.kind = HudItemKind::Text;
    it.x = x;
    it.y = y;
    it.scale = scale;
    it.color = color;
    it.alpha = std::clamp(alpha, 0.f, 1.f);
    it.label = std::move(value);
    items.push_back(std::move(it));
}

void HudCanvas::textAligned(float x, float y, float w, float h, std::string value, float scale,
                            Vec3 color, TextAlign hAlign, TextAlign vAlign, float alpha) {
    float tw = measureTextWidth(value, scale);
    float th = measureTextHeight(scale);
    float tx = x;
    if (hAlign == TextAlign::Center)
        tx = x + (w - tw) * 0.5f;
    else if (hAlign == TextAlign::End)
        tx = x + w - tw;
    float ty = y;
    if (vAlign == TextAlign::Center)
        ty = y + (h - th) * 0.5f;
    else if (vAlign == TextAlign::End)
        ty = y + h - th;
    text(tx, ty, std::move(value), scale, color, alpha);
}

void HudCanvas::rect(float x, float y, float w, float h, Vec3 color, float alpha) {
    Item it;
    it.kind = HudItemKind::Rect;
    it.x = x;
    it.y = y;
    it.w = w;
    it.h = h;
    it.color = color;
    it.alpha = std::clamp(alpha, 0.f, 1.f);
    items.push_back(std::move(it));
}

void HudCanvas::roundedRect(float x, float y, float w, float h, Vec3 color, float alpha,
                            float radius, float borderWidth, Vec3 borderColor, float borderAlpha) {
    Item it;
    it.kind = HudItemKind::RoundedRect;
    it.x = x;
    it.y = y;
    it.w = w;
    it.h = h;
    it.color = color;
    it.alpha = std::clamp(alpha, 0.f, 1.f);
    it.radius = std::max(0.f, radius);
    it.borderWidth = std::max(0.f, borderWidth);
    it.borderColor = borderColor;
    it.borderAlpha = std::clamp(borderAlpha, 0.f, 1.f);
    items.push_back(std::move(it));
}

void HudCanvas::panel(float x, float y, float w, float h, std::string title, Vec3 bg, float alpha,
                      Vec3 accent) {
    roundedRect(x, y, w, h, bg, alpha, 8.f, 1.2f, {0.82, 0.88, 0.92}, 0.18f * alpha);
    if (!title.empty()) {
        roundedRect(x + 1.f, y + 1.f, std::max(0.f, w - 2.f), 31.f,
                    {bg.x + 0.04, bg.y + 0.045, bg.z + 0.05}, std::min(1.f, alpha + 0.06f), 7.f);
        rect(x + 12.f, y + 32.f, std::max(0.f, w - 24.f), 1.5f, accent, 0.55f);
        float maxTitleW = std::max(16.f, w - 28.f);
        float titleScale = 1.55f;
        float tw = measureTextWidth(title, titleScale);
        if (tw > maxTitleW && tw > 0.f)
            titleScale = std::max(0.95f, titleScale * (maxTitleW / tw));
        pushClip(x + 10.f, y + 2.f, std::max(0.f, w - 20.f), 29.f);
        textAligned(x + 14.f, y + 2.f, maxTitleW, 29.f, std::move(title), titleScale,
                    {.95, .96, .93}, TextAlign::Start, TextAlign::Center, 1.f);
        popClip();
    }
}

void HudCanvas::bar(float x, float y, float w, float h, double f, Vec3 c, float alpha) {
    roundedRect(x, y, w, h, {.16, .20, .23}, alpha, std::min(4.f, h * 0.5f));
    float fillW = float(w * std::clamp(f, 0.0, 1.0));
    if (fillW > 0.5f)
        roundedRect(x, y, fillW, h, c, alpha, std::min(4.f, h * 0.5f));
}

void HudCanvas::crosshair(float x, float y, float alpha) {
    rect(x - 5.f, y - 1.f, 10.f, 2.f, {1, 1, 1}, alpha);
    rect(x - 1.f, y - 5.f, 2.f, 10.f, {1, 1, 1}, alpha);
}

void HudCanvas::icon(float x, float y, UiIcon id, float scale, Vec3 color, float alpha) {
    Item it;
    it.kind = HudItemKind::Icon;
    it.x = x;
    it.y = y;
    it.scale = scale;
    it.color = color;
    it.alpha = std::clamp(alpha, 0.f, 1.f);
    it.iconId = id;
    items.push_back(std::move(it));
}

void HudCanvas::line(float x0, float y0, float x1, float y1, float thickness, Vec3 color,
                     float alpha) {
    Item it;
    it.kind = HudItemKind::Line;
    it.x = x0;
    it.y = y0;
    it.w = x1;
    it.h = y1;
    it.scale = std::max(0.5f, thickness);
    it.color = color;
    it.alpha = std::clamp(alpha, 0.f, 1.f);
    items.push_back(std::move(it));
}

void HudCanvas::pushClip(float x, float y, float w, float h) {
    Item it;
    it.kind = HudItemKind::PushClip;
    it.x = x;
    it.y = y;
    it.w = std::max(0.f, w);
    it.h = std::max(0.f, h);
    items.push_back(std::move(it));
}

void HudCanvas::popClip() {
    Item it;
    it.kind = HudItemKind::PopClip;
    items.push_back(std::move(it));
}

} // namespace starta
