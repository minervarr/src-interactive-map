#pragma once
// Right-hand data panel and hover tooltip. Drawn into the caller's front-shape
// layer (background/chrome) and MSDF text buffer (all text).

#include "canvas.hh"
#include "text_atlas.hh"
#include "text_canvas.hh"
#include "data.hh"
#include "world.hh"

#include <cstdint>

struct UiDraw {
    const World* world = nullptr;
    const DataSet* data = nullptr;
    int a = -1;
    int b = -1;
    int hover = -1;
    float mouseX = 0, mouseY = 0;
    bool showTooltip = false;
    // Table scroll offset in buffer pixels. draw_ui clamps it; callers can
    // pass any value (the wheel path uses clamp_panel_scroll first).
    float scroll = 0.0f;
};

Rect panel_rect(uint32_t width, uint32_t height);
bool point_in_panel(float x, float y, uint32_t width, uint32_t height);

// Geometry of the scrollable part of the panel. Rows are laid out from
// rowsTop (unscrolled baseline of row 0) to contentHeight; rowsBottom is the
// clip limit above the fixed source footer. maxScroll is 0 when the table
// fits, which is every window >= ~720 px high.
struct PanelMetrics {
    Rect panel;
    float rowsTop = 0.0f;
    float rowsBottom = 0.0f;
    float contentHeight = 0.0f;
    float maxScroll = 0.0f;
};

PanelMetrics panel_metrics(uint32_t width, uint32_t height, bool compare);
float clamp_panel_scroll(float scroll, uint32_t width, uint32_t height,
                         bool compare);
// One wheel notch, in pixels: three rows.
float panel_scroll_step();

// The Canvas must already route SDF primitives to the front layer and text to
// the MSDF quads (useFrontShapes + useMsdf).
void draw_ui(Canvas& canvas, const UiDraw& ui, uint32_t width, uint32_t height);
