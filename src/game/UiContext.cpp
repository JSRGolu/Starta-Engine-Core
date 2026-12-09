#include "game/UiContext.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace starta {
namespace {
constexpr std::uint64_t kFnvOffset = 14695981039346656037ull;
constexpr std::uint64_t kFnvPrime = 1099511628211ull;

std::uint64_t fnvMix(std::uint64_t h, std::string_view s) {
    for (char c : s) {
        h ^= static_cast<unsigned char>(c);
        h *= kFnvPrime;
    }
    return h;
}

float fitTextScale(std::string_view text, float preferredScale, float maxWidth,
                   float minScale = 0.9f) {
    float tw = HudCanvas::measureTextWidth(text, preferredScale);
    if (tw <= maxWidth || tw <= 0.f || maxWidth <= 0.f)
        return preferredScale;
    return std::max(minScale, preferredScale * (maxWidth / tw));
}
} // namespace

UiContext::UiId UiContext::makeId(std::string_view label) const {
    UiId h = idStack_.empty() ? kFnvOffset : idStack_.back();
    h ^= 0x9e3779b97f4a7c15ull;
    return fnvMix(h, label);
}

void UiContext::emitSound(UiSoundEvent ev) {
    if (onSound)
        onSound(ev);
}

bool UiContext::pointerAllowed(const UiRect &r) const {
    if (!r.contains(in_.mouseX, in_.mouseY))
        return false;
    if (!panels_.empty() && panels_.back().clipped)
        return panels_.back().clipBounds.contains(in_.mouseX, in_.mouseY);
    return true;
}

void UiContext::beginFrame(HudCanvas &canvas, const UiInput &input) {
    canvas_ = &canvas;
    in_ = input;
    prevHotId_ = hotId_;
    hotId_ = 0;
    lastWidgetId_ = 0;
    lastWidgetHovered_ = false;
    widgetConsumedScroll_ = false;
    int prevCount = widgetCounter_;
    widgetCounter_ = 0;
    if (prevCount > 0) {
        if (in_.navDown)
            focusedIndex_ = (focusedIndex_ + 1) % prevCount;
        else if (in_.navUp)
            focusedIndex_ = focusedIndex_ <= 0 ? prevCount - 1 : focusedIndex_ - 1;
    } else {
        focusedIndex_ = -1;
    }
    if (in_.mousePressed)
        focusedIndex_ = -1;
    wantMouse_ = activeId_ != 0;
    wantKeyboard_ = false;
    panels_.clear();
    rows_.clear();
    idStack_.clear();
    currentHitRects_.clear();
    pendingTooltip_.clear();
}

void UiContext::endFrame() {
    if (!pendingTooltip_.empty() && canvas_) {
        float scale = 1.25f;
        float tw = HudCanvas::measureTextWidth(pendingTooltip_, scale);
        float w = tw + 18.f;
        float h = 24.f;
        float x = std::clamp(tooltipX_ + 12.f, 8.f, std::max(8.f, in_.windowWidth - w - 8.f));
        float y = std::clamp(tooltipY_ + 18.f, 8.f, std::max(8.f, in_.windowHeight - h - 8.f));
        canvas_->roundedRect(x, y, w, h, {.05, .06, .075}, 0.94f, 5.f, 1.f, theme_.accent, 0.55f);
        canvas_->textAligned(x + 9.f, y, tw, h, pendingTooltip_, scale, theme_.text,
                             TextAlign::Start, TextAlign::Center, 1.f);
    }
    if (in_.mouseReleased || !in_.mouseDown)
        activeId_ = 0;
    if (hotId_ != 0 && hotId_ != prevHotId_ && activeId_ == 0)
        emitSound(UiSoundEvent::Hover);
    if (!wantMouse_) {
        for (const auto &r : currentHitRects_) {
            if (r.contains(in_.mouseX, in_.mouseY)) {
                wantMouse_ = true;
                break;
            }
        }
    }
    prevHitRects_ = currentHitRects_;
    canvas_ = nullptr;
}

