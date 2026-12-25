#pragma once
// Country geometry and attributes loaded from the pinned Natural Earth
// GeoJSON. Rings stay in lon/lat here; the camera projection happens per frame
// into a parallel screen-space structure (see app.hh).

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

struct Ring {
    // x,y pairs (lon,lat), WITHOUT the repeated closing vertex.
    std::vector<float> lonlat;

    std::size_t points() const { return lonlat.size() / 2; }
};

struct Polygon {
    // rings[0] is the outer ring; the rest are holes wound the other way.
    std::vector<Ring> rings;
};

struct Country {
    std::string name;       // ADMIN
    std::string iso3;       // display key: ISO_A3 -> ISO_A3_EH -> ADM0_A3
    std::string wbKey;      // World Bank join key (KOS -> XKX)
    std::string continent;
    std::string subregion;

    std::vector<Polygon> polygons;

    // Natural Earth estimates, used only where the World Bank has no series.
    long long popEst = 0;
    int       popYear = 0;
    double    gdpMd = 0.0;
    int       gdpYear = 0;

    // Polygon area from the projected rings (× R²). This is the area of the
    // shape NE draws, which includes attached overseas territories.
    double areaKm2 = 0.0;
};

struct World {
    std::vector<Country> countries;

    std::size_t ringCount = 0;
    std::size_t vertexCount = 0;
    std::size_t skippedRings = 0;
    std::size_t antimeridianRings = 0;

    bool loadGeoJSON(std::string_view text, std::string& error);
};

// True when a feature's ISO_A3 is one of the "no code" sentinels.
bool validIso3(std::string_view s);
