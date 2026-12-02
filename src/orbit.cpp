#include "orbit.h"

namespace frames {
const dmat3& equatorialToGalactic() {
    // ICRS -> Galactic rotation (Hipparcos). glm is column-major: build from rows then transpose.
    static const dmat3 m = glm::transpose(dmat3(
        -0.0548755604162154, -0.8734370902348850, -0.4838350155487132,
         0.4941094278755837, -0.4448296299600112,  0.7469822444972189,
        -0.8676661490190047, -0.1980763734312015,  0.4559837761750669));
    return m;
}
dmat3 eclipticToGalactic() {
    const double eps = 23.4392911 * U::DEG;
    double c = std::cos(eps), s = std::sin(eps);
    dmat3 eclToEq(1, 0, 0, 0, c, s, 0, -s, c);   // rotation about x by +eps (column-major)
    return equatorialToGalactic() * eclToEq;
}
dvec3 radecToUnit(double ra, double dec) {
    return dvec3(std::cos(dec) * std::cos(ra), std::cos(dec) * std::sin(ra), std::sin(dec));
}
double parseSexagesimal(const std::string& str, bool hours) {
    if (str.empty()) return 0;
    double sign = 1, parts[3] = {0, 0, 0};
    int n = 0;
    std::string cur;
    for (char c : str) {
        if (c == '-') { sign = -1; continue; }
        if (c == '+') continue;
        if (c == ':' || c == ' ') { if (!cur.empty() && n < 3) parts[n++] = std::atof(cur.c_str()); cur.clear(); continue; }
        cur += c;
    }
    if (!cur.empty() && n < 3) parts[n++] = std::atof(cur.c_str());
    double v = parts[0] + parts[1] / 60.0 + parts[2] / 3600.0;
    return sign * v * (hours ? 15.0 : 1.0) * U::DEG;
}
}  // namespace frames

double solveKepler(double M, double e) {
    M = std::fmod(M, 2 * U::PI);
    if (M < 0) M += 2 * U::PI;
    double E = e < 0.8 ? M : U::PI;
    for (int i = 0; i < 12; ++i) {
        double d = (E - e * std::sin(E) - M) / (1 - e * std::cos(E));
        E -= d;
        if (std::abs(d) < 1e-12) break;
    }
    return E;
}

dmat3 Orbit::makeBasis(double i, double node, double w, const dmat3& ref) {
    // Standard perifocal -> reference rotation Rz(node) Rx(i) Rz(w)
    auto Rz = [](double a) { double c = std::cos(a), s = std::sin(a); return dmat3(c, s, 0, -s, c, 0, 0, 0, 1); };
    auto Rx = [](double a) { double c = std::cos(a), s = std::sin(a); return dmat3(1, 0, 0, 0, c, s, 0, -s, c); };
    return ref * Rz(node) * Rx(i) * Rz(w);
}

dvec3 Orbit::pointAtTrueAnomaly(double nu) const {
    double r = a * (1 - e * e) / (1 + e * std::cos(nu));
    return basis * dvec3(r * std::cos(nu), r * std::sin(nu), 0);
}

dvec3 Orbit::positionAt(double t) const {
    double orbits = t / period;
    double frac = orbits - std::floor(orbits);
    double M = M0 + 2 * U::PI * frac;
    double E = solveKepler(M, e);
    double x = a * (std::cos(E) - e), y = a * std::sqrt(1 - e * e) * std::sin(E);
    return basis * dvec3(x, y, 0);
}