bool UiContext::wantsMouseAt(float x, float y) const {
    if (activeId_ != 0)
        return true;
    for (const auto &r : prevHitRects_)
        if (r.contains(x, y))
            return true;
    return false;
}

void UiContext::registerHitRect(UiRect r) {
    currentHitRects_.push_back(r);
    if (r.contains(in_.mouseX, in_.mouseY))
        wantMouse_ = true;
}

void UiContext::pushId(std::string_view id) {
    UiId base = idStack_.empty() ? kFnvOffset : idStack_.back();
    idStack_.push_back(fnvMix(base ^ 0x517cc1b727220a95ull, id));
}

void UiContext::pushId(int id) {
    UiId base = idStack_.empty() ? kFnvOffset : idStack_.back();
    idStack_.push_back((base ^ static_cast<UiId>(id + 1)) * kFnvPrime);
}

void UiContext::popId() {
    if (!idStack_.empty())
        idStack_.pop_back();
}

UiRect UiContext::nextRect(float height, float explicitWidth) {
    if (!rows_.empty()) {
        auto &row = rows_.back();
        float x = row.startX;
        for (int i = 0; i < row.currentCol && i < int(row.colWidths.size()); ++i)
            x += row.colWidths[size_t(i)] + row.gap;
        float colW = row.currentCol < int(row.colWidths.size()) ? row.colWidths[size_t(row.currentCol)]
                                                                : 100.f;
        float w = explicitWidth > 0.f ? explicitWidth : colW;
        float h = row.height > 0.f ? row.height : height;
        ++row.currentCol;
        return {x, row.y, w, h};
    }
    if (!panels_.empty()) {
        auto &p = panels_.back();
        float w = explicitWidth > 0.f ? explicitWidth : p.contentWidth;
        UiRect r{p.cursorX, p.cursorY, w, height};
        p.cursorY += height + theme_.spacing;
        return r;
    }
    return {16.f, 16.f, explicitWidth > 0.f ? explicitWidth : 240.f, height};
}

void UiContext::advanceCursor(float height) {
    if (!panels_.empty() && rows_.empty())
        panels_.back().cursorY += height + theme_.spacing;
}

bool UiContext::beginPanel(std::string_view id, float x, float y, float w, float h,
                           std::string title, float bottomReserved, float *scrollOffset) {
    if (!canvas_)
        return false;
    pushId(id);
    UiRect bounds{x, y, w, h};
    registerHitRect(bounds);
    const bool hasTitle = !title.empty();
    canvas_->panel(x, y, w, h, std::move(title), theme_.panelBg, theme_.panelAlpha, theme_.accent);
    float topOffset = hasTitle ? 42.f : theme_.padding;
    float viewTop = y + topOffset;
    float bottomPad = bottomReserved > 0.f ? bottomReserved : theme_.padding * 0.5f;
    float viewH = std::max(0.f, h - topOffset - bottomPad);
    float appliedScroll = scrollOffset ? std::max(0.f, *scrollOffset) : 0.f;
    float scrollbarReserve = scrollOffset ? 8.f : 0.f;
    UiRect clip{x + 2.f, viewTop - 2.f, std::max(0.f, w - 4.f), std::max(0.f, viewH + 4.f)};
    canvas_->pushClip(clip.x, clip.y, clip.w, clip.h);
    panels_.push_back({bounds, clip, x + theme_.padding, viewTop - appliedScroll, viewTop, viewH,
                       std::max(0.f, w - 2.f * theme_.padding - scrollbarReserve), appliedScroll,
                       scrollOffset, true});
    return true;
}

