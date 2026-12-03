// Analytic Milky Way model used both to place procedural stars (CPU) and to raymarch the
// unresolved galactic glow (GPU; see shaders.h, keep constants in sync).
#pragma once
#include "common.h"

// Shape of a galaxy, shared by the volume shader (renderer) and the star sampler below. Lengths are
// in Milky-Way kiloparsecs; each galaxy is then scaled by its radius / 15 kpc.
struct GalaxyShape {
    float arms = 2, pitch = 0.25f, phase = 0, r0 = 8.0f, sharp = 3, ragged = 0.3f;
    float diskH = 2.6f, diskZ = 0.3f, innerHole = 0.3f;
    float bulge = 1.2f, bulgeR = 0.5f, bulgeQ = 0.8f;
    float bar = 0, barAngle = 0, barLen = 1.6f;
    float dust = 1, hii = 0.7f, morph = 0, ellQ = 0.7f, irregular = 0;
};

namespace mw {
constexpr double R0 = 8178.0;                 // Sun-GC distance, pc (GRAVITY 2019)
constexpr double Z0 = 20.8;                   // Sun height above plane, pc
constexpr double VCIRC = 233.0;               // km/s
constexpr double OMEGA = -VCIRC * U::KMS / R0;// rad/yr (clockwise seen from NGP)
constexpr double KAPPA = 2 * U::PI / 170e6;   // epicyclic frequency, rad/yr
constexpr double NU = 2 * U::PI / 87e6;       // vertical oscillation frequency, rad/yr
constexpr double DISK_H = 2600, DISK_Z = 300, THICK_H = 2000, THICK_Z = 900;
constexpr double ARMS = 4, PITCH = 12.0 * U::DEG, ARM_PHASE0 = U::PI - U::PI / 8;
constexpr double BAR_ANGLE = 27.0 * U::DEG;
constexpr double T_FORM = 0.4e9;              // first halo stars (yr since Big Bang)
constexpr double T_DISK = 4.0e9;              // thin disc starts forming

inline dvec3 sunCorotPosition() { return dvec3(-R0, 0, Z0); }
double armFactor(double R, double phi);       // 0..1, 1 on an arm crest
double thinDiskDensityRel(const dvec3& p, double hz, double armContrast);   // relative to midplane at the Sun
double rotationAngle(double tYears, double tNow);  // frame rotation at cosmic time t

struct SampledStar { dvec3 pos; double mass, birth0, tEnd; bool regen; int component; };
SampledStar sampleGalaxyStar(Rng& rng, double tNow);
// A luminous star of another galaxy, placed by its shape (pos in Milky-Way pc, before scaling):
// young massive stars on the arms of discs, old ones in bulges, bars and ellipticals.
SampledStar sampleShapedStar(Rng& rng, const GalaxyShape& shape, double tForm, double tNow);
double sampleSalpeter(Rng& rng, double mlo, double mhi, double alpha = 2.35);
}
