#include "app.hh"

#include "geo.hh"

#include <algorithm>
#include <cmath>

namespace {
// Overlay layout constants, repeated from canvas.cc. They are part of the
// curve-record ABI the tiler reads, not private canvas state.
constexpr int kCurveFloats = 20;
constexpr int kBBoxMinX = 14, kBBoxMinY = 15, kBBoxMaxX = 16, kBBoxMaxY = 17;
constexpr int kTileSize = 16;
constexpr uint32_t kMaxWindingPerTile = 1024;
constexpr uint32_t kMaxSdfPerTile = 256;
}  // namespace

View fit_view(uint32_t width, uint32_t height, float marginPx) {
    const float spanX = float(2.0 * geo::kMaxX);
    const float spanY = float(2.0 * geo::kMaxY);
    const float availW = std::max(1.0f, float(width) - 2.0f * marginPx);
    const float availH = std::max(1.0f, float(height) - 2.0f * marginPx);
    const float scale = std::min(availW / spanX, availH / spanY);
    View v;
    v.scale = scale;
    v.ox = float(width) * 0.5f;
    v.oy = float(height) * 0.5f;
    return v;
}

View svg_calibrated_view() {
    return View{206.4f, 611.85f, 409.15f};
}

void project_world(const World& world, const View& view, ScreenWorld& out) {
    out.countries.resize(world.countries.size());
    for (std::size_t ci = 0; ci < world.countries.size(); ++ci) {
        const Country& c = world.countries[ci];
        ScreenCountry& sc = out.countries[ci];
        sc.rings.clear();
        sc.rings.reserve(c.polygons.size() * 2);
        float cMinX = 1e30f, cMinY = 1e30f, cMaxX = -1e30f, cMaxY = -1e30f;
        for (const Polygon& p : c.polygons) {
            for (const Ring& r : p.rings) {
                ScreenRing sr;
                const std::size_t n = r.points();
                sr.xy.resize(n * 2);
                float minX = 1e30f, minY = 1e30f, maxX = -1e30f, maxY = -1e30f;
                for (std::size_t i = 0; i < n; ++i) {
                    double x = 0.0, y = 0.0;
                    geo::project(r.lonlat[2 * i], r.lonlat[2 * i + 1], x, y);
                    const float sx = view.sx(x);
                    const float sy = view.sy(y);
                    sr.xy[2 * i] = sx;
                    sr.xy[2 * i + 1] = sy;
                    minX = std::min(minX, sx); maxX = std::max(maxX, sx);
                    minY = std::min(minY, sy); maxY = std::max(maxY, sy);
                }
                sr.minX = minX; sr.minY = minY; sr.maxX = maxX; sr.maxY = maxY;
                cMinX = std::min(cMinX, minX); cMaxX = std::max(cMaxX, maxX);
                cMinY = std::min(cMinY, minY); cMaxY = std::max(cMaxY, maxY);
                sc.rings.push_back(std::move(sr));
            }
        }
        sc.minX = cMinX; sc.minY = cMinY; sc.maxX = cMaxX; sc.maxY = cMaxY;
    }
}

int country_at(const ScreenWorld& world, float x, float y) {
    for (int i = int(world.countries.size()) - 1; i >= 0; --i) {
        const ScreenCountry& c = world.countries[std::size_t(i)];
        if (x < c.minX || x > c.maxX || y < c.minY || y > c.maxY) continue;

        // Exactly coverage.slang's rule: a crossing is counted when the edge
        // spans the scanline (half-open in y) and lies strictly to the right.
        int winding = 0;
        for (const ScreenRing& r : c.rings) {
            const std::size_t n = r.xy.size() / 2;
            for (std::size_t k = 0; k < n; ++k) {
                const std::size_t j = (k + 1) % n;
                const float x0 = r.xy[2 * k], y0 = r.xy[2 * k + 1];
                const float x1 = r.xy[2 * j], y1 = r.xy[2 * j + 1];
                const bool a = y0 > y, b = y1 > y;
                if (a == b) continue;
                const float t = (y - y0) / (y1 - y0);
                const float xi = x0 + t * (x1 - x0);
                if (xi > x) winding += (y1 > y0) ? 1 : -1;
            }
        }
        if (winding != 0) return i;
    }
    return -1;
}

void Camera::set_window(uint32_t w, uint32_t h) {
    width = w; height = h;
    // The data panel always occupies the right ~416 px, so fit the map into
    // the space that stays visible instead of centring it under the panel.
    const float panelZone = 432.0f;
    areaW = (float(w) > panelZone + 320.0f) ? uint32_t(float(w) - panelZone) : w;
    areaH = h;
    base = fit_view(areaW, h);
    clamp_pan();
}

View Camera::view() const {
    View v = base;
    v.scale = base.scale * zoom;
    v.ox = base.ox + panX;
    v.oy = base.oy + panY;
    return v;
}

void Camera::clamp_pan() {
    if (areaW == 0 || areaH == 0) { panX = panY = 0.0f; return; }
    if (zoom <= 1.0001f) { panX = panY = 0.0f; return; }

    const float spanX = float(2.0 * geo::kMaxX) * base.scale * zoom;
    const float spanY = float(2.0 * geo::kMaxY) * base.scale * zoom;
    // Allowed travel is the difference between the map and the visible area:
    // when the map is larger it must keep covering the area; when it is
    // smaller it may move within its margins. That is what keeps a cursor-
    // anchored zoom exact instead of silently recentring on the short axis.
    const float limX = std::fabs(spanX - float(areaW)) * 0.5f;
    const float limY = std::fabs(spanY - float(areaH)) * 0.5f;
    panX = std::clamp(panX, -limX, limX);
    panY = std::clamp(panY, -limY, limY);
}

