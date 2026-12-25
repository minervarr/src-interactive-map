#pragma once
// Number formatting for the panel. One place decides how an indicator looks,
// so a country card and a comparison cell never disagree.

#include "indicators.hh"

#include <string>

constexpr const char* kMissing = "-";

std::string format_fixed(double v, int decimals);
std::string format_compact(double v);          // 1.42M, 8.2B, 340k
std::string format_value(const IndicatorDef& def, double v);
std::string format_delta(const IndicatorDef& def, double delta);
std::string format_year(int year);
