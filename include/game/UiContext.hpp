#pragma once
#include "game/HudCanvas.hpp"
#include "input/InputCode.hpp"
#include <cstdint>
#include <functional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace starta {

struct UiRect {
    float x = 0, y = 0, w = 0, h = 0;
    bool contains(float px, float py) const {
        return px >= x && py >= y && px <= x + w && py <= y + h;
    }
};

struct UiInput {
    float mouseX = 0, mouseY = 0;
    bool mouseDown = false;
    bool mousePressed = false;
    bool mouseReleased = false;
    float scrollY = 0.f;
    bool navUp = false, navDown = false, navLeft = false, navRight = false, navAccept = false;
    float windowWidth = 1180.f, windowHeight = 740.f;
};

enum class UiSoundEvent : std::uint8_t { Hover = 0, Click, Toggle, Slider };

struct UiTheme {
    Vec3 panelBg{.065, .080, .095};
    float panelAlpha = .88f;
    Vec3 headerBg{.10, .125, .145};
    Vec3 border{.78, .86, .92};
    float borderAlpha = .20f;
    Vec3 controlBg{.13, .16, .19};
    Vec3 controlHover{.19, .235, .28};
    Vec3 controlActive{.26, .31, .36};
    Vec3 accent{.96, .68, .30};
    Vec3 accentDark{.62, .42, .16};
    Vec3 text{.95, .96, .93};
    Vec3 muted{.64, .70, .74};
    float padding = 14.f;
    float spacing = 8.f;
    float rowHeight = 28.f;
    float cornerRadius = 6.f;
};

/// Lightweight immediate-mode UI context built on HudCanvas (pure StartaCore, headless-testable).
class UiContext {
    using UiId = std::uint64_t;

    struct PanelFrame {
        UiRect bounds;
        UiRect clipBounds;
        float cursorX = 0, cursorY = 0, startY = 0, viewHeight = 0, contentWidth = 0;
        float appliedScroll = 0.f;
        float *scrollOffset = nullptr;
        bool clipped = false;
    };
    struct RowFrame {
        float startX = 0, y = 0, height = 0, gap = 8.f;
        std::vector<float> colWidths;
        int currentCol = 0;
    };

    HudCanvas *canvas_ = nullptr;
    UiInput in_{};
    UiTheme theme_{};
    UiId hotId_ = 0;
    UiId prevHotId_ = 0;
    UiId activeId_ = 0;
    UiId lastWidgetId_ = 0;
    bool lastWidgetHovered_ = false;
    bool widgetConsumedScroll_ = false;
    int focusedIndex_ = -1;
    int widgetCounter_ = 0;
    bool wantMouse_ = false;
    bool wantKeyboard_ = false;

    std::vector<UiId> idStack_;
    std::vector<PanelFrame> panels_;
    std::vector<RowFrame> rows_;
    std::vector<UiRect> currentHitRects_;
    std::vector<UiRect> prevHitRects_;
    std::string pendingTooltip_;
    float tooltipX_ = 0, tooltipY_ = 0;

    UiId makeId(std::string_view label) const;
    UiRect nextRect(float height, float explicitWidth = 0.f);
    void advanceCursor(float height);
    bool pointerAllowed(const UiRect &r) const;
    bool isFocusedWidget(int idx) const { return focusedIndex_ >= 0 && focusedIndex_ == idx; }
    void emitSound(UiSoundEvent ev);

  public:
    std::function<void(UiSoundEvent)> onSound;

    void beginFrame(HudCanvas &canvas, const UiInput &input);
    void endFrame();

    bool wantsMouseAt(float x, float y) const;
    bool wantCaptureMouse() const { return wantMouse_; }
    bool wantCaptureKeyboard() const { return wantKeyboard_; }
    void setKeyboardCaptured(bool captured) { wantKeyboard_ = captured; }
    void registerHitRect(UiRect r);

    HudCanvas &canvas() { return *canvas_; }
    const UiInput &input() const { return in_; }
    UiTheme &theme() { return theme_; }
    const UiTheme &theme() const { return theme_; }

    void pushId(std::string_view id);
    void pushId(int id);
    void popId();

    bool beginPanel(std::string_view id, float x, float y, float w, float h, std::string title = {},
                    float bottomReserved = 0.f, float *scrollOffset = nullptr);
    void endPanel();
    void beginRow(int columns, float height = 0.f);
    void beginSplitRow(float leftFraction, float height = 0.f, float gap = 20.f);
    void endRow();
    void spacing(float px = 6.f);
    void separator();
    void sectionHeader(std::string_view title);
    void label(std::string_view text, float scale = 1.4f, bool muted = false);
    void valueRow(std::string_view key, std::string_view value, Vec3 valueColor = {.95, .96, .93});

    bool button(std::string_view label, float width = 0.f, bool highlighted = false);
    bool buttonAt(std::string_view id, UiRect r, std::string_view label, bool highlighted = false);

    bool toggle(std::string_view label, bool &value);
    bool toggleAt(std::string_view id, UiRect r, std::string_view label, bool &value);

    bool slider(std::string_view label, float &value, float minVal, float maxVal,
                const char *fmt = "%.2f", float step = 0.f);
    bool sliderAt(std::string_view id, UiRect r, std::string_view label, float &value, float minVal,
                  float maxVal, const char *fmt = "%.2f", float step = 0.f);

    bool cycle(std::string_view label, int &index, std::span<const std::string_view> options);
    bool cycleAt(std::string_view id, UiRect r, std::string_view label, int &index,
                 std::span<const std::string_view> options);

    bool tabs(std::string_view id, int &activeTab, std::span<const std::string_view> labels);

    bool keyBindButton(std::string_view id, std::string_view label, const InputBinding &binding,
                       bool listening);

    void tooltip(std::string_view text);
};

} // namespace starta