void UiContext::endPanel() {
    if (!panels_.empty()) {
        auto p = panels_.back();
        if (p.clipped && canvas_)
            canvas_->popClip();
        if (p.scrollOffset && canvas_) {
            float totalContentH = std::max(0.f, (p.cursorY + p.appliedScroll) - p.startY);
            float maxScroll = std::max(0.f, totalContentH - p.viewHeight);
            if (maxScroll > 1.f && p.bounds.contains(in_.mouseX, in_.mouseY) &&
                std::abs(in_.scrollY) > 1e-4f && !widgetConsumedScroll_) {
                *p.scrollOffset = std::clamp(*p.scrollOffset - in_.scrollY * 24.f, 0.f, maxScroll);
            } else {
                *p.scrollOffset = std::clamp(*p.scrollOffset, 0.f, maxScroll);
            }
            if (maxScroll > 1.f && p.viewHeight > 24.f) {
                float trackX = p.bounds.x + p.bounds.w - 8.f;
                float trackY = p.startY;
                float trackH = p.viewHeight;
                float thumbH = std::max(24.f, trackH * (p.viewHeight / totalContentH));
                float t = *p.scrollOffset / maxScroll;
                float thumbY = trackY + t * (trackH - thumbH);
                canvas_->roundedRect(trackX, trackY, 4.f, trackH, theme_.controlBg, 0.7f, 2.f);
                canvas_->roundedRect(trackX, thumbY, 4.f, thumbH, theme_.accent, 0.85f, 2.f);
            }
        }
        panels_.pop_back();
    }
    popId();
}

void UiContext::beginRow(int columns, float height) {
    columns = std::max(1, columns);
    float h = height > 0.f ? height : theme_.rowHeight;
    float startX = panels_.empty() ? 16.f : panels_.back().cursorX;
    float y = panels_.empty() ? 16.f : panels_.back().cursorY;
    float totalW = panels_.empty() ? 240.f : panels_.back().contentWidth;
    float gap = theme_.spacing;
    float colW = std::max(10.f, (totalW - gap * float(columns - 1)) / float(columns));
    rows_.push_back({startX, y, h, gap, std::vector<float>(size_t(columns), colW), 0});
}

void UiContext::beginSplitRow(float leftFraction, float height, float gap) {
    float frac = std::clamp(leftFraction, 0.15f, 0.85f);
    float h = height > 0.f ? height : theme_.rowHeight;
    float startX = panels_.empty() ? 16.f : panels_.back().cursorX;
    float y = panels_.empty() ? 16.f : panels_.back().cursorY;
    float totalW = panels_.empty() ? 240.f : panels_.back().contentWidth;
    float avail = std::max(20.f, totalW - gap);
    float leftW = std::floor(avail * frac);
    float rightW = std::max(10.f, avail - leftW);
    rows_.push_back({startX, y, h, gap, {leftW, rightW}, 0});
}

void UiContext::endRow() {
    if (!rows_.empty()) {
        float h = rows_.back().height;
        rows_.pop_back();
        advanceCursor(h);
    }
}

void UiContext::spacing(float px) {
    if (!panels_.empty() && rows_.empty())
        panels_.back().cursorY += px;
}

void UiContext::separator() {
    if (!canvas_)
        return;
    UiRect r = nextRect(2.f);
    canvas_->rect(r.x, r.y, r.w, 1.f, theme_.border, 0.16f);
}

void UiContext::sectionHeader(std::string_view title) {
    if (!canvas_)
        return;
    UiRect r = nextRect(18.f);
    float scale = fitTextScale(title, 1.3f, r.w, 0.9f);
    canvas_->textAligned(r.x, r.y, r.w, r.h, std::string(title), scale, theme_.accent,
                         TextAlign::Start, TextAlign::Center, 0.95f);
}

void UiContext::label(std::string_view text, float scale, bool muted) {
    if (!canvas_)
        return;
    UiRect r = nextRect(HudCanvas::measureTextHeight(scale) + 6.f);
    float fit = fitTextScale(text, scale, r.w, 0.9f);
    canvas_->textAligned(r.x, r.y, r.w, r.h, std::string(text), fit,
                         muted ? theme_.muted : theme_.text, TextAlign::Start, TextAlign::Center,
                         1.f);
}

