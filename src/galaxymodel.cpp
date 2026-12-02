#include "galaxymodel.h"
#include "stellar.h"

namespace mw {

double armFactor(double R, double phi) {
    double Rk = std::max(R, 200.0) / R0;
    double ph = ARMS * (phi - std::log(Rk) / std::tan(PITCH) - ARM_PHASE0);
    double c = 0.5 + 0.5 * std::cos(ph);
    return c * c * c;
}

double thinDiskDensityRel(const dvec3& p, double hz, double armContrast) {
    double R = std::sqrt(p.x * p.x + p.y * p.y);
    double phi = std::atan2(p.y, p.x);
    double radial = std::exp(-(R - R0) / DISK_H);
    if (R > 15000) radial *= std::exp(-(R - 15000) / 800.0);
    double inner = R < 3000 ? smoothstepd(1500, 3000, R) * 0.7 + 0.3 : 1.0;   // the bar clears the inner disc
    double arm = (1 - armContrast) + armContrast * 2.2 * armFactor(R, phi);
    return radial * inner * arm * std::exp(-std::abs(p.z) / hz);
}

double rotationAngle(double t, double tNow) { return OMEGA * (t - tNow); }

double sampleSalpeter(Rng& rng, double lo, double hi, double alpha) {
    double a1 = 1 - alpha;
    double u = rng.uniform();
    return std::pow(std::pow(lo, a1) + u * (std::pow(hi, a1) - std::pow(lo, a1)), 1 / a1);
}

static void setBirth(SampledStar& s, Rng& rng, double t0, double t1, double tNow, bool future) {
    double life = stellar::totalLife(s.mass);
    if (life < 3e9 && future) {
        s.regen = true;
        double P = life * 1.05;
        s.birth0 = t0 + rng.uniform() * P;
        s.tEnd = tNow + std::min(-std::log(std::max(rng.uniform(), 1e-9)) * 3e10, 2e11);
    } else {
        s.regen = false;
        if (future && rng.uniform() < 0.15) s.birth0 = rng.uniform(tNow, tNow + 3e10);
        else s.birth0 = rng.uniform(t0, std::min(t1, tNow));
        s.tEnd = s.birth0;
    }
}

SampledStar sampleGalaxyStar(Rng& rng, double tNow) {
    SampledStar s{};
    double u = rng.uniform();
    if (u < 0.70) {           // thin disc, young and luminous stars trace the arms
        s.component = 0;
        s.mass = sampleSalpeter(rng, 1.5, 40);
        double R, phi;
        for (;;) {
            R = -DISK_H * std::log(std::max(rng.uniform() * rng.uniform(), 1e-12));
            if (R > 17000 || R < 1200) continue;
            phi = rng.uniform(-U::PI, U::PI);
            double contrast = s.mass > 4 ? 0.9 : 0.6;
            if (rng.uniform() < (1 - contrast) + contrast * armFactor(R, phi)) break;
        }
        double hz = s.mass > 4 ? 90.0 : 200.0;
        double z = -hz * std::log(std::max(rng.uniform(), 1e-12)) * (rng.uniform() < 0.5 ? -1 : 1);
        s.pos = dvec3(R * std::cos(phi), R * std::sin(phi), z);
        setBirth(s, rng, T_DISK, tNow, tNow, true);
    } else if (u < 0.80) {    // thick disc
        s.component = 1;
        s.mass = rng.uniform(0.9, 1.5);
        double R = -THICK_H * std::log(std::max(rng.uniform() * rng.uniform(), 1e-12));
        double phi = rng.uniform(-U::PI, U::PI);
        double z = -THICK_Z * std::log(std::max(rng.uniform(), 1e-12)) * (rng.uniform() < 0.5 ? -1 : 1);
        s.pos = dvec3(R * std::cos(phi), R * std::sin(phi), z);
        setBirth(s, rng, 1.5e9, 5e9, tNow, false);
    } else if (u < 0.96) {    // bulge / bar
        s.component = 2;
        s.mass = rng.uniform(0.9, 1.6);
        dvec3 q(rng.normal() * 1600, rng.normal() * 600, rng.normal() * 450);
        double c = std::cos(U::PI - BAR_ANGLE), sn = std::sin(U::PI - BAR_ANGLE);
        s.pos = dvec3(c * q.x - sn * q.y, sn * q.x + c * q.y, q.z);
        setBirth(s, rng, 0.7e9, 4e9, tNow, false);
    } else {                  // stellar halo
        s.component = 3;
        s.mass = rng.uniform(0.8, 1.1);
        double r = 1000.0 * std::exp(rng.uniform() * std::log(40.0));
        dvec3 d = rng.unitVector();
        s.pos = dvec3(d.x * r, d.y * r, d.z * r * 0.7);
        setBirth(s, rng, T_FORM, 2e9, tNow, false);
    }
    return s;
}

}  // namespace mw
