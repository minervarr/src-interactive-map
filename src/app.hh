#pragma once
// Camera, projection to screen space, and the map draw calls.
//
// Geometry lives in lon/lat (world.hh). A camera change re-projects into
// ScreenWorld; colour changes never need to touch the projection.

#include "canvas.hh"
#include "world.hh"

#include <cstdint>
#include <vector>

struct View {
    float scale = 1.0f;   // screen px per Equal Earth unit
    float ox = 0.0f;      // screen x of projection origin
    float oy = 0.0f;      // screen y of projection origin (y-down)

    float sx(double x) const { return ox + scale * float(x); }
    float sy(double y) const { return oy - scale * float(y); }
};

// Wayland reports pointer positions in surface-local logical units, while the
// renderer and every screen-space structure here are in buffer pixels
// (logical × integer buffer scale). Convert at the event boundary so hit
// tests, camera maths and UI layout all share one coordinate space.
inline float buffer_coord(float logical, int32_t bufferScale) {
    return logical * float(bufferScale > 0 ? bufferScale : 1);
}

// Fit the whole projection (not just land) into the window with a margin.
View fit_view(uint32_t width, uint32_t height, float marginPx = 24.0f);

// The framing calibrated against Equal-Earth-Outline.svg: 1224×792,
// 206.4 px/unit, centre (611.85, 409.15). Used by the M2 comparison probe.
View svg_calibrated_view();

struct ScreenRing {
    std::vector<float> xy;      // x,y pairs, still without the closing vertex
    float minX = 0, minY = 0, maxX = 0, maxY = 0;
};

struct ScreenCountry {
    std::vector<ScreenRing> rings;   // all polygons' rings, outer and holes
    float minX = 0, minY = 0, maxX = 0, maxY = 0;
};

struct ScreenWorld {
    std::vector<ScreenCountry> countries;
};

void project_world(const World& world, const View& view, ScreenWorld& out);

// Screen-space hit-test using the same signed-crossing rule as the fill, so a
// click can never disagree with the pixels (Lesotho's hole included). Scans
// countries back-to-front; returns the drawn-topmost hit or -1.
int country_at(const ScreenWorld& world, float x, float y);

// Zoom/pan state. `base` is the fit for the current window; the live view is
// base scaled by zoom and shifted by pan, clamped so the projection cannot
// leave the window.
struct Camera {
    View base{1.0f, 0.0f, 0.0f};
    float zoom = 1.0f;
    float panX = 0.0f, panY = 0.0f;
    uint32_t width = 0, height = 0;
    uint32_t areaW = 0, areaH = 0;   // visible map area (left of the panel)

    void set_window(uint32_t w, uint32_t h);
    View view() const;
    void zoom_at(float factor, float mx, float my);
    void pan_by(float dx, float dy);
    void reset();

private:
    void clamp_pan();
};

// Nonzero-winding fills. Call before useFrontShapes().
void draw_fills(Canvas& canvas, const ScreenWorld& world, Color fill);

// Same, with indices `a` and `b` painted in their own colours. Pass -1 for an
// empty slot. A country is painted once, in one colour: overdrawing a second
// coincident ring would tie with the first fill in the colour rule.
void draw_fills_select(Canvas& canvas, const ScreenWorld& world,
                       int a, int b, Color base, Color fillA, Color fillB);

// Closed borders for every ring, in the current SDF target (front layer).
void draw_borders(Canvas& canvas, const ScreenWorld& world,
                  float thickness, Color ink);

// Closed border for one country (hover / selection outlines).
void stroke_country(Canvas& canvas, const ScreenCountry& country,
                    float thickness, Color colour);

// Replicates tiling.slang's winding registration on the CPU, so capacity can
// be checked without reading the GPU buffer. Counts only types 4/5/6.
struct TilePressure {
    uint32_t maxCurves = 0;        // winding (fill) curves per tile
    uint32_t overLimitTiles = 0;   // winding tiles that would drop curves
    uint32_t windingRecords = 0;
    uint32_t maxSdf = 0;           // SDF primitives (borders, panel) per tile
    uint32_t overLimitSdfTiles = 0;
    uint32_t sdfRecords = 0;
    uint32_t totalTiles = 0;
};

TilePressure tile_pressure(const std::vector<float>& curves,
                           uint32_t width, uint32_t height);