void UiContext::valueRow(std::string_view key, std::string_view value, Vec3 valueColor) {
    if (!canvas_)
        return;
    UiRect r = nextRect(20.f);
    float leftW = r.w * 0.52f;
    float rightW = r.w * 0.45f;
    canvas_->textAligned(r.x, r.y, leftW, r.h, std::string(key), fitTextScale(key, 1.35f, leftW),
                         theme_.muted, TextAlign::Start, TextAlign::Center, 1.f);
    canvas_->textAligned(r.x + r.w - rightW, r.y, rightW, r.h, std::string(value),
                         fitTextScale(value, 1.35f, rightW), valueColor, TextAlign::End,
                         TextAlign::Center, 1.f);
}

bool UiContext::button(std::string_view label, float width, bool highlighted) {
    return buttonAt(label, nextRect(theme_.rowHeight, width), label, highlighted);
}

bool UiContext::buttonAt(std::string_view idStr, UiRect r, std::string_view label,
                         bool highlighted) {
    if (!canvas_)
        return false;
    registerHitRect(r);
    UiId id = makeId(idStr);
    int idx = widgetCounter_++;
    bool focused = isFocusedWidget(idx);
    bool hovered = pointerAllowed(r) && (activeId_ == 0 || activeId_ == id);
    if (hovered)
        hotId_ = id;
    if (hovered && in_.mousePressed)
        activeId_ = id;
    bool clicked = (activeId_ == id && hovered && in_.mouseReleased) || (focused && in_.navAccept);

    Vec3 bg = highlighted ? theme_.accentDark : theme_.controlBg;
    Vec3 border = (hovered || focused || highlighted) ? theme_.accent : theme_.border;
    float borderA = (hovered || focused || highlighted) ? 0.85f : theme_.borderAlpha;
    if (activeId_ == id && hovered)
        bg = highlighted ? theme_.accent : theme_.controlActive;
    else if (hovered || focused)
        bg = highlighted ? theme_.accent : theme_.controlHover;

    float innerW = std::max(8.f, r.w - 14.f);
    float textScale = fitTextScale(label, 1.35f, innerW, 0.9f);

    canvas_->roundedRect(r.x, r.y, r.w, r.h, bg, 0.94f, theme_.cornerRadius, 1.2f, border, borderA);
    canvas_->textAligned(r.x + 7.f, r.y, innerW, r.h, std::string(label), textScale,
                         (highlighted && (hovered || activeId_ == id)) ? Vec3{.06, .07, .08}
                                                                       : theme_.text,
                         TextAlign::Center, TextAlign::Center, 1.f);

    lastWidgetId_ = id;
    lastWidgetHovered_ = hovered;
    if (clicked)
        emitSound(UiSoundEvent::Click);
    return clicked;
}

bool UiContext::toggle(std::string_view label, bool &value) {
    return toggleAt(label, nextRect(theme_.rowHeight), label, value);
}

