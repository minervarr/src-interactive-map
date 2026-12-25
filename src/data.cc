#include "data.hh"

#include "json.hh"
#include "platform.hh"

#include <cstdlib>
#include <string_view>
#include <unordered_map>

namespace {

std::string read_text(AssetReader& assets, const std::string& path, bool& ok) {
    std::vector<uint8_t> bytes;
    ok = assets.read(path.c_str(), bytes) && !bytes.empty();
    if (!ok) return {};
    return std::string(reinterpret_cast<const char*>(bytes.data()), bytes.size());
}

std::string prop_string(const json::Value& v, const char* key) {
    const json::Value* p = v.get(key);
    return (p && p->isString()) ? p->string : std::string();
}

int year_from(const json::Value& row) {
    const json::Value* d = row.get("date");
    if (!d || !d->isString()) return 0;
    return std::atoi(d->string.c_str());
}

}  // namespace

bool DataSet::load(AssetReader& assets, const World& world, std::string& error) {
    indicators.assign(indicator_table(),
                      indicator_table() + indicator_count());
    coverage.assign(indicators.size(), 0);
    neFallbacks = neCountries = 0;

    std::unordered_map<std::string, int> byKey;
    byKey.reserve(world.countries.size() * 2);
    for (std::size_t i = 0; i < world.countries.size(); ++i)
        if (!world.countries[i].wbKey.empty())
            byKey.emplace(world.countries[i].wbKey, int(i));

    values.assign(world.countries.size(),
                  std::vector<Value>(indicators.size()));

    for (std::size_t j = 0; j < indicators.size(); ++j) {
        const IndicatorDef& def = indicators[j];
        const std::string path = std::string("data/wb_") + def.code + ".json";
        bool ok = false;
        const std::string text = read_text(assets, path, ok);
        if (!ok) {
            error = "missing " + path;
            return false;
        }

        json::Value root;
        std::string parseError;
        if (!json::parse(text, root, parseError)) {
            error = path + ": " + parseError;
            return false;
        }
        if (!root.isArray() || root.size() < 2 || !root.at(1).isArray()) {
            error = path + ": unexpected API shape";
            return false;
        }

        const json::Value& meta = root.at(0);
        if (lastUpdated.empty()) lastUpdated = prop_string(meta, "lastupdated");

        for (const auto& row : root.at(1).array) {
            const std::string iso = prop_string(row, "countryiso3code");
            if (iso.empty()) continue;
            auto it = byKey.find(iso);
            if (it == byKey.end()) continue;       // aggregate or absent from 110m

            const json::Value* v = row.get("value");
            if (!v || !v->isNumber()) continue;
            const int year = year_from(row);

            Value& slot = values[std::size_t(it->second)][j];
            if (slot.has() && slot.year >= year) continue;
            slot.number = v->number;
            slot.year = year;
            slot.source = ValueSource::WorldBank;
            ++coverage[j];
        }

        if (coverage[j] == 0) {
            error = path + ": no values joined any country";
            return false;
        }
    }

    // Natural Earth estimates, only where the World Bank has nothing. Used for
    // the seven countries with no WB series at all: population, GDP and the
    // GDP per capita derived from them.
    for (std::size_t i = 0; i < world.countries.size(); ++i) {
        const Country& c = world.countries[i];
        auto& v = values[i];
        bool used = false;

        if (!v[ind::Population].has() && c.popEst > 0) {
            v[ind::Population] = { double(c.popEst), c.popYear,
                                   ValueSource::NEEstimate };
            used = true; ++neFallbacks;
        }
        if (!v[ind::Gdp].has() && c.gdpMd > 0.0) {
            v[ind::Gdp] = { c.gdpMd * 1e6, c.gdpYear, ValueSource::NEEstimate };
            used = true; ++neFallbacks;
        }
        if (!v[ind::GdpPerCapita].has() && c.gdpMd > 0.0 && c.popEst > 0) {
            v[ind::GdpPerCapita] = { c.gdpMd * 1e6 / double(c.popEst),
                                     c.gdpYear, ValueSource::NEEstimate };
            used = true; ++neFallbacks;
        }
        if (used) ++neCountries;
    }

    return true;
}
