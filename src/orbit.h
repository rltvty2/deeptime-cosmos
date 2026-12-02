// Keplerian orbits and astronomical reference frames.
#pragma once
#include "common.h"

// The "universe frame" used throughout is galactocentric with galactic axes:
//   +x from the Sun towards the Galactic Centre, +y towards l = 90 deg, +z towards the NGP.
namespace frames {
const dmat3& equatorialToGalactic();
dmat3 eclipticToGalactic();
dvec3 radecToUnit(double raRad, double decRad);  // equatorial unit vector
inline dmat3 rotZ(double a) { double c = std::cos(a), s = std::sin(a); return dmat3(c, s, 0, -s, c, 0, 0, 0, 1); }
double parseSexagesimal(const std::string& s, bool hours);   // returns radians
}

struct Orbit {
    double a = 1;          // semi-major axis, pc
    double e = 0;
    double period = 1;     // yr
    double M0 = 0;         // mean anomaly at J2000 (rad)
    dmat3 basis{1.0};      // columns: periapsis dir, in-plane perpendicular, orbit normal (universe frame)
    dvec3 positionAt(double tJ2000) const;   // relative to the parent body
    dvec3 pointAtTrueAnomaly(double nu) const;
    static dmat3 makeBasis(double inclRad, double nodeRad, double argPeriRad, const dmat3& refFrame);
};

double solveKepler(double M, double e);

// Geocentric position of the Moon (pc, J2000 ecliptic frame) from the main periodic terms of the
// lunar theory in Meeus, Astronomical Algorithms ch. 47 (~0.05 deg; good enough for eclipses).
dvec3 moonGeocentricEcliptic(double yearsSinceJ2000);
