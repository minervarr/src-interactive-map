#include "ui.hh"

#include "format.hh"

#include <algorithm>
#include <cmath>
#include <string>

namespace {

const Color kPanelBg   { 0.984f, 0.980f, 0.965f, 1.0f };
const Color kPanelEdge { 0.820f, 0.808f, 0.776f, 1.0f };
const Color kInk       { 0.106f, 0.106f, 0.106f, 1.0f };
const Color kDim       { 0.420f, 0.412f, 0.392f, 1.0f };
const Color kAltRow    { 0.945f, 0.941f, 0.922f, 1.0f };
const Color kAmber     { 0.949f, 0.714f, 0.294f, 1.0f };
const Color kBlue      { 0.435f, 0.624f, 0.847f, 1.0f };
const Color kAmberEdge { 0.659f, 0.416f, 0.000f, 1.0f };
const Color kBlueEdge  { 0.184f, 0.373f, 0.620f, 1.0f };
const Color kWhite     { 1.0f, 1.0f, 1.0f, 1.0f };

constexpr float kMargin = 16.0f;
constexpr float kPanelW = 400.0f;
constexpr float kPad    = 20.0f;
constexpr float kRowH   = 18.0f;
constexpr float kGroupGap = 9.0f;

// Fixed space at the bottom for the provenance note. The table scrolls under
// it instead of running into it on short windows.
constexpr float kFooterH = 44.0f;
// Row 0's ascenders sit above its baseline; the clip starts this far above
// rowsTop so the first row is complete, not shaved.
constexpr float kRowsClipPad = 14.0f;

struct RowView {
    float top = 0.0f;      // baseline of row 0, unscrolled
    float bottom = 0.0f;   // clip limit, above the source footer
};

float rows_content_height() {
    return float(ind::Count) * kRowH + 3.0f * kGroupGap;
}

RowView row_view(const Rect& p, bool compare) {
    // The comparison header uses two 19 px country names; the single view
    // needs the name, meta line and area line. These offsets are the row
    // start used by each draw function.
    const float top = p.y + (compare ? 151.0f : 170.0f);
    return { top, p.y + p.h - kFooterH };
}

Canvas::ClipState clip_rows(Canvas& canvas, const Rect& p, const RowView& rv) {
    const Canvas::ClipState saved = canvas.saveClip();
    canvas.setClip(p.x + 2.0f, rv.top - kRowsClipPad,
                   p.w - 4.0f, rv.bottom - (rv.top - kRowsClipPad));
    return saved;
}

void text(Canvas& c, const std::string& s, float x, float baseline,
          float size, Color colour) {
    if (!s.empty()) TextCanvas::of(c).text(s, x, baseline, size, colour);
}

void text_right(Canvas& c, const std::string& s, float right, float baseline,
                float size, Color colour) {
    if (!s.empty()) TextCanvas::of(c).text(s, right - TextCanvas::of(c).textWidth(s, size), baseline, size, colour);
}

std::string fit_text(Canvas& c, const std::string& s, float size, float maxW) {
    if (TextCanvas::of(c).textWidth(s, size) <= maxW) return s;
    std::string t = s;
    while (!t.empty() && TextCanvas::of(c).textWidth(t + "...", size) > maxW) t.pop_back();
    return t + "...";
}

void chip(Canvas& c, float x, float baseline, Color fill) {
    c.rect(x, baseline - 10.0f, 10.0f, 10.0f, fill, 2.0f);
}

void divider(Canvas& c, float x, float y, float w) {
    c.rect(x, y, w, 1.0f, kPanelEdge);
}

std::string meta_line(const Country& c) {
    std::string s = c.iso3;
    if (!c.continent.empty()) s += " · " + c.continent;
    if (!c.subregion.empty()) s += " · " + c.subregion;
    return s;
}

void draw_empty(Canvas& canvas, const UiDraw& ui, const Rect& p) {
    const float x = p.x + kPad;
    float y = p.y + 56.0f;
    text(canvas, "Equal Earth Atlas", x, y, 24.0f, kInk);
    y += 30.0f;
    text(canvas, "Click a country to inspect it.", x, y, 13.0f, kDim);
    y += 19.0f;
    text(canvas, "Ctrl+click a second country to compare.", x, y, 13.0f, kDim);

    y += 42.0f;
    divider(canvas, x, y, p.w - 2 * kPad);
    y += 26.0f;

    const std::size_t n = ui.world ? ui.world->countries.size() : 0;
    text(canvas, std::to_string(n) + " countries · " +
         std::to_string(ui.data ? ui.data->indicators.size() : 0) + " indicators",
         x, y, 13.0f, kInk);
    y += 20.0f;
    if (ui.data && !ui.data->lastUpdated.empty()) {
        text(canvas, "World Bank, latest available", x, y, 12.0f, kDim);
        y += 17.0f;
        text(canvas, "API lastupdated " + ui.data->lastUpdated, x, y, 12.0f, kDim);
    }

    // Footer note.
    text(canvas, "Equal Earth projection · Natural Earth 110m",
         x, p.y + p.h - 18.0f, 10.0f, kDim);
}

void draw_single(Canvas& canvas, const UiDraw& ui, const Rect& p, int index,
                 float scroll) {
    const Country& c = ui.world->countries[std::size_t(index)];
    const float x = p.x + kPad;
    const float contentW = p.w - 2 * kPad;
    const float right = x + contentW;

    float y = p.y + 30.0f;
    text(canvas, "COUNTRY", x, y, 10.0f, kDim);
    y += 30.0f;
    text(canvas, fit_text(canvas, c.name, 22.0f, contentW), x, y, 22.0f, kInk);
    y += 19.0f;
    text(canvas, fit_text(canvas, meta_line(c), 11.0f, contentW), x, y, 11.0f, kDim);

    y += 19.0f;
    double pop = 0.0, land = c.areaKm2;
    if (ui.data) {
        const Value& pv = ui.data->get(index, ind::Population);
        const Value& lv = ui.data->get(index, ind::LandArea);
        if (pv.has()) pop = pv.number;
        if (lv.has()) land = lv.number;
    }
    std::string area = "Area " + format_compact(c.areaKm2) + " km²";
    if (pop > 0.0 && land > 0.0) {
        const double density = pop / land;
        area += " · " + format_fixed(density, density < 10.0 ? 1 : 0) + "/km²";
    }
    text(canvas, area, x, y, 11.0f, kDim);

    y += 18.0f;
    divider(canvas, x, y, contentW);
    y += 22.0f;

    const float valueRight = right - 42.0f;
    text(canvas, "Indicator", x, y, 10.0f, kDim);
    text_right(canvas, "Value", valueRight, y, 10.0f, kDim);
    text_right(canvas, "Year", right, y, 10.0f, kDim);
    y += 16.0f;
    divider(canvas, x, y, contentW);

    const RowView rv = row_view(p, false);
    const Canvas::ClipState saved = clip_rows(canvas, p, rv);
    float rowY = rv.top - scroll;
    int row = 0;
    for (int j = 0; j < ind::Count; ++j) {
        if (row % 2 == 1)
            canvas.rect(x - 6.0f, rowY - 12.5f, contentW + 12.0f, 17.0f, kAltRow, 2.0f);

        text(canvas, ui.data->indicators[std::size_t(j)].label, x, rowY, 12.0f, kInk);

        const Value& v = ui.data->get(index, j);
        if (v.has()) {
            std::string s = format_value(ui.data->indicators[std::size_t(j)], v.number);
            if (v.source == ValueSource::NEEstimate) s += "*";
            text_right(canvas, s, valueRight, rowY, 12.0f, kInk);
            std::string yr = format_year(v.year);
            if (v.source == ValueSource::NEEstimate) yr += "*";
            text_right(canvas, yr, right, rowY, 11.0f, kDim);
        } else {
            text_right(canvas, kMissing, valueRight, rowY, 12.0f, kDim);
        }

        rowY += kRowH;
        ++row;
        if (j == ind::UrbanPopulation || j == ind::Gini || j == ind::Pm25)
            rowY += kGroupGap;
    }
    canvas.restoreClip(saved);
}

void draw_compare(Canvas& canvas, const UiDraw& ui, const Rect& p,
                  int a, int b, float scroll) {
    const Country& ca = ui.world->countries[std::size_t(a)];
    const Country& cb = ui.world->countries[std::size_t(b)];
    const float x = p.x + kPad;
    const float contentW = p.w - 2 * kPad;
    const float right = x + contentW;
    const float colA = x + 216.0f;
    const float colB = x + 288.0f;
    const float colD = right;

    float y = p.y + 28.0f;
    text(canvas, "COMPARING COUNTRIES", x, y, 10.0f, kDim);

    y += 30.0f;
    chip(canvas, x, y, kAmber);
    text(canvas, fit_text(canvas, ca.name, 19.0f, contentW - 20.0f),
         x + 18.0f, y, 19.0f, kInk);

    y += 27.0f;
    chip(canvas, x, y, kBlue);
    text(canvas, fit_text(canvas, cb.name, 19.0f, contentW - 20.0f),
         x + 18.0f, y, 19.0f, kInk);

    y += 16.0f;
    divider(canvas, x, y, contentW);
    y += 20.0f;

    text(canvas, "Indicator", x, y, 10.0f, kDim);
    text_right(canvas, ca.iso3, colA, y, 10.0f, kAmberEdge);
    text_right(canvas, cb.iso3, colB, y, 10.0f, kBlueEdge);
    text_right(canvas, "delta", colD, y, 10.0f, kDim);
    y += 14.0f;
    divider(canvas, x, y, contentW);

    const RowView rv = row_view(p, true);
    const Canvas::ClipState saved = clip_rows(canvas, p, rv);
    float rowY = rv.top - scroll;
    int row = 0;
    for (int j = 0; j < ind::Count; ++j) {
        if (row % 2 == 1)
            canvas.rect(x - 6.0f, rowY - 12.5f, contentW + 12.0f, 17.0f, kAltRow, 2.0f);

        text(canvas, ui.data->indicators[std::size_t(j)].label, x, rowY, 11.0f, kInk);

        const Value& va = ui.data->get(a, j);
        const Value& vb = ui.data->get(b, j);
        const IndicatorDef& def = ui.data->indicators[std::size_t(j)];

        if (va.has()) {
            std::string s = format_value(def, va.number);
            if (va.source == ValueSource::NEEstimate) s += "*";
            text_right(canvas, s, colA, rowY, 11.0f, kInk);
        } else {
            text_right(canvas, kMissing, colA, rowY, 11.0f, kDim);
        }
        if (vb.has()) {
            std::string s = format_value(def, vb.number);
            if (vb.source == ValueSource::NEEstimate) s += "*";
            text_right(canvas, s, colB, rowY, 11.0f, kInk);
        } else {
            text_right(canvas, kMissing, colB, rowY, 11.0f, kDim);
        }
        if (va.has() && vb.has()) {
            text_right(canvas, format_delta(def, vb.number - va.number),
                       colD, rowY, 11.0f, kDim);
        } else {
            text_right(canvas, kMissing, colD, rowY, 11.0f, kDim);
        }

        rowY += kRowH;
        ++row;
        if (j == ind::UrbanPopulation || j == ind::Gini || j == ind::Pm25)
            rowY += kGroupGap;
    }
    canvas.restoreClip(saved);
}

void draw_tooltip(Canvas& canvas, const UiDraw& ui, uint32_t width, uint32_t height) {
    if (!ui.showTooltip || ui.hover < 0) return;
    if (point_in_panel(ui.mouseX, ui.mouseY, width, height)) return;
    if (ui.hover == ui.a || ui.hover == ui.b) return;

    const std::string& name = ui.world->countries[std::size_t(ui.hover)].name;
    const float size = 13.0f;
    const float w = TextCanvas::of(canvas).textWidth(name, size) + 22.0f;
    const float h = 28.0f;
    // Keep the tooltip over the map: it must not cover the data panel.
    const float rightLimit = panel_rect(width, height).x - 8.0f;
    float x = ui.mouseX + 16.0f;
    float y = ui.mouseY + 18.0f;
    if (x + w > rightLimit) x = ui.mouseX - w - 12.0f;
    if (y + h > float(height) - 8.0f) y = ui.mouseY - h - 12.0f;
    x = std::clamp(x, 8.0f, std::max(8.0f, rightLimit - w));
    y = std::max(8.0f, y);

    canvas.rect(x, y, w, h, Color{0.09f, 0.10f, 0.11f, 0.96f}, 7.0f);
    text(canvas, name, x + 11.0f, y + 19.0f, size, kWhite);
}

void draw_scrollbar(Canvas& canvas, const PanelMetrics& m, float scroll) {
    if (m.maxScroll <= 0.0f) return;
    const float trackH = m.rowsBottom - m.rowsTop;
    if (trackH <= 0.0f) return;
    const float thumbH = std::min(trackH,
        std::max(28.0f, trackH * trackH / m.contentHeight));
    const float thumbY = m.rowsTop +
        (trackH - thumbH) * std::clamp(scroll / m.maxScroll, 0.0f, 1.0f);
    const float x = m.panel.x + m.panel.w - 8.0f;
    canvas.rect(x, m.rowsTop, 3.0f, trackH, kAltRow, 1.5f);
    canvas.rect(x, thumbY, 3.0f, thumbH, kDim, 1.5f);
}

}  // namespace

