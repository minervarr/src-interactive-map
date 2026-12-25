#pragma once
// Equal Earth forward projection (Šavrič, Patterson & Jenny, 2018).
//
// Input degrees, output unit-sphere map coordinates. The projection is
// equal-area: the Jacobian is exactly cos φ, which is why an area computed by
// the shoelace formula on projected rings, times R², is the true area.

#include <cmath>

namespace geo {

constexpr double kPi = 3.14159265358979323846;
constexpr double kA1 = 1.340264;
constexpr double kA2 = -0.081106;
constexpr double kA3 = 0.000893;
constexpr double kA4 = 0.003796;

// Exact world extent of the projection. The poles are flat edges, not points:
// at lat ±90 the edge runs from x = -kPoleX to +kPoleX.
constexpr double kMaxX  = 2.706630;
constexpr double kMaxY  = 1.317363;
constexpr double kPoleX = 1.603589;

constexpr double kEarthRadiusKm = 6371.0088;

inline void project(double lonDeg, double latDeg, double& x, double& y) {
    const double lam = lonDeg * (kPi / 180.0);
    const double phi = latDeg * (kPi / 180.0);
    const double theta = std::asin(std::sqrt(3.0) * 0.5 * std::sin(phi));
    const double t = theta * theta;
    const double h  = kA1 + kA2 * t + kA3 * t * t * t + kA4 * t * t * t * t;
    const double hp = kA1 + 3.0 * kA2 * t + 7.0 * kA3 * t * t * t
                    + 9.0 * kA4 * t * t * t * t;
    x = 2.0 * std::sqrt(3.0) * lam * std::cos(theta) / (3.0 * hp);
    y = theta * h;
}

}  // namespace geo
