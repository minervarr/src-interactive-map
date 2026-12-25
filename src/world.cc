#include "world.hh"

#include "geo.hh"
#include "json.hh"

#include <algorithm>
#include <cmath>
#include <cstdlib>

bool validIso3(std::string_view s) {
    return !s.empty() && s != "-99" && s != "-99.0" && s != "---";
}

namespace {

std::string propString(const json::Value& props, const char* key) {
    const json::Value* v = props.get(key);
    return (v && v->isString()) ? v->string : std::string();
}

bool propNumber(const json::Value& props, const char* key, double& out) {
    const json::Value* v = props.get(key);
    if (!v) return false;
    if (v->isNumber()) { out = v->number; return true; }
    if (v->isString() && !v->string.empty()) {
        char* end = nullptr;
        double d = std::strtod(v->string.c_str(), &end);
        if (end && *end == '\0') { out = d; return true; }
    }
    return false;
}

// Shoelace sum in lon/lat. Positive and negative encode orientation only.
double ringArea2(const Ring& r) {
    const std::size_t n = r.points();
    double s = 0.0;
    for (std::size_t i = 0; i < n; ++i) {
        std::size_t j = (i + 1) % n;
        s += double(r.lonlat[2 * i])     * double(r.lonlat[2 * j + 1])
           - double(r.lonlat[2 * j])     * double(r.lonlat[2 * i + 1]);
    }
    return s;
}

void reverseRing(Ring& r) {
    const std::size_t n = r.points();
    for (std::size_t i = 0; i < n / 2; ++i) {
        std::swap(r.lonlat[2 * i],     r.lonlat[2 * (n - 1 - i)]);
        std::swap(r.lonlat[2 * i + 1], r.lonlat[2 * (n - 1 - i) + 1]);
    }
}

// Projected shoelace area of one ring, in EE units squared.
double projectedRingArea(const Ring& r) {
    const std::size_t n = r.points();
    double s = 0.0;
    double px = 0.0, py = 0.0;
    for (std::size_t i = 0; i < n; ++i) {
        double x = 0.0, y = 0.0;
        geo::project(r.lonlat[2 * i], r.lonlat[2 * i + 1], x, y);
        if (i > 0) s += px * y - x * py;
        px = x; py = y;
    }
    // closing edge
    double x0 = 0.0, y0 = 0.0;
    geo::project(r.lonlat[0], r.lonlat[1], x0, y0);
    s += px * y0 - x0 * py;
    return s * 0.5;
}

bool ringFromJson(const json::Value& v, Ring& out, bool& antimeridian) {
    if (!v.isArray() || v.size() < 3) return false;
    out.lonlat.clear();
    out.lonlat.reserve(v.size() * 2);
    for (const auto& p : v.array) {
        if (!p.isArray() || p.size() < 2) continue;
        const json::Value& lon = p.at(0);
        const json::Value& lat = p.at(1);
        if (!lon.isNumber() || !lat.isNumber()) continue;
        if (!std::isfinite(lon.number) || !std::isfinite(lat.number)) continue;
        out.lonlat.push_back(float(lon.number));
        out.lonlat.push_back(float(lat.number));
    }

    std::size_t n = out.points();
    if (n < 3) return false;

    // GeoJSON repeats the first vertex at the end; the renderer closes rings
    // implicitly, so drop it.
    if (n >= 2) {
        const std::size_t k = (n - 1) * 2;
        if (std::fabs(out.lonlat[0] - out.lonlat[k]) < 1e-6f &&
            std::fabs(out.lonlat[1] - out.lonlat[k + 1]) < 1e-6f) {
            out.lonlat.resize(k);
            n = out.points();
        }
    }
    if (n < 3) return false;

    antimeridian = false;
    for (std::size_t i = 0; i < n; ++i) {
        std::size_t j = (i + 1) % n;
        if (std::fabs(double(out.lonlat[2 * i]) - double(out.lonlat[2 * j])) > 180.0)
            antimeridian = true;
    }
    return true;
}

bool polygonFromJson(const json::Value& v, Polygon& out,
                     std::size_t& skipped, bool& antimeridian) {
    if (!v.isArray() || v.size() == 0) return false;
    out.rings.clear();
    for (std::size_t i = 0; i < v.size(); ++i) {
        Ring r;
        bool am = false;
        if (!ringFromJson(v.at(i), r, am)) {
            if (i == 0) return false;   // no outer ring -> no polygon
            ++skipped;
            continue;
        }
        antimeridian = antimeridian || am;

        // Normalize winding: outer positive, holes negative. The nonzero fill
        // only needs the signs to differ, but making it explicit removes any
        // dependence on the source drawing its holes correctly.
        const double a = ringArea2(r);
        const bool outer = (i == 0);
        if ((outer && a < 0.0) || (!outer && a > 0.0)) reverseRing(r);
        out.rings.push_back(std::move(r));
    }
    return !out.rings.empty();
}

}  // namespace

