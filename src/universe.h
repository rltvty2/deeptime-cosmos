// The simulated universe: real catalogue + procedural stars, planetary systems and galaxies,
// all evaluated at an arbitrary cosmic time.
#pragma once
#include "common.h"
#include "cosmology.h"
#include "stellar.h"
#include "orbit.h"
#include <unordered_map>
#include <memory>

struct SimTime {
    double cosmic = 13.787e9;   // years since the Big Bang
    double j2000 = 0;           // years since J2000.0 (kept separately for precision)
};

enum class PlanetType : int { Rocky, Desert, Terran, Ocean, Ice, Lava, Venus, Gas, IceGiant, HotJupiter, Hazy, COUNT };
const char* planetTypeName(PlanetType t);

struct Body {
    std::string name;
    int parent = -1;              // -1: orbits the star, else index of parent body
    Orbit orbit;
    double radius = 0;            // pc
    double radiusKm = 0, massMe = 0;
    PlanetType type = PlanetType::Rocky;
    vec3 col[3]{vec3(0.5f), vec3(0.4f), vec3(0.6f)};
    vec3 atm{0.f};
    bool hasAtm = false;
    dvec3 pole{0, 0, 1};          // spin axis, universe frame
    double rotPeriod = 1;         // years, negative = retrograde
    double ringIn = 0, ringOut = 0;   // pc
    uint32_t seed = 0;
    bool real = false;
    bool lunarTheory = false;     // the Moon: perturbed position from a lunar series, not Kepler
};

struct StarDesc {
    std::string name;
    std::string spectral;
    int catalogIdx = -1;          // >= 0 for catalogue stars
    dvec3 corotPos{0};            // procedural stars: fixed position in the co-rotating galactic frame
    StarModel model;
    uint64_t seed = 0;
};

struct System {
    uint64_t key = 0;
    StarDesc star;
    std::vector<Body> bodies;
    std::vector<Orbit> belt;      // asteroid / Kuiper belt particles
    bool generated = false;
    bool knownPlanets = false;    // planets from real data
};

struct CatalogStar {
    std::string name, spectral;
    dvec3 pos0;                   // co-rotating frame position at J2000, pc
    dvec3 vel;                    // velocity relative to the local standard of rest, pc/yr
    double distLy = 0, vmag = 0, Lobs = 1, Tobs = 5778;
    StarModel model;
    bool hasKnownPlanets = false;
};

// GPU-friendly procedural star (sector stars and the galaxy-wide sample)
struct ProcStar {
    float x, y, z;                // co-rotating frame, pc
    float mass, birth0, tEnd;     // Msun, Gyr, Gyr
    float band;                   // sector band (or -1 for galaxy-wide sample)
    float regen;
};

struct Galaxy {
    std::string name;
    dvec3 pos;                    // universe frame position now (pc)
    int type = 0;                 // 0 spiral, 1 barred, 2 elliptical, 3 lenticular, 4 irregular, 5 dwarf spheroidal
    double radius = 1e4;          // pc
    double lum = 2e10;            // Lsun
    dvec3 normal{0, 0, 1}, major{1, 0, 0};
    double tForm = 1e9;
    uint32_t seed = 0;
    bool real = false;
    int group = 0;                // 0: Hubble flow, 1: M31 group, 2: other Local Group (static), 3: the Milky Way
};

struct ObjRef {
    enum Kind { None, Star, Body, Galaxy } kind = None;
    uint64_t sys = 0;
    int idx = -1;
    bool operator==(const ObjRef& o) const { return kind == o.kind && sys == o.sys && idx == o.idx; }
    bool operator!=(const ObjRef& o) const { return !(*this == o); }
    bool valid() const { return kind != None; }
};

struct Options {
    int galaxyStars = 2000000;
    int galaxies = 300000;
    double sectorDepth = 1.6;     // 1.6 = stars around the camera complete to ~magnitude 8.5
    double starDensity = 1.0;
    std::string dataDir;
};