bool UiContext::toggleAt(std::string_view idStr, UiRect r, std::string_view label, bool &value) {
    if (!canvas_)
        return false;
    registerHitRect(r);
    UiId id = makeId(idStr);
    int idx = widgetCounter_++;
    bool focused = isFocusedWidget(idx);
    bool hovered = pointerAllowed(r) && (activeId_ == 0 || activeId_ == id);
    if (hovered)
        hotId_ = id;
    if (hovered && in_.mousePressed)
        activeId_ = id;
    bool changed = (activeId_ == id && hovered && in_.mouseReleased) ||
                   (focused && (in_.navAccept || in_.navLeft || in_.navRight));
    if (changed) {
        value = !value;
        emitSound(UiSoundEvent::Toggle);
    }

    if (hovered || focused)
        canvas_->roundedRect(r.x - 4.f, r.y, r.w + 8.f, r.h, theme_.controlHover, 0.45f, 5.f);

    float pillW = 46.f, pillH = 20.f;
    float labelMaxW = std::max(12.f, r.w - pillW - 10.f);
    canvas_->textAligned(r.x, r.y, labelMaxW, r.h, std::string(label),
                         fitTextScale(label, 1.35f, labelMaxW), theme_.text, TextAlign::Start,
                         TextAlign::Center, 1.f);

    float px = r.x + r.w - pillW;
    float py = r.y + (r.h - pillH) * 0.5f;
    Vec3 pillBg = value ? theme_.accent : theme_.controlBg;
    canvas_->roundedRect(px, py, pillW, pillH, pillBg, 0.96f, pillH * 0.5f, 1.1f,
                         value ? theme_.accent : theme_.border, value ? 0.9f : 0.3f);
    float knobSize = pillH - 4.f;
    float kx = value ? (px + pillW - knobSize - 2.f) : (px + 2.f);
    canvas_->roundedRect(kx, py + 2.f, knobSize, knobSize, {.97, .98, .96}, 1.f, knobSize * 0.5f);

    lastWidgetId_ = id;
    lastWidgetHovered_ = hovered;
    return changed;
}

bool UiContext::slider(std::string_view label, float &value, float minVal, float maxVal,
                       const char *fmt, float step) {
    return sliderAt(label, nextRect(34.f), label, value, minVal, maxVal, fmt, step);
}

bool UiContext::sliderAt(std::string_view idStr, UiRect r, std::string_view label, float &value,
                         float minVal, float maxVal, const char *fmt, float step) {
    if (!canvas_ || maxVal <= minVal)
        return false;
    registerHitRect(r);
    UiId id = makeId(idStr);
    int idx = widgetCounter_++;
    bool focused = isFocusedWidget(idx);
    bool hovered = pointerAllowed(r) && (activeId_ == 0 || activeId_ == id);
    if (hovered)
        hotId_ = id;
    if (hovered && in_.mousePressed)
        activeId_ = id;

    // Inset track so the circular thumb stays strictly inside [r.x, r.x + r.w] at 0% and 100%.
    constexpr float kThumbPad = 7.f;
    float trackX = r.x + kThumbPad;
    float trackW = std::max(1.f, r.w - 2.f * kThumbPad);
    float trackY = r.y + r.h - 10.f;
    float trackH = 6.f;

    float oldVal = value;
    if (activeId_ == id && in_.mouseDown) {
        float t = std::clamp((in_.mouseX - trackX) / trackW, 0.f, 1.f);
        value = minVal + t * (maxVal - minVal);
        if (step > 0.f)
            value = std::round((value - minVal) / step) * step + minVal;
        value = std::clamp(value, minVal, maxVal);
    } else if (hovered && std::abs(in_.scrollY) > 1e-4f) {
        float delta = step > 0.f ? step : (maxVal - minVal) * 0.05f;
        value = std::clamp(value + (in_.scrollY > 0.f ? delta : -delta), minVal, maxVal);
        widgetConsumedScroll_ = true;
    } else if (focused && (in_.navLeft || in_.navRight)) {
        float delta = step > 0.f ? step : (maxVal - minVal) * 0.05f;
        value = std::clamp(value + (in_.navRight ? delta : -delta), minVal, maxVal);
    }

    char buf[64]{};
    std::snprintf(buf, sizeof(buf), fmt ? fmt : "%.2f", double(value));

    float labelW = r.w * 0.66f;
    float valW = r.w * 0.32f;
    canvas_->textAligned(r.x, r.y, labelW, 16.f, std::string(label),
                         fitTextScale(label, 1.35f, labelW),
                         (hovered || activeId_ == id || focused) ? theme_.text : theme_.muted,
                         TextAlign::Start, TextAlign::Center, 1.f);
    canvas_->textAligned(r.x + r.w - valW, r.y, valW, 16.f, buf, fitTextScale(buf, 1.35f, valW),
                         theme_.accent, TextAlign::End, TextAlign::Center, 1.f);

    float norm = std::clamp((value - minVal) / (maxVal - minVal), 0.f, 1.f);
    canvas_->roundedRect(trackX, trackY, trackW, trackH, theme_.controlBg, 0.95f, 3.f, 1.f,
                         theme_.border, 0.22f);
    if (norm * trackW > 1.f)
        canvas_->roundedRect(trackX, trackY, norm * trackW, trackH, theme_.accent, 0.95f, 3.f);

    float thumbR = (hovered || activeId_ == id || focused) ? 6.5f : 5.5f;
    float cx = trackX + norm * trackW;
    float cy = trackY + trackH * 0.5f;
    canvas_->roundedRect(cx - thumbR, cy - thumbR, thumbR * 2.f, thumbR * 2.f, {.97, .98, .96}, 1.f,
                         thumbR, 1.2f, theme_.accentDark, 0.9f);

    lastWidgetId_ = id;
    lastWidgetHovered_ = hovered;
    bool changed = std::abs(value - oldVal) > 1e-6f;
    if (changed)
        emitSound(UiSoundEvent::Slider);
    return changed;
}