void Camera::zoom_at(float factor, float mx, float my) {
    if (width == 0 || height == 0) return;
    const View before = view();
    const double px = (mx - before.ox) / before.scale;
    const double py = (before.oy - my) / before.scale;

    zoom = std::clamp(zoom * factor, 1.0f, 40.0f);

    // Keep the projected point under the cursor fixed.
    panX = mx - base.scale * zoom * float(px) - base.ox;
    panY = my + base.scale * zoom * float(py) - base.oy;
    clamp_pan();
}

void Camera::pan_by(float dx, float dy) {
    panX += dx;
    panY += dy;
    clamp_pan();
}

void Camera::reset() {
    zoom = 1.0f;
    panX = panY = 0.0f;
}

namespace {

// One country = one fillPolygons() call. Every call is its own winding group
// in the framework, so a hole ring (South Africa around Lesotho) only stays
// empty when it is a contour of the same call as its outer ring.
void fill_country(Canvas& canvas, const ScreenCountry& c, Color fill,
                  std::vector<float>& xy, std::vector<int>& lens) {
    xy.clear();
    lens.clear();
    for (const ScreenRing& r : c.rings) {
        if (r.xy.size() < 6) continue;
        xy.insert(xy.end(), r.xy.begin(), r.xy.end());
        lens.push_back(int(r.xy.size() / 2));
    }
    if (!lens.empty())
        canvas.fillPolygons(xy.data(), lens.data(), int(lens.size()), fill);
}

}  // namespace

void draw_fills(Canvas& canvas, const ScreenWorld& world, Color fill) {
    draw_fills_select(canvas, world, -1, -1, fill, fill, fill);
}

void draw_fills_select(Canvas& canvas, const ScreenWorld& world,
                       int a, int b, Color base, Color fillA, Color fillB) {
    std::vector<float> xy;
    std::vector<int> lens;
    for (std::size_t i = 0; i < world.countries.size(); ++i) {
        const Color fill = (int(i) == a) ? fillA
                         : (int(i) == b) ? fillB
                         : base;
        fill_country(canvas, world.countries[i], fill, xy, lens);
    }
}

void draw_borders(Canvas& canvas, const ScreenWorld& world,
                  float thickness, Color ink) {
    std::vector<float> closed;
    for (const ScreenCountry& c : world.countries) {
        for (const ScreenRing& r : c.rings) {
            if (r.xy.size() < 6) continue;
            closed.assign(r.xy.begin(), r.xy.end());
            closed.push_back(r.xy[0]);
            closed.push_back(r.xy[1]);
            canvas.polyline(closed.data(), int(closed.size() / 2), thickness, ink);
        }
    }
}

void stroke_country(Canvas& canvas, const ScreenCountry& country,
                    float thickness, Color colour) {
    std::vector<float> closed;
    for (const ScreenRing& r : country.rings) {
        if (r.xy.size() < 6) continue;
        closed.assign(r.xy.begin(), r.xy.end());
        closed.push_back(r.xy[0]);
        closed.push_back(r.xy[1]);
        canvas.polyline(closed.data(), int(closed.size() / 2), thickness, colour);
    }
}

TilePressure tile_pressure(const std::vector<float>& curves,
                           uint32_t width, uint32_t height) {
    TilePressure out;
    const uint32_t tileCountX = (width + kTileSize - 1) / kTileSize;
    const uint32_t tileCountY = (height + kTileSize - 1) / kTileSize;
    out.totalTiles = tileCountX * tileCountY;
    if (out.totalTiles == 0) return out;

    std::vector<uint32_t> counts(out.totalTiles, 0);
    std::vector<uint32_t> sdf(out.totalTiles, 0);
    for (std::size_t r = 0; r + kCurveFloats <= curves.size(); r += kCurveFloats) {
        const int type = int(curves[r]);
        const float minX = curves[r + kBBoxMinX];
        const float minY = curves[r + kBBoxMinY];
        const float maxY = curves[r + kBBoxMaxY];
        const float maxX = curves[r + kBBoxMaxX];
        if (maxX < 0.0f || maxY < 0.0f || minY > float(height - 1)) continue;

        const int ty0 = int(std::max(0.0f, minY)) / kTileSize;
        const int ty1 = int(std::min(float(height - 1), maxY)) / kTileSize;

        if (type >= 4 && type <= 6) {
            ++out.windingRecords;
            const uint32_t tileMaxX =
                uint32_t(std::min(float(width - 1), maxX)) / kTileSize;
            for (int ty = ty0; ty <= ty1; ++ty) {
                uint32_t& n = counts[std::size_t(ty) * tileCountX + tileMaxX];
                ++n;
            }
        } else {
            // tiling.slang registers SDF primitives in every overlapping tile.
            ++out.sdfRecords;
            const uint32_t tx0 =
                uint32_t(std::max(0.0f, minX)) / kTileSize;
            const uint32_t tx1 =
                uint32_t(std::min(float(width - 1), maxX)) / kTileSize;
            for (int ty = ty0; ty <= ty1; ++ty)
                for (uint32_t tx = tx0; tx <= tx1; ++tx)
                    ++sdf[std::size_t(ty) * tileCountX + tx];
        }
    }

    for (std::size_t i = 0; i < counts.size(); ++i) {
        out.maxCurves = std::max(out.maxCurves, counts[i]);
        if (counts[i] > kMaxWindingPerTile) ++out.overLimitTiles;
        out.maxSdf = std::max(out.maxSdf, sdf[i]);
        if (sdf[i] > kMaxSdfPerTile) ++out.overLimitSdfTiles;
    }
    return out;
}