// Procedural star sectors around the camera, generated per brightness band
class SectorManager {
public:
    struct BandDef { double mlo, mhi, density, hz, contrast, radius; };
    static const std::vector<BandDef>& bands();
    static void setDepth(double scale);   // scale visibility radii (call once, before init)
    void init(double tNow, double tJ2000, const dvec3& sunCorot, double densityScale, bool hygLoaded);
    bool update(const dvec3& camCorot);           // returns true if the visible set changed
    const std::vector<ProcStar>& stars() const { return visible_; }
    StarDesc describe(size_t i) const;
    uint64_t starKey(size_t i) const { return keys_[i]; }
private:
    struct Cell { std::vector<ProcStar> stars; };
    void generate(int band, int ix, int iy, int iz, Cell& c);
    std::unordered_map<uint64_t, Cell> cells_;
    std::vector<ProcStar> visible_;
    std::vector<uint64_t> keys_;
    std::vector<double> norm_;
    double tNow_ = 0, density_ = 1;
    dvec3 sun_{0};
    bool hyg_ = false;
    uint64_t lastSig_ = 0;
};

class Universe {
public:
    Cosmology cosmo;
    double tJ2000 = 0;            // cosmic time of the J2000 epoch
    SimTime time;
    Options opt;

    std::vector<CatalogStar> catalog;
    std::vector<ProcStar> galacticSample;
    SectorManager sectors;
    std::vector<Galaxy> galaxies;
    std::unordered_map<uint64_t, System> systems;
    bool hygLoaded = false;
    double flashDur = 1.0;        // supernova flash duration (yr); widened at high time rates

    void init(const Options& o);
    void setTimeJ2000(double yrs);
    void setTimeCosmic(double t);
    void advance(double dtYears);

    // Frames and motion
    double frameAngle() const;                     // galactic rotation angle now
    dmat3 corotToWorld() const { return frames::rotZ(frameAngle()); }
    dvec3 catalogCorot(int i) const;
    dvec3 starWorld(const StarDesc& s) const;
    StarState starState(const StarDesc& s) const;
    StarState starState(const StarModel& m) const { return stellar::evolve(m, time.cosmic, flashDur); }

    // Systems
    static uint64_t catalogKey(int i) { return (uint64_t)(i + 1); }
    System& systemForCatalog(int i);
    System* system(uint64_t key);
    System& ensureSystem(uint64_t key, const StarDesc& d);
    void generateBodies(System& s);
    bool bodyExists(const System& s, int b) const;
    dvec3 bodyWorld(const System& s, int b) const;
    double bodyTeq(const System& s, int b) const;
    double orbitExpansion(const System& s) const;

    // Galaxies
    dvec3 galaxyWorld(const Galaxy& g) const;
    double galaxyBrightness(const Galaxy& g) const;   // 0..~2 multiplier on luminosity
    double galaxyEvolution() const;                   // time-only part of galaxyBrightness (no formation/merger)
    double galaxySFRBase() const;                     // time-only part of galaxySFR
    double galaxySFR(const Galaxy& g) const;          // young-star (blue/arm) factor
    double milkyWayMergeFactor() const;               // 0 = spiral, 1 = merged elliptical

    // Generic object queries
    dvec3 objectWorld(const ObjRef& r) const;
    double objectRadius(const ObjRef& r) const;        // pc
    std::string objectName(const ObjRef& r) const;
    bool objectExists(const ObjRef& r) const;
    ObjRef findByName(const std::string& query, std::vector<std::pair<std::string, ObjRef>>* suggestions = nullptr);
    int milkyWayIndex() const { return 0; }

private:
    void loadCatalog();
    void loadSolarSystem(System& sun);
    void loadExoplanets();
    void loadGalaxies();
    void loadHYG();
    void generateGalaxies();
    void generateGalacticSample();
    void calibrateCatalogStar(CatalogStar& c, int lumClass, bool wd);
    std::unordered_map<std::string, std::vector<std::vector<std::string>>> exoRows_;
};

std::vector<std::vector<std::string>> readCSV(const std::string& path, std::vector<std::string>* header);