bool UiContext::cycle(std::string_view label, int &index,
                      std::span<const std::string_view> options) {
    return cycleAt(label, nextRect(theme_.rowHeight), label, index, options);
}

bool UiContext::cycleAt(std::string_view idStr, UiRect r, std::string_view label, int &index,
                        std::span<const std::string_view> options) {
    if (!canvas_ || options.empty())
        return false;
    registerHitRect(r);
    int count = int(options.size());
    index = ((index % count) + count) % count;

    UiId id = makeId(idStr);
    int idx = widgetCounter_++;
    bool focused = isFocusedWidget(idx);

    float ctrlW = std::min(190.f, r.w * 0.52f);
    UiRect ctrl{r.x + r.w - ctrlW, r.y + 1.f, ctrlW, r.h - 2.f};
    UiRect leftBtn{ctrl.x, ctrl.y, 24.f, ctrl.h};

    bool hovered = pointerAllowed(ctrl) && (activeId_ == 0 || activeId_ == id);
    if (hovered)
        hotId_ = id;
    if (hovered && in_.mousePressed)
        activeId_ = id;

    int delta = 0;
    if (activeId_ == id && hovered && in_.mouseReleased) {
        if (leftBtn.contains(in_.mouseX, in_.mouseY))
            delta = -1;
        else
            delta = 1;
    } else if (hovered && std::abs(in_.scrollY) > 1e-4f) {
        delta = in_.scrollY > 0.f ? 1 : -1;
        widgetConsumedScroll_ = true;
    } else if (focused) {
        if (in_.navLeft)
            delta = -1;
        else if (in_.navRight || in_.navAccept)
            delta = 1;
    }

    if (delta != 0) {
        index = ((index + delta) % count + count) % count;
        emitSound(UiSoundEvent::Click);
    }

    float labelW = std::max(12.f, r.w - ctrlW - 8.f);
    canvas_->textAligned(r.x, r.y, labelW, r.h, std::string(label),
                         fitTextScale(label, 1.35f, labelW), theme_.text, TextAlign::Start,
                         TextAlign::Center, 1.f);
    canvas_->roundedRect(ctrl.x, ctrl.y, ctrl.w, ctrl.h,
                         (hovered || focused) ? theme_.controlHover : theme_.controlBg, 0.94f, 5.f,
                         1.1f, (hovered || focused) ? theme_.accent : theme_.border,
                         (hovered || focused) ? 0.75f : theme_.borderAlpha);
    canvas_->icon(leftBtn.x + 7.f, leftBtn.y + (leftBtn.h - 10.f) * 0.5f, UiIcon::ChevronLeft,
                  1.3f, theme_.muted, 0.95f);
    canvas_->icon(ctrl.x + ctrl.w - 17.f, ctrl.y + (ctrl.h - 10.f) * 0.5f, UiIcon::ChevronRight,
                  1.3f, theme_.muted, 0.95f);
    float valW = std::max(10.f, ctrl.w - 44.f);
    std::string_view opt = options[size_t(index)];
    canvas_->textAligned(ctrl.x + 22.f, ctrl.y, valW, ctrl.h, std::string(opt),
                         fitTextScale(opt, 1.35f, valW), theme_.accent, TextAlign::Center,
                         TextAlign::Center, 1.f);

    lastWidgetId_ = id;
    lastWidgetHovered_ = hovered;
    return delta != 0;
}

