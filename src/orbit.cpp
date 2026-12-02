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

dvec3 moonGeocentricEcliptic(double y) {
    const double T = y / 100.0;   // Julian centuries since J2000
    auto deg = [](double d) { d = std::fmod(d, 360.0); return d * U::DEG; };
    const double Lp = deg(218.3164477 + 481267.88123421 * T);
    const double D = deg(297.8501921 + 445267.1114034 * T);
    const double M = deg(357.5291092 + 35999.0502909 * T);
    const double Mp = deg(134.9633964 + 477198.8675055 * T);
    const double F = deg(93.2720950 + 483202.0175233 * T);
    const double E = 1.0 - 0.002516 * T - 0.0000074 * T * T;
    // {D, M, M', F, longitude (1e-6 deg), distance (m)} (Meeus table 47.A, largest terms)
    struct LR { int d, m, mp, f; double l, r; };
    static const LR lr[] = {
        {0, 0, 1, 0, 6288774, -20905355}, {2, 0, -1, 0, 1274027, -3699111}, {2, 0, 0, 0, 658314, -2955968},
        {0, 0, 2, 0, 213618, -569925},    {0, 1, 0, 0, -185116, 48888},     {0, 0, 0, 2, -114332, -3149},
        {2, 0, -2, 0, 58793, 246158},     {2, -1, -1, 0, 57066, -152138},   {2, 0, 1, 0, 53322, -170733},
        {2, -1, 0, 0, 45758, -204586},    {0, 1, -1, 0, -40923, -129620},   {1, 0, 0, 0, -34720, 108743},
        {0, 1, 1, 0, -30383, 104755},     {2, 0, 0, -2, 15327, 10321},      {0, 0, 1, 2, -12528, 0},
        {0, 0, 1, -2, 10980, 79661},      {4, 0, -1, 0, 10675, -34782},     {0, 0, 3, 0, 10034, -23210},
        {4, 0, -2, 0, 8548, -21636},      {2, 1, -1, 0, -7888, 24208},      {2, 1, 0, 0, -6766, 30824},
        {1, 0, -1, 0, -5163, -8379},      {1, 1, 0, 0, 4987, -16675},       {2, -1, 1, 0, 4036, -12831},
        {2, 0, 2, 0, 3994, -10445},       {4, 0, 0, 0, 3861, -11650},       {2, 0, -3, 0, 3665, 14403},
    };
    // {D, M, M', F, latitude (1e-6 deg)} (table 47.B, largest terms)
    struct B { int d, m, mp, f; double b; };
    static const B bt[] = {
        {0, 0, 0, 1, 5128122}, {0, 0, 1, 1, 280602}, {0, 0, 1, -1, 277693}, {2, 0, 0, -1, 173237},
        {2, 0, -1, 1, 55413},  {2, 0, -1, -1, 46271}, {2, 0, 0, 1, 32573},  {0, 0, 2, 1, 17198},
        {2, 0, 1, -1, 9266},   {0, 0, 2, -1, 8822},   {2, -1, 0, -1, 8216}, {2, 0, -2, -1, 4324},
    };
    double sl = 0, sr = 0, sb = 0;
    for (const LR& t : lr) {
        double arg = t.d * D + t.m * M + t.mp * Mp + t.f * F;
        double e = t.m == 0 ? 1.0 : (std::abs(t.m) == 1 ? E : E * E);
        sl += t.l * e * std::sin(arg);
        sr += t.r * e * std::cos(arg);
    }
    for (const B& t : bt) {
        double arg = t.d * D + t.m * M + t.mp * Mp + t.f * F;
        double e = t.m == 0 ? 1.0 : (std::abs(t.m) == 1 ? E : E * E);
        sb += t.b * e * std::sin(arg);
    }
    // of-date ecliptic longitude -> J2000 (remove general precession, 1.3970 deg per century)
    double lon = Lp + sl * 1e-6 * U::DEG - 1.3970 * T * U::DEG;
    double lat = sb * 1e-6 * U::DEG;
    double distKm = 385000.56 + sr / 1000.0;
    double r = distKm * U::KM;
    return dvec3(r * std::cos(lat) * std::cos(lon), r * std::cos(lat) * std::sin(lon), r * std::sin(lat));
}
