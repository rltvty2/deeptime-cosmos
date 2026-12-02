#include "common.h"
#include <cstdio>

std::string formatSci(double v, int digits) {
    char buf[64];
    double a = std::abs(v);
    if (a != 0 && (a >= 1e6 || a < 1e-3)) std::snprintf(buf, sizeof buf, "%.*e", digits - 1, v);
    else std::snprintf(buf, sizeof buf, "%.*g", digits, v);
    return buf;
}

std::string formatDistance(double pc) {
    char buf[64];
    double km = pc / U::KM;
    if (km < 1e6) std::snprintf(buf, sizeof buf, "%.0f km", km);
    else if (pc < 0.05 * U::LY) std::snprintf(buf, sizeof buf, "%.3g AU", pc / U::AU);
    else if (pc < 1e6 * U::LY) std::snprintf(buf, sizeof buf, "%.3g ly", pc / U::LY);
    else if (pc < 1e9 * U::LY) std::snprintf(buf, sizeof buf, "%.3g Mly", pc / U::LY / 1e6);
    else if (pc < 1e30) std::snprintf(buf, sizeof buf, "%.3g Gly", pc / U::LY / 1e9);
    else std::snprintf(buf, sizeof buf, "%.2e ly", pc / U::LY);
    return buf;
}

std::string formatDuration(double y) {
    char buf[64];
    double a = std::abs(y);
    const char* sgn = y < 0 ? "-" : "";
    double s = a * U::YEAR_S;
    if (s < 1e-3) std::snprintf(buf, sizeof buf, "%s%.2e s", sgn, s);
    else if (s < 60) std::snprintf(buf, sizeof buf, "%s%.3g s", sgn, s);
    else if (s < 3600) std::snprintf(buf, sizeof buf, "%s%.3g min", sgn, s / 60);
    else if (s < 86400 * 2) std::snprintf(buf, sizeof buf, "%s%.3g h", sgn, s / 3600);
    else if (a < 1) std::snprintf(buf, sizeof buf, "%s%.3g days", sgn, a * 365.25);
    else if (a < 1e3) std::snprintf(buf, sizeof buf, "%s%.4g yr", sgn, a);
    else if (a < 1e6) std::snprintf(buf, sizeof buf, "%s%.4g kyr", sgn, a / 1e3);
    else if (a < 1e9) std::snprintf(buf, sizeof buf, "%s%.4g Myr", sgn, a / 1e6);
    else if (a < 1e12) std::snprintf(buf, sizeof buf, "%s%.4g Gyr", sgn, a / 1e9);
    else std::snprintf(buf, sizeof buf, "%s%.3e yr", sgn, a);
    return buf;
}

std::string toLower(std::string s) {
    for (auto& c : s) c = (char)std::tolower((unsigned char)c);
    return s;
}