bool UiContext::tabs(std::string_view idStr, int &activeTab,
                     std::span<const std::string_view> labels) {
    if (!canvas_ || labels.empty())
        return false;
    pushId(idStr);
    UiRect bar = nextRect(30.f);
    registerHitRect(bar);
    float tabW = (bar.w - 4.f * float(labels.size() - 1)) / float(labels.size());
    bool changed = false;
    for (int i = 0; i < int(labels.size()); ++i) {
        UiRect tr{bar.x + float(i) * (tabW + 4.f), bar.y, tabW, bar.h};
        UiId id = makeId(labels[size_t(i)]);
        bool hovered = pointerAllowed(tr) && (activeId_ == 0 || activeId_ == id);
        if (hovered)
            hotId_ = id;
        if (hovered && in_.mousePressed)
            activeId_ = id;
        if (activeId_ == id && hovered && in_.mouseReleased) {
            if (activeTab != i) {
                activeTab = i;
                changed = true;
                emitSound(UiSoundEvent::Click);
            }
        }
        bool active = activeTab == i;
        canvas_->roundedRect(tr.x, tr.y, tr.w, tr.h,
                             active ? theme_.headerBg
                                    : (hovered ? theme_.controlHover : theme_.controlBg),
                             0.95f, 5.f, 1.f, active ? theme_.accent : theme_.border,
                             active ? 0.85f : 0.18f);
        if (active)
            canvas_->rect(tr.x + 6.f, tr.y + tr.h - 2.5f, std::max(0.f, tr.w - 12.f), 2.5f,
                          theme_.accent, 1.f);
        float innerW = std::max(8.f, tr.w - 8.f);
        canvas_->textAligned(tr.x + 4.f, tr.y, innerW, tr.h, std::string(labels[size_t(i)]),
                             fitTextScale(labels[size_t(i)], 1.35f, innerW),
                             active ? theme_.accent : theme_.text, TextAlign::Center,
                             TextAlign::Center, 1.f);
    }
    popId();
    return changed;
}

bool UiContext::keyBindButton(std::string_view idStr, std::string_view label,
                              const InputBinding &binding, bool listening) {
    if (!canvas_)
        return false;
    UiRect r = nextRect(24.f);
    registerHitRect(r);
    float btnW = 130.f;
    UiRect btn{r.x + r.w - btnW, r.y, btnW, r.h};
    float labelW = std::max(12.f, r.w - btnW - 8.f);
    canvas_->textAligned(r.x, r.y, labelW, r.h, std::string(label),
                         fitTextScale(label, 1.35f, labelW), theme_.text, TextAlign::Start,
                         TextAlign::Center, 1.f);
    std::string badge = listening ? "Press key..." : ("[" + binding.displayName() + "]");
    return buttonAt(idStr, btn, badge, listening);
}

void UiContext::tooltip(std::string_view text) {
    if (lastWidgetHovered_ && !text.empty()) {
        pendingTooltip_ = std::string(text);
        tooltipX_ = in_.mouseX;
        tooltipY_ = in_.mouseY;
    }
}

} // namespace starta