Rect panel_rect(uint32_t width, uint32_t height) {
    const float w = std::min(kPanelW, float(width) - 2.0f * kMargin);
    return Rect{ float(width) - kMargin - w, kMargin, w,
                 float(height) - 2.0f * kMargin };
}

bool point_in_panel(float x, float y, uint32_t width, uint32_t height) {
    return panel_rect(width, height).contains(x, y);
}

PanelMetrics panel_metrics(uint32_t width, uint32_t height, bool compare) {
    PanelMetrics m;
    m.panel = panel_rect(width, height);
    const RowView rv = row_view(m.panel, compare);
    m.rowsTop = rv.top;
    m.rowsBottom = rv.bottom;
    m.contentHeight = rows_content_height();
    m.maxScroll = std::max(0.0f, m.contentHeight - (rv.bottom - rv.top));
    return m;
}

float clamp_panel_scroll(float scroll, uint32_t width, uint32_t height,
                         bool compare) {
    return std::clamp(scroll, 0.0f,
                      panel_metrics(width, height, compare).maxScroll);
}

float panel_scroll_step() {
    return 3.0f * kRowH;
}

void draw_ui(Canvas& canvas, const UiDraw& ui, uint32_t width, uint32_t height) {
    if (!ui.world || !ui.data) return;

    const Rect p = panel_rect(width, height);
    canvas.rect(p.x, p.y, p.w, p.h, kPanelBg, 14.0f);
    canvas.rectOutline(p.x, p.y, p.w, p.h, kPanelEdge, 14.0f, 1.0f);

    const bool compare = ui.b >= 0;
    const PanelMetrics m = panel_metrics(width, height, compare);
    const float scroll = std::clamp(ui.scroll, 0.0f, m.maxScroll);

    if (ui.a < 0) {
        draw_empty(canvas, ui, p);
    } else if (compare) {
        draw_compare(canvas, ui, p, ui.a, ui.b, scroll);
        draw_scrollbar(canvas, m, scroll);
    } else {
        draw_single(canvas, ui, p, ui.a, scroll);
        draw_scrollbar(canvas, m, scroll);
    }

    // Source note only when a selected country actually uses an NE value.
    bool usesNe = false;
    for (int idx : {ui.a, ui.b}) {
        if (idx < 0) continue;
        for (int j = 0; j < ind::Count; ++j)
            if (ui.data->get(idx, j).source == ValueSource::NEEstimate) usesNe = true;
    }
    if (ui.a >= 0) {
        const float sourceY = usesNe ? p.y + p.h - 32.0f : p.y + p.h - 18.0f;
        text(canvas, "World Bank · latest available · " + ui.data->snapshotDate,
             p.x + kPad, sourceY, 10.0f, kDim);
        if (usesNe)
            text(canvas, "* Natural Earth estimate", p.x + kPad,
                 p.y + p.h - 18.0f, 10.0f, kDim);
    }

    draw_tooltip(canvas, ui, width, height);
}
