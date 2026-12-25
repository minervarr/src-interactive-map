#pragma once
// The 29 World Bank indicators, in display order. One table used by the
// loader, the panel and the probes; no per-indicator conditionals elsewhere.

#include <cstddef>

enum class Unit {
    Count,          // people, US$, km² -> compact (1.4M)
    Percent,        // %
    Years,          // life expectancy
    PerWoman,       // fertility
    PerThousand,    // birth/death/infant mortality
    TonnesPerCapita,
    Micrograms,     // PM2.5
    Index,          // Gini 0-100
};

struct IndicatorDef {
    const char* code;       // World Bank indicator id
    const char* label;      // row label, unit in parentheses where useful
    Unit unit;
    int decimals;           // fixed decimals; ignored for compact units
};

namespace ind {
constexpr int Population       = 0;
constexpr int PopulationGrowth = 1;
constexpr int Population0to14  = 2;
constexpr int Population65plus = 3;
constexpr int FemalePopulation = 4;
constexpr int LifeExpectancy   = 5;
constexpr int Fertility        = 6;
constexpr int BirthRate        = 7;
constexpr int DeathRate        = 8;
constexpr int InfantMortality  = 9;
constexpr int UrbanPopulation  = 10;
constexpr int Gdp              = 11;
constexpr int GdpPerCapita     = 12;
constexpr int GdpPpp           = 13;
constexpr int GdpPerCapitaPpp  = 14;
constexpr int GovernmentDebt   = 15;
constexpr int Fdi              = 16;
constexpr int Unemployment     = 17;
constexpr int LabourForce      = 18;
constexpr int Gini             = 19;
constexpr int LandArea         = 20;
constexpr int SurfaceArea      = 21;
constexpr int Co2PerCapita     = 22;
constexpr int Electricity      = 23;
constexpr int InternetUsers    = 24;
constexpr int Pm25             = 25;
constexpr int MilitarySpend    = 26;
constexpr int HealthSpend      = 27;
constexpr int EducationSpend   = 28;
constexpr int Count            = 29;
}  // namespace ind

const IndicatorDef* indicator_table();
int indicator_count();
