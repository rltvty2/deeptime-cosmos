#include "stellar.h"
#include <cstring>

const char* phaseName(Phase p) {
    switch (p) {
    case Phase::Unborn: return "Not yet formed";
    case Phase::Protostar: return "Protostar";
    case Phase::MainSequence: return "Main sequence";
    case Phase::Giant: return "Giant / supergiant";
    case Phase::PlanetaryNebula: return "Planetary nebula nucleus";
    case Phase::WhiteDwarf: return "White dwarf";
    case Phase::Supernova: return "SUPERNOVA";
    case Phase::NeutronStar: return "Neutron star";
    case Phase::BlackHole: return "Black hole";
    case Phase::BlackDwarf: return "Black dwarf";
    }
    return "?";
}

namespace stellar {

double lifeMS(double M) { return 1e10 * std::pow(std::max(M, 0.08), -2.5) + 3e6; }
double giantDuration(double M) { return M < 0.5 ? 0.0 : (M < 8 ? 0.2 : 0.12) * lifeMS(M); }
double totalLife(double M) { return lifeMS(M) + giantDuration(M); }

double zamsL(double M) {
    if (M < 0.43) return 0.23 * std::pow(M, 2.3);
    if (M < 2.0) return std::pow(M, 4.0) * 0.75;
    if (M < 55.0) return 1.4 * std::pow(M, 3.5) * 0.75;
    return 32000.0 * M * 0.75;
}
double zamsR(double M) { return M < 1.0 ? 0.89 * std::pow(M, 0.8) : 0.89 * std::pow(M, 0.57); }
double remnantMass(double M) {
    if (M < 8) return std::min(0.109 * M + 0.394, 1.35);
    if (M < 25) return 1.4;
    return 0.3 * M;
}
double massFromMSLum(double L) {
    double lo = 0.08, hi = 150;
    for (int i = 0; i < 60; ++i) {
        double m = std::sqrt(lo * hi);
        // present-day MS luminosity at ~40% of life
        double l = zamsL(m) * (1 + 0.85 * 0.4);
        (l < L ? lo : hi) = m;
    }
    return std::sqrt(lo * hi);
}

double effectiveBirth(const StarModel& m, double t) {
    if (!m.regen) return m.birth0;
    double P = totalLife(m.mass) * 1.05;
    if (t < m.birth0) return m.birth0;
    double tt = std::min(t, m.tEnd);
    double k = std::floor((tt - m.birth0) / P);
    return m.birth0 + k * P;
}

static double tempFromLR(double L, double R) { return 5778.0 * std::pow(std::max(L, 1e-30) / (R * R), 0.25); }

StarState evolve(const StarModel& m, double t, double flashDur) {
    StarState s;
    const double M = m.mass;
    double birth = effectiveBirth(m, t);
    double age = t - birth;
    s.age = age;
    s.mass = M;
    if (age < 0) { s.phase = Phase::Unborn; return s; }
    const double tms = lifeMS(M), tg = giantDuration(M);
    const double Lz = zamsL(M), Rz = zamsR(M);
    const double Lend = Lz * 1.85, Rend = Rz * 1.4, Tend = tempFromLR(Lend, Rend);
    if (age < std::min(1e6, 0.01 * tms)) {
        s.phase = Phase::Protostar;
        double f = age / std::min(1e6, 0.01 * tms);
        s.R = Rz * (3.0 - 2.0 * f); s.L = Lz * (2.5 - 1.5 * f); s.T = tempFromLR(s.L, s.R) * m.Tscale; s.L *= m.Lscale;
        s.Rmax = s.R; return s;
    }
    if (age < tms) {
        double f = age / tms;
        s.phase = Phase::MainSequence;
        s.L = Lz * (1 + 0.85 * f); s.R = Rz * (1 + 0.4 * f);
        s.T = tempFromLR(s.L, s.R) * m.Tscale; s.L *= m.Lscale;
        s.R = std::sqrt(s.L) * std::pow(5778.0 / s.T, 2.0);
        s.Rmax = s.R; return s;
    }
    const double Mrem = remnantMass(M);
    double Lpeak = M < 8 ? std::min(2700.0 * std::pow(M, 1.3), 6e4) : Lend * 2.5;
    double Tpeak = M < 8 ? 3200.0 : (M < 40 ? 3500.0 : 45000.0);
    auto giantAt = [&](double f2, StarState& g) {
        if (M < 8) {
            g.L = Lend * std::pow(Lpeak / Lend, f2 * f2);
            g.T = mixd(Tend, Tpeak, smoothstepd(0, 0.5, f2));
            g.mass = mixd(M, Mrem, f2 * f2);
        } else {
            g.L = Lend * (1 + 1.5 * f2);
            g.T = mixd(Tend, Tpeak, smoothstepd(0, 0.3, f2));
            g.mass = mixd(M, M * 0.7, f2);
        }
        g.T *= m.Tscale; g.L *= m.Lscale;
        g.R = std::sqrt(g.L) * std::pow(5778.0 / g.T, 2.0);
    };
    if (age < tms + tg) {
        s.phase = Phase::Giant;
        giantAt((age - tms) / tg, s);
        s.Rmax = s.R; return s;
    }
    StarState tip; giantAt(1.0, tip);
    s.Rmax = M < 0.5 ? Rend : tip.R;
    double tau = age - tms - tg;
    if (M < 8) {
        s.mass = Mrem;
        const double pn = 3e4;
        if (tau < pn && M >= 0.5) {
            s.phase = Phase::PlanetaryNebula;
            s.L = Lpeak * 0.6; s.T = mixd(30000, 120000, tau / pn); s.R = std::sqrt(s.L) * std::pow(5778.0 / s.T, 2.0);
            return s;
        }
        double tc = std::max(tau - pn, 1e5);
        s.L = std::min(1e-3 * std::pow(tc / 1e9, -1.4), 5.0);
        s.R = 0.0125 * std::pow(0.6 / Mrem, 1.0 / 3.0);
        s.T = tempFromLR(s.L, s.R);
        s.phase = s.T < 1500 ? Phase::BlackDwarf : Phase::WhiteDwarf;
        return s;
    }
    if (tau < flashDur * 2) {
        s.phase = Phase::Supernova;
        s.L = 5e9 * std::exp(-tau / flashDur); s.T = 15000; s.R = 3000; s.mass = Mrem;
        return s;
    }
    s.mass = Mrem;
    if (M < 25) { s.phase = Phase::NeutronStar; s.L = 2e-5; s.T = 600000; s.R = 1.6e-5; }
    else { s.phase = Phase::BlackHole; s.L = 0; s.T = 0; s.R = 4.24e-6 * Mrem; }
    return s;
}

vec3 blackbody(double T) {
    double t = clampd(T, 1000, 40000) / 100.0;
    double r = t <= 66 ? 1.0 : clampd(1.29293618606 * std::pow(t - 60, -0.1332047592), 0, 1);
    double g = t <= 66 ? clampd(0.390081578769 * std::log(t) - 0.631841443788, 0, 1)
                       : clampd(1.12989086089 * std::pow(t - 60, -0.0755148492), 0, 1);
    double b = t >= 66 ? 1.0 : (t <= 19 ? 0.0 : clampd(0.543206789110 * std::log(t - 10) - 1.19625408914, 0, 1));
    return vec3((float)std::pow(r, 2.2), (float)std::pow(g, 2.2), (float)std::pow(b, 2.2));
}

double tempFromSpectral(const std::string& sp, int* lumClass, bool* wd) {
    // lumClass: 0 = Ia0/Ia, 1 = Iab/Ib, 2 = II, 3 = III, 4 = IV, 5 = V, 6 = VI (subdwarf)
    if (lumClass) *lumClass = 5;
    if (wd) *wd = false;
    if (sp.empty()) return 5778;
    if (sp[0] == 'D') {
        if (wd) *wd = true;
        size_t p = 1; while (p < sp.size() && std::isalpha((unsigned char)sp[p])) ++p;
        double n = p < sp.size() ? std::atof(sp.c_str() + p) : 5;
        return 50400.0 / std::max(n, 0.5);
    }
    static const char* classes = "OBAFGKML";
    const char* c = std::strchr(classes, sp[0] == 'W' ? 'O' : sp[0]);
    if (!c) return 5778;
    int ci = int(c - classes);
    size_t p = 1;
    double sub = 5;
    if (p < sp.size() && (std::isdigit((unsigned char)sp[p]))) {
        sub = std::atof(sp.c_str() + p);
        while (p < sp.size() && (std::isdigit((unsigned char)sp[p]) || sp[p] == '.')) ++p;
    }
    std::string rest = sp.substr(p);
    int lc = 5;
    if (rest.rfind("VI", 0) == 0) lc = 6;
    else if (rest.rfind("IV", 0) == 0) lc = 4;
    else if (rest.rfind("V", 0) == 0) lc = 5;
    else if (rest.rfind("III", 0) == 0) lc = 3;
    else if (rest.rfind("II", 0) == 0) lc = 2;
    else if (rest.rfind("Iab", 0) == 0 || rest.rfind("Ib", 0) == 0) lc = 1;
    else if (rest.rfind("I", 0) == 0) lc = 0;
    if (lumClass) *lumClass = lc;
    // dwarf temperature scale anchors: (class*10 + subclass, T)
    static const double anchors[][2] = {
        {3, 44900}, {5, 41400}, {7, 36500}, {9, 31900}, {10, 30000}, {11, 25400}, {12, 22000}, {13, 18700},
        {15, 15400}, {18, 11900}, {19, 10500}, {20, 9600}, {22, 8900}, {25, 8200}, {27, 7800}, {30, 7200},
        {32, 6900}, {35, 6500}, {38, 6150}, {40, 5940}, {42, 5780}, {45, 5650}, {48, 5400}, {50, 5240},
        {52, 4960}, {55, 4350}, {57, 4050}, {60, 3850}, {61, 3660}, {62, 3560}, {63, 3430}, {64, 3210},
        {65, 3060}, {66, 2810}, {67, 2680}, {68, 2570}, {69, 2380}, {70, 2100}, {79, 1300}};
    double x = ci * 10 + sub;
    const int n = sizeof(anchors) / sizeof(anchors[0]);
    double T = anchors[n - 1][1];
    if (x <= anchors[0][0]) T = anchors[0][1];
    for (int i = 0; i + 1 < n; ++i)
        if (x >= anchors[i][0] && x <= anchors[i + 1][0]) {
            T = mixd(anchors[i][1], anchors[i + 1][1], (x - anchors[i][0]) / (anchors[i + 1][0] - anchors[i][0]));
            break;
        }
    if (lc <= 3 && (ci == 4 || ci == 5)) T -= 420;
    else if (lc <= 2 && ci <= 3) T *= 0.95;
    return T;
}

double bolometricCorrection(double T) {
    double x = std::log10(T) - 4.0;
    return -8.499 * x * x * x * x + 13.421 * x * x * x - 8.131 * x * x - 3.901 * x - 0.438;
}

}  // namespace stellar
