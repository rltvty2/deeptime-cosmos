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

SampledStar sampleShapedStar(Rng& r, const GalaxyShape& p, double tForm, double tNow) {
    SampledStar s{};
    const double tDisk = tForm + 2e9;
    auto armF = [&](double R, double phi) {
        if (p.arms <= 0) return 1.0;
        double lr = std::log(std::max(R, 0.2) / p.r0);
        double ph = p.arms * (phi - lr / std::tan(p.pitch) - p.phase)
                  + p.ragged * 2.5 * std::sin(3.0 * phi + 1.7 * lr + 3.0 * p.phase);   // flocculent wiggle
        return std::pow(0.5 + 0.5 * std::cos(ph), (double)p.sharp);
    };
    auto old = [&](double t0, double t1) { s.mass = r.uniform(0.9, 1.6); setBirth(s, r, t0, t1, tNow, false); };
    if (p.morph > 0.5) {                                   // elliptical: smooth flattened spheroid
        double rad = std::min(-0.9 * std::log(std::max(r.uniform() * r.uniform() * r.uniform(), 1e-12)), 15.0);
        dvec3 d = r.unitVector() * rad;
        d.z *= p.ellQ;
        s.pos = d;
        s.component = 2;
        old(tForm, tForm + 3e9);
    } else if (p.irregular > 0.5) {                        // irregular: star-forming clumps in a loose body
        if (r.uniform() < 0.6) {
            Rng cl((uint64_t)(p.phase * 1e6) + 77);        // the same 12 clumps for every star
            int k = (int)(r.uniform() * 12), j = 0;
            dvec3 c(0);
            for (; j <= k; ++j) c = dvec3(cl.normal() * 2.2, cl.normal() * 2.2, cl.normal() * 0.6);
            s.pos = c + dvec3(r.normal(), r.normal(), r.normal() * 0.5) * 0.5;
            s.mass = sampleSalpeter(r, 1.5, 40);
            setBirth(s, r, tForm + 1e9, tNow, tNow, true);
        } else {
            s.pos = dvec3(r.normal() * 2.5, r.normal() * 2.5, r.normal() * 0.9);
            old(tForm, tNow);
        }
        s.component = 4;
    } else {                                               // disc galaxies
        double fb = clampd(p.bulge / (p.bulge + 4.0), 0.05, 0.6);
        double fbar = std::min(0.15, p.bar * 0.04);
        double u = r.uniform();
        if (u < fb) {                                      // bulge
            double rad = std::min(-p.bulgeR * std::log(std::max(r.uniform() * r.uniform() * r.uniform(), 1e-12)), 8.0);
            dvec3 d = r.unitVector() * rad;
            d.z *= p.bulgeQ;
            s.pos = d;
            s.component = 2;
            old(tForm, tForm + 4e9);
        } else if (u < fb + fbar) {                        // bar
            dvec3 q(r.normal() * p.barLen, r.normal() * 0.37 * p.barLen, r.normal() * 0.45);
            double c = std::cos(p.barAngle), sn = std::sin(p.barAngle);
            s.pos = dvec3(c * q.x - sn * q.y, sn * q.x + c * q.y, q.z);
            s.component = 2;
            old(tForm, tForm + 5e9);
        } else {                                           // disc: young on the arms, older spread out
            bool young = r.uniform() < 0.7;
            double rmin = std::max(0.3, 0.55 * p.diskH * p.innerHole), R, phi;
            for (int tries = 0;; ++tries) {
                R = -p.diskH * std::log(std::max(r.uniform() * r.uniform(), 1e-12));
                if (R > 17.0 || R < rmin) continue;
                phi = r.uniform(-U::PI, U::PI);
                double contrast = young ? 0.85 : 0.4;
                if (tries > 50 || r.uniform() < (1 - contrast) + contrast * armF(R, phi)) break;
            }
            double hz = (young ? 0.3 : 0.8) * p.diskZ;
            double z = -hz * std::log(std::max(r.uniform(), 1e-12)) * (r.uniform() < 0.5 ? -1 : 1);
            s.pos = dvec3(R * std::cos(phi), R * std::sin(phi), z);
            s.component = young ? 0 : 1;
            if (young) { s.mass = sampleSalpeter(r, 1.5, 40); setBirth(s, r, tDisk, tNow, tNow, true); }
            else old(tForm + 1e9, tNow);
        }
    }
    s.pos *= 1000.0;   // kpc -> pc (Milky-Way units; the caller scales to the galaxy's size)
    return s;
}

}  // namespace mw
