// Flat Lambda-CDM cosmology (Planck 2018) and the epochs of cosmic history.
#pragma once
#include "common.h"

struct Epoch { double start; const char* name; const char* desc; };

class Cosmology {
public:
    Cosmology();
    double scaleFactor(double tYears) const;     // a(t), a(now)=1
    double ageNow() const { return tNow_; }      // years since the Big Bang at a=1
    double temperatureK(double tYears) const { return 2.7255 / scaleFactor(tYears); }
    double hubble(double a) const;               // 1/yr
    const Epoch& epoch(double tYears) const;
    static const std::vector<Epoch>& epochs();

    double H0 = 67.66 * U::KMS / 1e6;            // km/s/Mpc -> 1/yr
    double Om = 0.3111, OL = 0.6889, Or = 9.15e-5;
private:
    std::vector<double> lnA_, t_;
    double tNow_ = 13.787e9;
    double HL_ = 0;
};
