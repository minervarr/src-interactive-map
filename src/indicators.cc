#include "indicators.hh"

namespace {

constexpr IndicatorDef kIndicators[] = {
    // People
    { "SP.POP.TOTL",          "Population",                    Unit::Count,          -1 },
    { "SP.POP.GROW",          "Population growth (%/yr)",      Unit::Percent,         1 },
    { "SP.POP.0014.TO.ZS",    "Population 0-14 (%)",           Unit::Percent,         1 },
    { "SP.POP.65UP.TO.ZS",    "Population 65+ (%)",            Unit::Percent,         1 },
    { "SP.POP.TOTL.FE.ZS",    "Female population (%)",         Unit::Percent,         1 },
    { "SP.DYN.LE00.IN",       "Life expectancy (years)",       Unit::Years,           1 },
    { "SP.DYN.TFRT.IN",       "Fertility (births/woman)",      Unit::PerWoman,        2 },
    { "SP.DYN.CBRT.IN",       "Birth rate (/1,000)",           Unit::PerThousand,     1 },
    { "SP.DYN.CDRT.IN",       "Death rate (/1,000)",           Unit::PerThousand,     1 },
    { "SP.DYN.IMRT.IN",       "Infant mortality (/1,000)",     Unit::PerThousand,     1 },
    { "SP.URB.TOTL.IN.ZS",    "Urban population (%)",          Unit::Percent,         1 },
    // Economy
    { "NY.GDP.MKTP.CD",       "GDP (US$)",                     Unit::Count,          -1 },
    { "NY.GDP.PCAP.CD",       "GDP per capita (US$)",          Unit::Count,          -1 },
    { "NY.GDP.MKTP.PP.CD",    "GDP PPP (int'l $)",             Unit::Count,          -1 },
    { "NY.GDP.PCAP.PP.CD",    "GDP per capita PPP (int'l $)",  Unit::Count,          -1 },
    { "GC.DOD.TOTL.GD.ZS",    "Government debt (% GDP)",       Unit::Percent,         1 },
    { "BX.KLT.DINV.WD.GD.ZS", "FDI inflows (% GDP)",           Unit::Percent,         1 },
    { "SL.UEM.TOTL.ZS",       "Unemployment (%)",              Unit::Percent,         1 },
    { "SL.TLF.CACT.ZS",       "Labour participation (%)",      Unit::Percent,         1 },
    { "SI.POV.GINI",          "Gini index (0-100)",            Unit::Index,           1 },
    // Land and energy
    { "AG.LND.TOTL.K2",       "Land area (km²)",               Unit::Count,          -1 },
    { "AG.SRF.TOTL.K2",       "Surface area (km²)",            Unit::Count,          -1 },
    { "EN.GHG.CO2.PC.CE.AR5", "CO2 per capita (t/yr)",         Unit::TonnesPerCapita, 2 },
    { "EG.ELC.ACCS.ZS",       "Electricity access (%)",        Unit::Percent,         1 },
    { "IT.NET.USER.ZS",       "Internet users (%)",            Unit::Percent,         1 },
    { "EN.ATM.PM25.MC.M3",    "PM2.5 exposure (µg/m³)",        Unit::Micrograms,      1 },
    // Society
    { "MS.MIL.XPND.GD.ZS",    "Military spending (% GDP)",     Unit::Percent,         1 },
    { "SH.XPD.CHEX.GD.ZS",    "Health spending (% GDP)",       Unit::Percent,         1 },
    { "SE.XPD.TOTL.GD.ZS",    "Education spending (% GDP)",    Unit::Percent,         1 },
};

static_assert(sizeof(kIndicators) / sizeof(kIndicators[0]) == ind::Count,
              "indicator table and index constants disagree");

}  // namespace

const IndicatorDef* indicator_table() { return kIndicators; }
int indicator_count() { return int(sizeof(kIndicators) / sizeof(kIndicators[0])); }