bool World::loadGeoJSON(std::string_view text, std::string& error) {
    json::Value root;
    if (!json::parse(text, root, error)) return false;
    if (!root.isObject()) { error = "root is not an object"; return false; }

    const json::Value* features = root.get("features");
    if (!features || !features->isArray()) {
        error = "missing features array";
        return false;
    }

    countries.clear();
    countries.reserve(features->size());
    ringCount = vertexCount = skippedRings = antimeridianRings = 0;

    for (const auto& f : features->array) {
        if (!f.isObject()) continue;
        const json::Value* props = f.get("properties");
        const json::Value* geom  = f.get("geometry");
        if (!props || !geom) continue;

        Country c;
        c.name      = propString(*props, "ADMIN");
        c.continent = propString(*props, "CONTINENT");
        c.subregion = propString(*props, "SUBREGION");

        double pop = 0.0, gdp = 0.0, popYear = 0.0, gdpYear = 0.0;
        if (propNumber(*props, "POP_EST", pop))       c.popEst = (long long)std::llround(pop);
        if (propNumber(*props, "POP_YEAR", popYear))  c.popYear = (int)std::lround(popYear);
        if (propNumber(*props, "GDP_MD", gdp))        c.gdpMd = gdp;
        if (propNumber(*props, "GDP_YEAR", gdpYear))  c.gdpYear = (int)std::lround(gdpYear);

        std::string iso = propString(*props, "ISO_A3");
        if (!validIso3(iso)) iso = propString(*props, "ISO_A3_EH");
        if (!validIso3(iso)) iso = propString(*props, "ADM0_A3");
        c.iso3 = iso;
        c.wbKey = (iso == "KOS") ? "XKX" : iso;

        const json::Value* coords = geom->get("coordinates");
        const json::Value* type   = geom->get("type");
        if (!coords || !type || !type->isString()) continue;

        const bool multi = (type->string == "MultiPolygon");
        const bool single = (type->string == "Polygon");
        if (!multi && !single) continue;

        auto addPolygon = [&](const json::Value& pv) {
            Polygon p;
            bool am = false;
            if (!polygonFromJson(pv, p, skippedRings, am)) {
                ++skippedRings;
                return;
            }
            antimeridianRings += am ? 1 : 0;
            double polyArea = 0.0;
            for (const auto& r : p.rings) {
                polyArea += projectedRingArea(r);
                ringCount++;
                vertexCount += r.points();
            }
            c.areaKm2 += std::fabs(polyArea) * geo::kEarthRadiusKm * geo::kEarthRadiusKm;
            c.polygons.push_back(std::move(p));
        };

        if (multi) {
            for (const auto& pv : coords->array) addPolygon(pv);
        } else {
            addPolygon(*coords);
        }

        if (!c.polygons.empty()) countries.push_back(std::move(c));
    }

    if (countries.empty()) { error = "no usable countries"; return false; }
    return true;
}
