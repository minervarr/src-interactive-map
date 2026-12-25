#include "format.hh"

#include <cmath>
#include <cstdio>

namespace {
std::string signed_prefix(double v) { return v < 0.0 ? "-" : "+"; }

// "-0.0" is not a measurement. Values that round to zero print without a sign.
double clean_zero(double v, int decimals) {
    const double eps = 0.5 * std::pow(10.0, -decimals);
    return std::fabs(v) < eps ? 0.0 : v;
}
}  // namespace

std::string format_fixed(double v, int decimals) {
    char buf[64];
    std::snprintf(buf, sizeof(buf), "%.*f", decimals, v);
    return buf;
}

std::string format_compact(double v) {
    const double a = std::fabs(v);
    const char* suffix = "";
    double s = v;
    if      (a >= 1e12) { s = v / 1e12; suffix = "T"; }
    else if (a >= 1e9)  { s = v / 1e9;  suffix = "B"; }
    else if (a >= 1e6)  { s = v / 1e6;  suffix = "M"; }
    else if (a >= 1e3)  { s = v / 1e3;  suffix = "k"; }

    const double as = std::fabs(s);
    const int decimals = as >= 100.0 ? 0 : as >= 10.0 ? 1 : 2;
    return format_fixed(s, decimals) + suffix;
}

std::string format_value(const IndicatorDef& def, double v) {
    switch (def.unit) {
        case Unit::Count:
            return format_compact(v);
        case Unit::Percent:
        case Unit::Years:
        case Unit::PerThousand:
        case Unit::Micrograms:
        case Unit::Index:
            return format_fixed(clean_zero(v, def.decimals), def.decimals);
        case Unit::PerWoman:
            return format_fixed(v, 2);
        case Unit::TonnesPerCapita:
            return format_fixed(v, def.decimals);
    }
    return format_fixed(v, def.decimals);
}

std::string format_delta(const IndicatorDef& def, double delta) {
    if (def.unit == Unit::Percent) delta = clean_zero(delta, 1);
    if (std::fabs(delta) < 1e-12) return "0";
    switch (def.unit) {
        case Unit::Count:
            return signed_prefix(delta) + format_compact(std::fabs(delta));
        case Unit::Percent:
            return signed_prefix(delta) + format_fixed(std::fabs(delta), 1) + " pp";
        case Unit::PerWoman:
            return signed_prefix(delta) + format_fixed(std::fabs(delta), 2);
        default:
            return signed_prefix(delta) + format_fixed(std::fabs(delta), def.decimals);
    }
}

std::string format_year(int year) {
    if (year <= 0) return std::string(kMissing);
    return std::to_string(year);
}
