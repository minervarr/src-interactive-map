#pragma once
// World Bank snapshot joined onto the Natural Earth countries.

#include "indicators.hh"
#include "world.hh"

#include <cstdint>
#include <string>
#include <vector>

class AssetReader;

enum class ValueSource : uint8_t { None, WorldBank, NEEstimate };

struct Value {
    double number = 0.0;
    int year = 0;
    ValueSource source = ValueSource::None;

    bool has() const { return source != ValueSource::None; }
};

struct DataSet {
    std::vector<IndicatorDef> indicators;
    // values[country][indicator]
    std::vector<std::vector<Value>> values;

    std::vector<int> coverage;      // World Bank values per indicator
    int neFallbacks = 0;            // individual NE values substituted
    int neCountries = 0;            // countries with at least one NE value
    std::string lastUpdated;        // World Bank API lastupdated
    std::string snapshotDate = "2026-11-20";

    bool load(AssetReader& assets, const World& world, std::string& error);

    const Value& get(int country, int indicator) const {
        return values[std::size_t(country)][std::size_t(indicator)];
    }
};
