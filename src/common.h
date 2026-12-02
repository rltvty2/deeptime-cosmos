// Shared types, units and small helpers.
#pragma once
#define GLM_ENABLE_EXPERIMENTAL
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>
#include <algorithm>

using glm::dvec3; using glm::vec3; using glm::vec2; using glm::vec4; using glm::dvec4;
using glm::dmat3; using glm::mat3; using glm::mat4; using glm::dmat4; using glm::dquat;

// ---- Units ------------------------------------------------------------------
// Internal length unit: parsec. Internal time unit: year (Julian, 365.25 d).
namespace U {
constexpr double PI = 3.14159265358979323846;
constexpr double DEG = PI / 180.0;
constexpr double LY = 0.306601394;            // pc
constexpr double AU = 4.84813681109536e-6;    // pc
constexpr double KM = 3.24077929e-14;         // pc
constexpr double KPC = 1e3, MPC = 1e6;
constexpr double RSUN_KM = 695700.0;
constexpr double RSUN = RSUN_KM * KM;          // pc
constexpr double REARTH_KM = 6371.0;
constexpr double MJUP_ME = 317.83;
constexpr double YEAR_S = 31557600.0;
constexpr double DAY = 1.0 / 365.25;           // yr
constexpr double KMS = 1.02271216e-6;          // km/s -> pc/yr
constexpr double MYR = 1e6, GYR = 1e9;
}

// ---- Hashing / deterministic RNG ---------------------------------------------
inline uint64_t splitmix64(uint64_t x) {
    x += 0x9E3779B97F4A7C15ull;
    x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ull;
    x = (x ^ (x >> 27)) * 0x94D049BB133111EBull;
    return x ^ (x >> 31);
}
inline uint64_t hashCombine(uint64_t a, uint64_t b) { return splitmix64(a ^ (b * 0x9E3779B97F4A7C15ull + 0x632BE59BD9B4E019ull)); }
inline uint64_t hashString(const std::string& s) {
    uint64_t h = 1469598103934665603ull;
    for (unsigned char c : s) { h ^= c; h *= 1099511628211ull; }
    return splitmix64(h);
}

struct Rng {
    uint64_t s;
    explicit Rng(uint64_t seed) : s(splitmix64(seed + 0x1234567ull)) {}
    uint64_t next() { s += 0x9E3779B97F4A7C15ull; return splitmix64(s); }
    double uniform() { return (next() >> 11) * (1.0 / 9007199254740992.0); }
    double uniform(double a, double b) { return a + (b - a) * uniform(); }
    double normal() {
        double u1 = std::max(uniform(), 1e-300), u2 = uniform();
        return std::sqrt(-2.0 * std::log(u1)) * std::cos(2.0 * U::PI * u2);
    }
    int poisson(double mean) {
        if (mean > 30) return std::max(0, (int)std::lround(mean + std::sqrt(mean) * normal()));
        double L = std::exp(-mean), p = 1.0; int k = 0;
        do { k++; p *= uniform(); } while (p > L);
        return k - 1;
    }
    dvec3 unitVector() {
        double z = uniform(-1, 1), a = uniform(0, 2 * U::PI), r = std::sqrt(1 - z * z);
        return dvec3(r * std::cos(a), r * std::sin(a), z);
    }
};

inline double clampd(double x, double a, double b) { return x < a ? a : (x > b ? b : x); }
inline double smoothstepd(double a, double b, double x) { double t = clampd((x - a) / (b - a), 0, 1); return t * t * (3 - 2 * t); }
inline double mixd(double a, double b, double t) { return a + (b - a) * t; }

inline vec3 hexColor(const std::string& h) {
    if (h.size() < 7 || h[0] != '#') return vec3(0.6f);
    unsigned v = (unsigned)std::stoul(h.substr(1, 6), nullptr, 16);
    auto lin = [](float c) { return std::pow(c, 2.2f); };
    return vec3(lin(((v >> 16) & 255) / 255.f), lin(((v >> 8) & 255) / 255.f), lin((v & 255) / 255.f));
}

std::string formatDistance(double pc);
std::string formatDuration(double years);   // e.g. "1.2 Gyr", "3.4 days"
std::string formatSci(double v, int digits = 3);
std::string toLower(std::string s);
