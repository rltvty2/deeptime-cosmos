// Simplified single-star evolution: main sequence -> giant -> white dwarf / supernova remnant.
// The same formulas are mirrored in the star GLSL shader (see shaders.h, keep in sync).
#pragma once
#include "common.h"

enum class Phase : int { Unborn, Protostar, MainSequence, Giant, PlanetaryNebula, WhiteDwarf, Supernova, NeutronStar, BlackHole, BlackDwarf };
const char* phaseName(Phase p);

struct StarModel {
    double mass = 1;        // initial mass, Msun
    double birth0 = 0;      // first birth time (yr since Big Bang)
    double tEnd = 0;        // regenerating slots stop forming stars after this time
    bool regen = false;     // short-lived population slot that is periodically re-filled
    double Lscale = 1, Tscale = 1;  // calibration to observed values (catalogue stars)
};

struct StarState {
    Phase phase = Phase::Unborn;
    double L = 0;     // Lsun
    double T = 0;     // K
    double R = 0;     // Rsun
    double mass = 0;  // current mass, Msun
    double age = 0;   // yr since birth of the current generation
    double Rmax = 0;  // largest radius reached so far (Rsun), for planet engulfment
};

namespace stellar {
double lifeMS(double M);
double giantDuration(double M);
double totalLife(double M);               // until remnant
double zamsL(double M);
double zamsR(double M);
double remnantMass(double M);
double massFromMSLum(double L);
double effectiveBirth(const StarModel& m, double t);
StarState evolve(const StarModel& m, double t, double flashDur);
vec3 blackbody(double T);                   // linear RGB, max component 1
double tempFromSpectral(const std::string& sp, int* lumClass, bool* whiteDwarf);
double bolometricCorrection(double T);
}
