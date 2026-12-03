#include "universe.h"
#include "galaxymodel.h"
#include <fstream>
#include <sstream>
#include <iostream>
#include <unordered_set>
#include <map>
#include <ctime>
#include <thread>
#include <atomic>
#include <array>
#include <future>
#include <chrono>
#include <tuple>

const char* planetTypeName(PlanetType t) {
    static const char* n[] = {"Rocky / airless", "Desert", "Terran", "Ocean world", "Ice world", "Lava world",
                              "Cloud-covered (Venus-like)", "Gas giant", "Ice giant", "Hot Jupiter", "Hazy (Titan-like)"};
    return n[(int)t];
}

// ---------------------------------------------------------------------------- CSV
std::vector<std::vector<std::string>> readCSV(const std::string& path, std::vector<std::string>* header) {
    std::vector<std::vector<std::string>> rows;
    std::ifstream f(path);
    if (!f) { std::cerr << "warning: cannot open " << path << "\n"; return rows; }
    std::string line;
    bool first = true;
    while (std::getline(f, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty() || line[0] == '#') continue;
        std::vector<std::string> cols;
        std::string cur;
        bool q = false;
        for (char c : line) {
            if (c == '"') { q = !q; continue; }
            if (c == ',' && !q) { cols.push_back(cur); cur.clear(); } else cur += c;
        }
        cols.push_back(cur);
        if (first) { first = false; if (header) *header = cols; continue; }
        rows.push_back(cols);
    }
    return rows;
}

namespace {
struct Cols {
    std::vector<std::string> h;
    int idx(const std::string& n) const { for (size_t i = 0; i < h.size(); ++i) if (h[i] == n) return (int)i; return -1; }
    std::string s(const std::vector<std::string>& r, const std::string& n) const { int i = idx(n); return (i >= 0 && i < (int)r.size()) ? r[i] : ""; }
    bool has(const std::vector<std::string>& r, const std::string& n) const { return !s(r, n).empty(); }
    double d(const std::vector<std::string>& r, const std::string& n, double def = 0) const { auto v = s(r, n); return v.empty() ? def : std::atof(v.c_str()); }
};

dmat3 frameFromNormal(const dvec3& n) {
    dvec3 a = std::abs(n.z) < 0.9 ? dvec3(0, 0, 1) : dvec3(1, 0, 0);
    dvec3 u = glm::normalize(glm::cross(a, n));
    dvec3 v = glm::cross(n, u);
    return dmat3(u, v, n);
}

double radiusFromMass(double m) {           // Earth units (Chen & Kipping 2017, simplified)
    if (m < 2.0) return std::pow(m, 0.279);
    if (m < 130) return 0.80 * std::pow(m, 0.59);
    return 11.2 * std::pow(m / 318.0, -0.04);
}
double massFromRadius(double r) {
    if (r < 1.21) return std::pow(r, 1.0 / 0.279);
    return std::pow(r / 0.80, 1.0 / 0.59);
}

const char* spectralLetter(double T) {
    if (T > 30000) return "O";
    if (T > 10000) return "B";
    if (T > 7300) return "A";
    if (T > 6000) return "F";
    if (T > 5300) return "G";
    if (T > 3900) return "K";
    if (T > 2300) return "M";
    return "L";
}

PlanetType typeFromParams(double massMe, double teq, Rng& r) {
    if (massMe > 60) return teq > 1000 ? PlanetType::HotJupiter : PlanetType::Gas;
    if (massMe > 9) return teq > 1200 ? PlanetType::HotJupiter : PlanetType::IceGiant;
    if (teq > 1000) return PlanetType::Lava;
    if (massMe > 2.5) return teq < 380 ? PlanetType::Ocean : PlanetType::Venus;
    if (teq < 140) return PlanetType::Ice;
    if (teq > 230 && teq < 330 && massMe > 0.3) return r.uniform() < 0.6 ? PlanetType::Terran : PlanetType::Ocean;
    if (teq > 600 && massMe > 0.5 && r.uniform() < 0.4) return PlanetType::Venus;
    return r.uniform() < 0.5 ? PlanetType::Desert : PlanetType::Rocky;
}

void paletteFor(Body& b, Rng& r) {
    auto jit = [&](vec3 c, float amt) {
        vec3 j(r.uniform(-amt, amt), r.uniform(-amt, amt), r.uniform(-amt, amt));
        return glm::clamp(c * (1.0f + j), vec3(0.0f), vec3(1.0f));
    };
    b.hasAtm = true;
    switch (b.type) {
    case PlanetType::Rocky: b.col[0] = jit(vec3(0.32f, 0.30f, 0.28f), 0.3f); b.col[1] = b.col[0] * 0.6f; b.col[2] = b.col[0] * 1.4f; b.hasAtm = false; break;
    case PlanetType::Desert: b.col[0] = jit(vec3(0.55f, 0.25f, 0.10f), 0.4f); b.col[1] = b.col[0] * 0.65f; b.col[2] = jit(vec3(0.75f, 0.55f, 0.35f), 0.2f); b.atm = vec3(0.8f, 0.55f, 0.4f); break;
    case PlanetType::Terran: b.col[0] = jit(vec3(0.02f, 0.08f, 0.25f), 0.3f); b.col[1] = jit(vec3(0.08f, 0.20f, 0.06f), 0.5f); b.col[2] = jit(vec3(0.55f, 0.45f, 0.3f), 0.3f); b.atm = vec3(0.35f, 0.6f, 1.0f); break;
    case PlanetType::Ocean: b.col[0] = jit(vec3(0.02f, 0.10f, 0.30f), 0.3f); b.col[1] = jit(vec3(0.05f, 0.18f, 0.35f), 0.3f); b.col[2] = vec3(0.9f); b.atm = vec3(0.4f, 0.65f, 1.0f); break;
    case PlanetType::Ice: b.col[0] = jit(vec3(0.80f, 0.82f, 0.85f), 0.1f); b.col[1] = jit(vec3(0.55f, 0.50f, 0.48f), 0.2f); b.col[2] = vec3(0.95f); b.hasAtm = false; break;
    case PlanetType::Lava: b.col[0] = vec3(0.08f, 0.06f, 0.05f); b.col[1] = vec3(0.15f, 0.1f, 0.08f); b.col[2] = vec3(1.0f, 0.35f, 0.05f); b.hasAtm = false; break;
    case PlanetType::Venus: b.col[0] = jit(vec3(0.85f, 0.75f, 0.50f), 0.15f); b.col[1] = b.col[0] * 0.8f; b.col[2] = vec3(0.95f, 0.9f, 0.8f); b.atm = vec3(0.9f, 0.8f, 0.55f); break;
    case PlanetType::Gas: b.col[0] = jit(vec3(0.75f, 0.60f, 0.42f), 0.35f); b.col[1] = jit(vec3(0.50f, 0.35f, 0.25f), 0.35f); b.col[2] = jit(vec3(0.92f, 0.88f, 0.80f), 0.1f); b.atm = b.col[0]; break;
    case PlanetType::IceGiant: b.col[0] = jit(vec3(0.45f, 0.70f, 0.85f), 0.3f); b.col[1] = b.col[0] * 0.8f; b.col[2] = glm::min(b.col[0] * 1.2f, vec3(1.0f)); b.atm = b.col[0]; break;
    case PlanetType::HotJupiter: b.col[0] = jit(vec3(0.20f, 0.12f, 0.10f), 0.3f); b.col[1] = vec3(0.1f, 0.06f, 0.05f); b.col[2] = vec3(0.6f, 0.3f, 0.15f); b.atm = vec3(0.6f, 0.4f, 0.3f); break;
    case PlanetType::Hazy: b.col[0] = jit(vec3(0.80f, 0.55f, 0.25f), 0.2f); b.col[1] = b.col[0] * 0.8f; b.col[2] = b.col[0] * 1.15f; b.atm = vec3(0.9f, 0.6f, 0.3f); break;
    default: break;
    }
    for (auto& c : b.col) c = glm::pow(glm::clamp(c, vec3(0.f), vec3(1.f)), vec3(1.0f));
}

PlanetType parseType(const std::string& s) {
    static const std::map<std::string, PlanetType> m = {
        {"rocky", PlanetType::Rocky}, {"desert", PlanetType::Desert}, {"terran", PlanetType::Terran}, {"ocean", PlanetType::Ocean},
        {"ice", PlanetType::Ice}, {"lava", PlanetType::Lava}, {"venus", PlanetType::Venus}, {"gas", PlanetType::Gas},
        {"icegiant", PlanetType::IceGiant}, {"hotjupiter", PlanetType::HotJupiter}, {"hazy", PlanetType::Hazy}};
    auto it = m.find(s);
    return it == m.end() ? PlanetType::Rocky : it->second;
}

double invertZamsL(double Lz) {
    double lo = 0.08, hi = 300;
    for (int i = 0; i < 60; ++i) { double m = std::sqrt(lo * hi); (stellar::zamsL(m) < Lz ? lo : hi) = m; }
    return std::sqrt(lo * hi);
}
}  // namespace

// ---------------------------------------------------------------------------- init
void Universe::init(const Options& o) {
    opt = o;
    tJ2000 = cosmo.ageNow();
    double unixNow = (double)std::time(nullptr);
    setTimeJ2000((unixNow - 946728000.0) / U::YEAR_S);

    loadExoplanets();
    loadCatalog();
    loadHYG();
    loadGalaxies();
    generateGalaxies();
    generateGalacticSample();
    SectorManager::setDepth(opt.sectorDepth);
    sectors.init(tJ2000, tJ2000, mw::sunCorotPosition(), opt.starDensity, hygLoaded);
    systemForCatalog(0);   // the Sun and the Solar System
    std::cout << "Universe: " << catalog.size() << " catalogue stars, " << galacticSample.size()
              << " galaxy-wide stars, " << galaxies.size() << " galaxies; age now "
              << formatDuration(tJ2000) << "\n";
}

void Universe::setTimeJ2000(double y) { time.j2000 = y; time.cosmic = tJ2000 + y; }
void Universe::setTimeCosmic(double t) {
    t = std::max(t, 1.7e-51);
    time.cosmic = t; time.j2000 = t - tJ2000;
}
void Universe::advance(double dt) {
    double c = time.cosmic + dt;
    if (c < 1.7e-51) { setTimeCosmic(1.7e-51); return; }
    time.cosmic = c;
    time.j2000 += dt;
}

double Universe::frameAngle() const { return mw::OMEGA * time.j2000; }

// ---------------------------------------------------------------------------- catalogue
void Universe::calibrateCatalogStar(CatalogStar& c, int lc, bool wd) {
    Rng r(hashString(c.name));
    double h = r.uniform();
    StarModel m;
    const double L = c.Lobs;
    double M, age;
    if (c.name == "Sun") { M = 1.0; age = 4.568e9; }
    else if (wd) {
        M = 2.0;
        double tc = clampd(1e9 * std::pow(L / 1e-3, -1.0 / 1.4), 1e6, 1.2e10);
        age = stellar::totalLife(M) + 3e4 + tc;
    } else if ((lc <= 1 && L > 1e4) || (lc <= 2 && L > 3e4)) {
        M = std::max(invertZamsL(L / 2.35 / 1.85), 8.5);
        double f2 = 0.85 + 0.12 * h;
        age = stellar::lifeMS(M) + f2 * stellar::giantDuration(M);
    } else if (lc <= 3 && c.Tobs < 9000) {
        M = lc == 3 ? 1.0 + 2.0 * h : clampd(std::pow(L / 1900.0, 1.0 / 1.3), 2.5, 7.5);
        double Lend = stellar::zamsL(M) * 1.85, Lpeak = std::min(2700.0 * std::pow(M, 1.3), 6e4);
        double f2 = std::sqrt(clampd(std::log(std::max(L, Lend * 1.01) / Lend) / std::log(Lpeak / Lend), 0.0025, 0.96));
        age = stellar::lifeMS(M) + f2 * stellar::giantDuration(M);
    } else if (lc == 4) {
        M = stellar::massFromMSLum(L / 1.3);
        age = 0.97 * stellar::lifeMS(M);
    } else if (lc == 6) {
        M = stellar::massFromMSLum(L);
        age = std::min(0.9 * stellar::lifeMS(M), 11e9);
    } else {
        M = stellar::massFromMSLum(L);
        age = std::min((0.1 + 0.6 * h) * stellar::lifeMS(M), 1e10);
    }
    m.mass = M;
    m.birth0 = tJ2000 - age;
    StarState s = stellar::evolve(m, tJ2000, 1.0);
    if (s.phase == Phase::MainSequence || s.phase == Phase::Giant || s.phase == Phase::Protostar) {
        m.Lscale = clampd(L / s.L, 0.05, 20);
        m.Tscale = clampd(c.Tobs / s.T, 0.3, 4);
    }
    c.model = m;
}

void Universe::loadCatalog() {
    Cols c;
    auto rows = readCSV(opt.dataDir + "/stars.csv", &c.h);
    const dmat3& E2G = frames::equatorialToGalactic();
    const dvec3 sunPec(11.1, 12.24, 7.25);   // km/s (Schoenrich et al. 2010)
    std::map<std::string, int> byName;
    std::vector<std::pair<int, std::string>> companions;
    for (auto& row : rows) {
        CatalogStar s;
        s.name = c.s(row, "name");
        s.spectral = c.s(row, "sptype");
        s.distLy = c.d(row, "dist_ly");
        s.vmag = c.d(row, "vmag");
        double dpc = s.distLy * U::LY;
        double ra = frames::parseSexagesimal(c.s(row, "ra"), true), dec = frames::parseSexagesimal(c.s(row, "dec"), false);
        dvec3 ueq = frames::radecToUnit(ra, dec);
        s.pos0 = mw::sunCorotPosition() + (E2G * ueq) * dpc;
        int lc = 5; bool wd = false;
        s.Tobs = stellar::tempFromSpectral(s.spectral, &lc, &wd);
        if (s.name == "Sun") { s.Tobs = 5772; s.Lobs = 1; s.vel = sunPec * U::KMS; }
        else {
            double Mv = s.vmag - 5 * std::log10(dpc / 10);
            double Mbol = Mv + stellar::bolometricCorrection(s.Tobs);
            s.Lobs = std::pow(10.0, -0.4 * (Mbol - 4.74));
            if (c.has(row, "pmra")) {
                double vra = 4.74047 * c.d(row, "pmra") / 1000.0 * dpc, vde = 4.74047 * c.d(row, "pmdec") / 1000.0 * dpc;
                dvec3 east(-std::sin(ra), std::cos(ra), 0);
                dvec3 north(-std::sin(dec) * std::cos(ra), -std::sin(dec) * std::sin(ra), std::cos(dec));
                dvec3 veq = c.d(row, "rv") * ueq + vra * east + vde * north;
                s.vel = (E2G * veq + sunPec) * U::KMS;
            } else {
                Rng r(hashString(s.name) ^ 0x55);
                s.vel = dvec3(25 * r.normal(), 18 * r.normal(), 14 * r.normal()) * U::KMS;
            }
            if (c.has(row, "comp")) companions.push_back({(int)catalog.size(), c.s(row, "comp")});
        }
        s.hasKnownPlanets = exoRows_.count(s.name) > 0 || s.name == "Sun";
        calibrateCatalogStar(s, lc, wd);
        byName[s.name] = (int)catalog.size();
        catalog.push_back(s);
    }
    for (auto& [i, p] : companions) {
        auto it = byName.find(p);
        if (it != byName.end()) catalog[i].vel = catalog[it->second].vel;
    }
}

void Universe::loadHYG() {
    std::string path;
    for (auto n : {"/hygdata_v41.csv", "/hygdata_v40.csv", "/hygdata_v3.csv", "/hyg.csv"}) {
        std::ifstream t(opt.dataDir + n);
        if (t) { path = opt.dataDir + n; break; }
    }
    if (path.empty()) return;
    Cols c;
    auto rows = readCSV(path, &c.h);
    const dmat3& E2G = frames::equatorialToGalactic();
    const dvec3 sunPec(11.1, 12.24, 7.25);
    std::unordered_set<std::string> names;
    for (auto& s : catalog) names.insert(toLower(s.name));
    size_t base = catalog.size();
    std::vector<dvec3> existing;
    for (auto& s : catalog) existing.push_back(s.pos0);
    for (auto& row : rows) {
        double dist = c.d(row, "dist", 1e5);
        if (dist <= 0 || dist >= 1e5 || c.d(row, "id") == 0) continue;
        std::string proper = c.s(row, "proper");
        if (!proper.empty() && names.count(toLower(proper))) continue;
        double ra = c.d(row, "ra") * 15 * U::DEG, dec = c.d(row, "dec") * U::DEG;
        dvec3 ueq = frames::radecToUnit(ra, dec);
        dvec3 pos = mw::sunCorotPosition() + (E2G * ueq) * dist;
        bool dup = false;
        for (size_t i = 0; i < base && !dup; ++i)
            if (glm::length(existing[i] - pos) < 0.03 * dist + 0.05) dup = true;
        if (dup) continue;
        CatalogStar s;
        s.name = !proper.empty() ? proper : c.has(row, "hip") ? "HIP " + c.s(row, "hip")
                : c.has(row, "hd") ? "HD " + c.s(row, "hd") : c.has(row, "gl") ? c.s(row, "gl") : "HYG " + c.s(row, "id");
        s.spectral = c.s(row, "spect");
        s.distLy = dist / U::LY;
        s.vmag = c.d(row, "mag");
        s.pos0 = pos;
        int lc = 5; bool wd = false;
        s.Tobs = stellar::tempFromSpectral(s.spectral.empty() ? "G5V" : s.spectral, &lc, &wd);
        double Mv = c.d(row, "absmag", s.vmag - 5 * std::log10(dist / 10));
        s.Lobs = std::pow(10.0, -0.4 * (Mv + stellar::bolometricCorrection(s.Tobs) - 4.74));
        if (c.has(row, "pmra") && c.has(row, "rv")) {
            double vra = 4.74047 * c.d(row, "pmra") / 1000.0 * dist, vde = 4.74047 * c.d(row, "pmdec") / 1000.0 * dist;
            dvec3 east(-std::sin(ra), std::cos(ra), 0);
            dvec3 north(-std::sin(dec) * std::cos(ra), -std::sin(dec) * std::sin(ra), std::cos(dec));
            s.vel = (E2G * (c.d(row, "rv") * ueq + vra * east + vde * north) + sunPec) * U::KMS;
        }
        calibrateCatalogStar(s, lc, wd);
        catalog.push_back(s);
    }
    hygLoaded = true;
    std::cout << "Loaded HYG catalogue: " << (catalog.size() - base) << " additional stars\n";
}

dvec3 Universe::catalogCorot(int i) const {
    const CatalogStar& c = catalog[i];
    double dt = time.j2000;
    double sk = std::sin(mw::KAPPA * dt) / mw::KAPPA, sn = std::sin(mw::NU * dt) / mw::NU, cn = std::cos(mw::NU * dt);
    if (std::abs(dt) > 1e15) { sk = 0; sn = 0; cn = 1; }
    return dvec3(c.pos0.x + c.vel.x * sk, c.pos0.y + c.vel.y * sk, c.pos0.z * cn + c.vel.z * sn);
}

dvec3 Universe::starWorld(const StarDesc& s) const {
    if (s.galaxy >= 0) { const Galaxy& g = galaxies[s.galaxy]; return galaxyWorld(g) + galaxyBasis(g) * s.localPos; }
    dvec3 p = s.catalogIdx >= 0 ? catalogCorot(s.catalogIdx) : s.corotPos;
    return corotToWorld() * p;
}

StarState Universe::starState(const StarDesc& s) const { return stellar::evolve(s.model, time.cosmic, flashDur); }

// ---------------------------------------------------------------------------- systems
System* Universe::system(uint64_t key) {
    auto it = systems.find(key);
    return it == systems.end() ? nullptr : &it->second;
}

System& Universe::ensureSystem(uint64_t key, const StarDesc& d) {
    auto it = systems.find(key);
    if (it != systems.end()) return it->second;
    System& s = systems[key];
    s.key = key;
    s.star = d;
    return s;
}

System& Universe::systemForCatalog(int i) {
    StarDesc d;
    d.name = catalog[i].name;
    d.spectral = catalog[i].spectral;
    d.catalogIdx = i;
    d.model = catalog[i].model;
    d.seed = hashString(d.name);
    System& s = ensureSystem(catalogKey(i), d);
    generateBodies(s);
    return s;
}

void Universe::loadExoplanets() {
    Cols c;
    auto rows = readCSV(opt.dataDir + "/exoplanets.csv", &c.h);
    for (auto& r : rows) {
        std::vector<std::string> v = {c.s(r, "name"), c.s(r, "a_au"), c.s(r, "period_d"), c.s(r, "e"),
                                      c.s(r, "mass_me"), c.s(r, "radius_re"), c.s(r, "transit")};
        exoRows_[c.s(r, "host")].push_back(v);
    }
}

void Universe::loadSolarSystem(System& sys) {
    Cols c;
    auto rows = readCSV(opt.dataDir + "/solar_system.csv", &c.h);
    const dmat3 ecl = frames::eclipticToGalactic();
    const dmat3& E2G = frames::equatorialToGalactic();
    std::map<std::string, int> idx;
    for (auto& r : rows) {
        Body b;
        b.real = true;
        b.name = c.s(r, "name");
        std::string parent = c.s(r, "parent");
        b.parent = parent == "Sun" ? -1 : (idx.count(parent) ? idx[parent] : -1);
        Rng rng(hashString(b.name));
        b.seed = (uint32_t)rng.next();
        bool km = c.s(r, "unit") == "km";
        double aKm = c.d(r, "a");
        b.orbit.a = km ? aKm * U::KM : aKm * U::AU;
        b.orbit.e = c.d(r, "e");
        double inc = c.d(r, "incl") * U::DEG;
        double node = c.has(r, "node") ? c.d(r, "node") * U::DEG : rng.uniform(0, 2 * U::PI);
        double lonp = c.has(r, "lonperi") ? c.d(r, "lonperi") * U::DEG : node + rng.uniform(0, 2 * U::PI);
        double meanl = c.has(r, "meanlon") ? c.d(r, "meanlon") * U::DEG : rng.uniform(0, 2 * U::PI);
        b.orbit.M0 = meanl - lonp;
        b.radiusKm = c.d(r, "radius_km");
        b.radius = b.radiusKm * U::KM;
        b.massMe = c.d(r, "mass_me", 1e-5);
        b.type = parseType(c.s(r, "type"));
        if (c.has(r, "pole_ra")) b.pole = E2G * frames::radecToUnit(c.d(r, "pole_ra") * U::DEG, c.d(r, "pole_dec") * U::DEG);
        b.rotPeriod = c.d(r, "rot_h", 24) / 24.0 / 365.25;
        b.ringIn = c.d(r, "ring_in_km") * U::KM;
        b.ringOut = c.d(r, "ring_out_km") * U::KM;
        b.col[0] = hexColor(c.s(r, "col1")); b.col[1] = hexColor(c.s(r, "col2")); b.col[2] = hexColor(c.s(r, "col3"));
        b.hasAtm = c.has(r, "atm");
        if (b.hasAtm) b.atm = hexColor(c.s(r, "atm"));
        dmat3 ref = ecl;
        if (c.s(r, "frame") == "eq" && b.parent >= 0) ref = frameFromNormal(sys.bodies[b.parent].pole);
        b.orbit.basis = Orbit::makeBasis(inc, node, lonp - node, ref);
        if (c.has(r, "period_d")) b.orbit.period = c.d(r, "period_d") / 365.25;
        else b.orbit.period = std::sqrt(std::pow(aKm, 3.0));
        if (!c.has(r, "pole_ra")) b.pole = b.orbit.basis[2];
        b.lunarTheory = (b.name == "Moon");
        idx[b.name] = (int)sys.bodies.size();
        sys.bodies.push_back(b);
    }
    // Asteroid belt and Kuiper belt particles
    Rng r(2024);
    for (int i = 0; i < 2500; ++i) {
        bool kuiper = i >= 1500;
        Orbit o;
        double aAU = kuiper ? r.uniform(39.0, 48.0) : r.uniform(2.15, 3.3);
        o.a = aAU * U::AU;
        o.e = std::abs(r.normal()) * (kuiper ? 0.1 : 0.08);
        o.period = std::sqrt(aAU * aAU * aAU);
        o.M0 = r.uniform(0, 2 * U::PI);
        o.basis = Orbit::makeBasis(std::abs(r.normal()) * (kuiper ? 10 : 7) * U::DEG, r.uniform(0, 2 * U::PI), r.uniform(0, 2 * U::PI), ecl);
        sys.belt.push_back(o);
    }
    sys.knownPlanets = true;
}

void Universe::generateBodies(System& s) {
    if (s.generated) return;
    s.generated = true;
    if (s.star.catalogIdx == 0) { loadSolarSystem(s); return; }
    StarState now = stellar::evolve(s.star.model, tJ2000, 1.0);
    double Mstar = std::max(s.star.model.mass, 0.08);
    double Lref = now.phase == Phase::MainSequence ? now.L : stellar::zamsL(Mstar) * 1.3;
    auto it = exoRows_.find(s.star.name);
    Rng rng(s.star.seed ^ 0xABCDEF);
    dvec3 starPos = s.star.catalogIdx >= 0 ? catalog[s.star.catalogIdx].pos0 : s.star.corotPos;
    if (it != exoRows_.end()) {
        s.knownPlanets = true;
        bool transit = false;
        for (auto& v : it->second) if (v[6] == "1") transit = true;
        dvec3 n;
        if (transit) {
            dvec3 los = glm::normalize(starPos - mw::sunCorotPosition());
            n = glm::normalize(glm::cross(los, rng.unitVector()));
        } else n = rng.unitVector();
        dmat3 ref = frameFromNormal(n);
        for (auto& v : it->second) {
            Body b;
            b.real = true;
            b.name = v[0];
            b.seed = (uint32_t)hashString(b.name);
            double aAU = std::atof(v[1].c_str());
            b.orbit.a = aAU * U::AU;
            b.orbit.e = std::atof(v[3].c_str());
            b.orbit.period = v[2].empty() ? std::sqrt(aAU * aAU * aAU / Mstar) : std::atof(v[2].c_str()) / 365.25;
            b.orbit.M0 = rng.uniform(0, 2 * U::PI);
            b.orbit.basis = Orbit::makeBasis(rng.normal() * 0.3 * U::DEG, rng.uniform(0, 2 * U::PI), rng.uniform(0, 2 * U::PI), ref);
            double m = std::atof(v[4].c_str()), rr = std::atof(v[5].c_str());
            if (v[4].empty() && !v[5].empty()) m = massFromRadius(rr);
            if (v[5].empty()) rr = radiusFromMass(std::max(m, 0.01));
            b.massMe = m;
            b.radiusKm = rr * U::REARTH_KM;
            b.radius = b.radiusKm * U::KM;
            double teq = 278.0 * std::pow(Lref, 0.25) / std::sqrt(aAU);
            b.type = typeFromParams(m, teq, rng);
            paletteFor(b, rng);
            b.pole = glm::normalize(b.orbit.basis[2] + 0.2 * rng.unitVector());
            b.rotPeriod = rng.uniform(0.4, 3.0) / 365.25;
            s.bodies.push_back(b);
        }
        return;
    }
    // ---- procedural planetary system
    if (Mstar > 20 || rng.uniform() < 0.12) return;
    dmat3 ref = frameFromNormal(rng.unitVector());
    double snow = 2.7 * std::sqrt(Lref);
    int n = std::min(10, rng.poisson(3.5 * std::pow(clampd(Mstar, 0.2, 2.0), 0.4)) + 1);
    double aAU = 0.03 * std::pow(Mstar, 0.6) * std::exp(rng.uniform(0, 1.8));
    const char* letters = "bcdefghijk";
    std::string base = s.star.name;
    for (int k = 0; k < n; ++k) {
        Body b;
        b.name = base + " " + letters[k];
        b.seed = (uint32_t)rng.next();
        double m;
        if (aAU < snow) {
            m = std::exp(rng.uniform(std::log(0.05), std::log(8.0)));
            if (aAU < 0.1 && rng.uniform() < 0.06) m = rng.uniform(150, 1000);
        } else {
            double u = rng.uniform();
            if (u < 0.35) m = std::exp(rng.uniform(std::log(40.0), std::log(1500.0)));
            else if (u < 0.6) m = rng.uniform(10, 30);
            else m = std::exp(rng.uniform(std::log(0.01), std::log(2.0)));
        }
        b.massMe = m;
        double rr = radiusFromMass(m);
        double teq = 278.0 * std::pow(Lref, 0.25) / std::sqrt(aAU);
        if (m > 100 && teq > 1000) rr *= rng.uniform(1.1, 1.5);
        b.radiusKm = rr * U::REARTH_KM;
        b.radius = b.radiusKm * U::KM;
        b.orbit.a = aAU * U::AU;
        b.orbit.e = std::min(std::abs(rng.normal()) * 0.06, 0.5);
        b.orbit.period = std::sqrt(aAU * aAU * aAU / Mstar);
        b.orbit.M0 = rng.uniform(0, 2 * U::PI);
        b.orbit.basis = Orbit::makeBasis(std::abs(rng.normal()) * 2.0 * U::DEG, rng.uniform(0, 2 * U::PI), rng.uniform(0, 2 * U::PI), ref);
        b.type = typeFromParams(m, teq, rng);
        paletteFor(b, rng);
        b.pole = glm::normalize(b.orbit.basis[2] + rng.normal() * 0.35 * rng.unitVector());
        b.rotPeriod = (m > 10 ? rng.uniform(0.35, 1.2) : rng.uniform(0.4, 60.0)) / 365.25 * (rng.uniform() < 0.1 ? -1 : 1);
        if ((b.type == PlanetType::Gas || b.type == PlanetType::IceGiant) && rng.uniform() < 0.3) {
            b.ringIn = b.radius * rng.uniform(1.25, 1.5);
            b.ringOut = b.radius * rng.uniform(1.9, 2.5);
        }
        int pidx = (int)s.bodies.size();
        s.bodies.push_back(b);
        // moons
        int nm = 0;
        if (m > 40) nm = rng.poisson(3);
        else if (m > 8) nm = rng.poisson(1.5);
        else if (m > 0.4 && rng.uniform() < 0.25) nm = 1;
        double ma = s.bodies[pidx].radius * rng.uniform(4, 10);
        static const char* roman[] = {"I", "II", "III", "IV", "V", "VI", "VII", "VIII"};
        dmat3 eq = frameFromNormal(s.bodies[pidx].pole);
        for (int j = 0; j < std::min(nm, 8); ++j) {
            Body mo;
            mo.name = s.bodies[pidx].name + " " + roman[j];
            mo.parent = pidx;
            mo.seed = (uint32_t)rng.next();
            mo.massMe = std::exp(rng.uniform(std::log(1e-4), std::log(std::min(0.05, m * 0.01))));
            mo.radiusKm = radiusFromMass(mo.massMe) * U::REARTH_KM;
            mo.radius = mo.radiusKm * U::KM;
            mo.orbit.a = ma;
            mo.orbit.e = std::abs(rng.normal()) * 0.01;
            double aMoonAU = ma / U::AU;
            mo.orbit.period = std::sqrt(aMoonAU * aMoonAU * aMoonAU / (m / 332946.0));
            mo.orbit.M0 = rng.uniform(0, 2 * U::PI);
            mo.orbit.basis = Orbit::makeBasis(std::abs(rng.normal()) * 1.0 * U::DEG, rng.uniform(0, 2 * U::PI), 0, eq);
            mo.type = teq > 900 ? PlanetType::Lava : (rng.uniform() < 0.6 ? PlanetType::Ice : PlanetType::Rocky);
            paletteFor(mo, rng);
            mo.pole = mo.orbit.basis[2];
            mo.rotPeriod = mo.orbit.period;
            s.bodies.push_back(mo);
            ma *= rng.uniform(1.4, 2.2);
        }
        aAU *= rng.uniform(1.4, 2.2);
    }
    if (rng.uniform() < 0.5) {
        double ba = snow * rng.uniform(0.5, 0.9);
        for (int i = 0; i < 800; ++i) {
            Orbit o;
            double a = ba * rng.uniform(0.85, 1.15);
            o.a = a * U::AU; o.e = std::abs(rng.normal()) * 0.07;
            o.period = std::sqrt(a * a * a / Mstar);
            o.M0 = rng.uniform(0, 2 * U::PI);
            o.basis = Orbit::makeBasis(std::abs(rng.normal()) * 5 * U::DEG, rng.uniform(0, 2 * U::PI), rng.uniform(0, 2 * U::PI), ref);
            s.belt.push_back(o);
        }
    }
}

double Universe::orbitExpansion(const System& s) const {
    StarState st = starState(s.star);
    if (st.phase == Phase::Unborn || st.mass <= 0) return 1.0;
    return clampd(s.star.model.mass / st.mass, 1.0, 4.0);
}

bool Universe::bodyExists(const System& s, int b) const {
    StarState st = starState(s.star);
    if (st.phase == Phase::Unborn || st.phase == Phase::Protostar || st.age < 2e7) return false;
    if (st.phase == Phase::Supernova || st.phase == Phase::NeutronStar || st.phase == Phase::BlackHole) return false;
    int root = b;
    while (s.bodies[root].parent >= 0) root = s.bodies[root].parent;
    return s.bodies[root].orbit.a > st.Rmax * U::RSUN * 1.05;
}

dvec3 Universe::bodyWorld(const System& s, int b) const {
    const Body& body = s.bodies[b];
    dvec3 rel = body.lunarTheory ? frames::eclipticToGalactic() * moonGeocentricEcliptic(time.j2000)
                                 : body.orbit.positionAt(time.j2000);
    if (body.parent < 0) return starWorld(s.star) + rel * orbitExpansion(s);
    return bodyWorld(s, body.parent) + rel;
}

double Universe::bodyTeq(const System& s, int b) const {
    int root = b;
    while (s.bodies[root].parent >= 0) root = s.bodies[root].parent;
    StarState st = starState(s.star);
    double aAU = s.bodies[root].orbit.a * orbitExpansion(s) / U::AU;
    return 278.0 * std::pow(std::max(st.L, 1e-12), 0.25) / std::sqrt(aAU);
}

// ---------------------------------------------------------------------------- galaxies
void Universe::loadGalaxies() {
    Galaxy mwg;
    mwg.name = "Milky Way";
    mwg.pos = dvec3(0);
    mwg.type = 1; mwg.radius = 15000; mwg.lum = 5e10; mwg.tForm = mw::T_FORM; mwg.real = true; mwg.group = 3;
    mwg.seed = 7;
    galaxies.push_back(mwg);
    Cols c;
    auto rows = readCSV(opt.dataDir + "/galaxies.csv", &c.h);
    const dmat3& E2G = frames::equatorialToGalactic();
    dvec3 sun = mw::sunCorotPosition();
    for (auto& r : rows) {
        Galaxy g;
        g.name = c.s(r, "name");
        g.real = true;
        double ra = frames::parseSexagesimal(c.s(r, "ra"), true), dec = frames::parseSexagesimal(c.s(r, "dec"), false);
        dvec3 n = frames::radecToUnit(ra, dec);
        double d = c.d(r, "dist_mly") * 1e6 * U::LY;
        g.pos = sun + (E2G * n) * d;
        std::string t = c.s(r, "type");
        g.type = t == "S" ? 0 : t == "SB" ? 1 : t == "E" ? 2 : t == "S0" ? 3 : t == "Irr" ? 4 : 5;
        g.radius = c.d(r, "diam_kly") * 1000 * U::LY / 2;
        g.lum = c.d(r, "lum_lsun", 1e10);
        double inc = c.d(r, "incl") * U::DEG, pa = c.d(r, "pa") * U::DEG;
        dvec3 east(-std::sin(ra), std::cos(ra), 0);
        dvec3 north = glm::cross(n, east);
        dvec3 major = std::cos(pa) * north + std::sin(pa) * east;
        dvec3 w = glm::normalize(glm::cross(major, -n));
        dvec3 normal = std::cos(inc) * (-n) + std::sin(inc) * w;
        g.major = glm::normalize(E2G * major);
        g.normal = glm::normalize(E2G * normal);
        g.seed = (uint32_t)hashString(g.name);
        Rng rr(g.seed);
        g.tForm = rr.uniform(0.6e9, 2.0e9);
        bool m31grp = g.name.find("M31") != std::string::npos || g.name.find("M32") != std::string::npos ||
                      g.name.find("M110") != std::string::npos || g.name.find("M33") != std::string::npos;
        g.group = m31grp ? 1 : (d < 3.5e6 * U::LY ? 2 : 0);
        galaxies.push_back(g);
    }
}

// ---- cosmic web --------------------------------------------------------------------------
// Galaxies are placed with a domain-warped Voronoi model of large-scale structure: random
// nuclei mark void centres; galaxies collect on the walls between voids (equidistant to 2
// nuclei), more densely on filaments (3 nuclei) and most densely in clusters (4 nuclei).
// The warp bends walls and filaments; extra noise makes filaments clumpy and clusters vary.
namespace {
double hash3(int64_t x, int64_t y, int64_t z, uint64_t salt) {
    uint64_t h = splitmix64(salt ^ ((uint64_t)x * 0x9E3779B97F4A7C15ull) ^ ((uint64_t)y * 0xC2B2AE3D27D4EB4Full) ^ ((uint64_t)z * 0x165667B19E3779F9ull));
    return (h >> 11) * (1.0 / 9007199254740992.0);
}
double valueNoise(const dvec3& p, uint64_t salt) {
    dvec3 i = glm::floor(p), f = p - i;
    f = f * f * (3.0 - 2.0 * f);
    int64_t x = (int64_t)i.x, y = (int64_t)i.y, z = (int64_t)i.z;
    auto H = [&](int dx, int dy, int dz) { return hash3(x + dx, y + dy, z + dz, salt); };
    return mixd(mixd(mixd(H(0, 0, 0), H(1, 0, 0), f.x), mixd(H(0, 1, 0), H(1, 1, 0), f.x), f.y),
                mixd(mixd(H(0, 0, 1), H(1, 0, 1), f.x), mixd(H(0, 1, 1), H(1, 1, 1), f.x), f.y), f.z);
}
double fbm3(dvec3 p, uint64_t salt, int oct) {
    double a = 0.5, s = 0, norm = 0;
    for (int i = 0; i < oct; ++i) { s += a * valueNoise(p, salt + i); norm += a; p = p * 2.03 + dvec3(5.2, 1.3, 7.7); a *= 0.5; }
    return s / norm;
}

struct WebModel {
    double cell = 38.0;          // Mpc: typical void diameter
    double warpScale = 30.0, warpAmp = 7.0;
    // Worley distances F1..F4 to the jittered-grid nuclei (all in Mpc)
    void worley(const dvec3& p, double F[4]) const {
        F[0] = F[1] = F[2] = F[3] = 1e30;
        int cx = (int)std::floor(p.x / cell), cy = (int)std::floor(p.y / cell), cz = (int)std::floor(p.z / cell);
        for (int x = cx - 1; x <= cx + 1; ++x)
            for (int y = cy - 1; y <= cy + 1; ++y)
                for (int z = cz - 1; z <= cz + 1; ++z) {
                    dvec3 n = (dvec3(x, y, z) + dvec3(hash3(x, y, z, 11), hash3(x, y, z, 12), hash3(x, y, z, 13))) * cell;
                    double d = glm::length(n - p);
                    if (d >= F[3]) continue;
                    int k = 3;
                    while (k > 0 && F[k - 1] > d) { F[k] = F[k - 1]; --k; }
                    F[k] = d;
                }
    }
    // relative galaxy density at p (Mpc); env: 0 cluster, 1 filament, 2 wall/void
    double density(const dvec3& p, int& env) const {
        dvec3 q = p / warpScale;
        dvec3 w(fbm3(q, 101, 2) - 0.5, fbm3(q, 202, 2) - 0.5, fbm3(q, 303, 2) - 0.5);
        dvec3 y = p + w * (2.0 * warpAmp);
        double F[4];
        worley(y, F);
        auto g = [](double x, double s) { return std::exp(-(x / s) * (x / s)); };
        double wall = g(F[1] - F[0], 1.0);
        double fil = g(F[2] - F[0], 1.7);
        double node = g(F[3] - F[0], 3.0);
        double clump = 0.35 + 1.3 * fbm3(y / 5.0, 404, 2);                 // knots along filaments
        double rich = std::pow(fbm3(y / 18.0, 505, 2), 2.0) * 3.0 + 0.15;   // cluster richness varies
        double dNode = node * rich, dFil = 0.55 * fil * clump, dWall = 0.025 * wall * clump;
        env = dNode > dFil && dNode > dWall ? 0 : dFil > dWall ? 1 : 2;
        return dNode + dFil + dWall + 0.0006;  // voids are nearly, not entirely, empty
    }
};
}  // namespace

void Universe::generateGalaxies() {
    const double RmaxMpc = 200.0;
    const int total = opt.galaxies;
    if (total <= 0) return;
    // Virgo cluster around the real M87, so the nearest big cluster sits where it really is.
    // ~200 bright members (about 2e12 Lsun with the real ones, as observed): as rich as the richest
    // clusters of the web, not more (the real cluster's other ~1,500 members are faint dwarfs).
    dvec3 virgo(0);
    for (auto& g : galaxies) if (g.name.rfind("M87", 0) == 0) virgo = g.pos / U::MPC;
    const int nVirgo = std::max(0, std::min(total / 1500, 300));
    // Generate in fixed chunks (deterministic, independent of thread count), in parallel.
    const int CH = 64;
    std::vector<std::vector<Galaxy>> chunks(CH);
    WebModel web;
    auto work = [&](int c) {
        Rng r(1977 + 7919 * (uint64_t)c);
        int quota = (total - nVirgo) / CH + (c < (total - nVirgo) % CH ? 1 : 0);
        if (c == 0) quota += nVirgo;
        auto& out = chunks[c];
        out.reserve(quota);
        long guard = 0;
        while ((int)out.size() < quota && guard++ < (long)quota * 400) {
            dvec3 p; int env;
            if (c == 0 && (int)out.size() < nVirgo) {
                p = virgo + dvec3(r.normal(), r.normal(), r.normal()) * 1.1;
                env = 0;
            } else {
                p = r.unitVector() * RmaxMpc * std::cbrt(r.uniform());
                double rr = glm::length(p);
                if (rr < 3.5) continue;
                double dens = web.density(p, env) * smoothstepd(RmaxMpc, RmaxMpc * 0.75, rr);
                if (r.uniform() > dens) continue;
            }
            Galaxy g;
            g.pos = p * U::MPC;
            double tu = r.uniform();
            double pEll = env == 0 ? 0.6 : env == 1 ? 0.2 : 0.1;
            if (tu < pEll) g.type = r.uniform() < 0.7 ? 2 : 3;
            else if (tu < pEll + 0.2) g.type = 4;
            else g.type = r.uniform() < 0.6 ? 0 : 1;
            double logL = clampd(9.9 + 0.5 * r.normal() + (g.type == 2 && env == 0 ? 0.35 : 0) - (g.type == 4 ? 0.8 : 0), 8.0, 11.7);
            g.lum = std::pow(10.0, logL);
            g.radius = 12000 * std::pow(g.lum / 3e10, 0.45) * (g.type == 4 ? 0.6 : 1.0);
            g.normal = r.unitVector();
            g.major = glm::normalize(glm::cross(g.normal, r.unitVector()));
            g.seed = (uint32_t)r.next();
            g.tForm = g.type == 2 ? r.uniform(0.15e9, 1.2e9) : g.type == 4 ? r.uniform(0.4e9, 4e9) : r.uniform(0.25e9, 2.5e9);
            g.group = 0;
            out.push_back(g);
        }
    };
    std::vector<std::thread> pool;
    std::atomic<int> nextChunk{0};
    int nThreads = std::max(1u, std::thread::hardware_concurrency());
    for (int t = 0; t < nThreads; ++t)
        pool.emplace_back([&] { for (int c; (c = nextChunk++) < CH;) work(c); });
    for (auto& th : pool) th.join();
    int count = 0;
    for (auto& ch : chunks)
        for (auto& g : ch) {
            char name[48];
            std::snprintf(name, sizeof name, "OVG %06d", ++count);
            g.name = name;
            galaxies.push_back(std::move(g));
        }
}

dvec3 Universe::galaxyWorld(const Galaxy& g) const {
    switch (g.group) {
    case 3: return dvec3(0);
    case 2: return g.pos;
    case 1: {
        static int m31 = -1;
        if (m31 < 0) for (size_t i = 0; i < galaxies.size(); ++i) if (galaxies[i].name.find("M31") != std::string::npos) m31 = (int)i;
        double dt = time.cosmic - tJ2000;
        double s = dt < 4.5e9 ? std::pow(1 - dt / 4.5e9, 2.0 / 3.0) : 0.0;
        dvec3 m31p = galaxies[m31].pos;
        return m31p * s + (g.pos - m31p);
    }
    default: return g.pos * cosmo.scaleFactor(time.cosmic);
    }
}

double Universe::galaxyEvolution() const {
    double t = time.cosmic;
    double evo = t < tJ2000 ? 1.0 + 0.8 * (1.0 - t / tJ2000) : std::pow(t / tJ2000, -0.9);
    return evo * std::exp(-t / 3e13);
}

double Universe::galaxySFRBase() const {
    double t = time.cosmic;
    return t < tJ2000 ? 1.0 + 1.5 * (1.0 - t / tJ2000) : std::exp(-(t - tJ2000) / 3e10);
}

double Universe::galaxyBrightness(const Galaxy& g) const {
    double t = time.cosmic;
    double form = smoothstepd(g.tForm, g.tForm + 1.0e9, t);
    double evo = 1.0, death = galaxyEvolution();
    double merge = 1.0;
    if (g.group == 1 && g.name.find("M31") != std::string::npos) merge = 1.0 - smoothstepd(4.4e9, 5.0e9, t - tJ2000);
    if (g.group == 3) merge = 1.0 + milkyWayMergeFactor();
    return form * evo * death * merge;
}

double Universe::galaxySFR(const Galaxy& g) const {
    double s = galaxySFRBase();
    if (g.type == 2 || g.type == 3 || g.type == 5) s *= 0.1;
    return s;
}

double Universe::milkyWayMergeFactor() const { return smoothstepd(4.5e9, 6.5e9, time.cosmic - tJ2000); }

void Universe::generateGalacticSample() {
    Rng r(31415);
    galacticSample.reserve(opt.galaxyStars);
    for (int i = 0; i < opt.galaxyStars; ++i) {
        mw::SampledStar s = mw::sampleGalaxyStar(r, tJ2000);
        ProcStar p{(float)s.pos.x, (float)s.pos.y, (float)s.pos.z, (float)s.mass, (float)(s.birth0 / 1e9),
                   (float)(s.tEnd / 1e9), -1.0f, s.regen ? 1.0f : 0.0f};
        galacticSample.push_back(p);
    }
}

GalaxyShape Universe::galaxyShape(int idx) const {
    const Galaxy& g = galaxies[idx];
    const double mwMerge = milkyWayMergeFactor();
    GalaxyShape p;
    if (idx == 0) {   // the Milky Way (keep in sync with galaxymodel.h)
        p.arms = 4; p.pitch = 0.20944f; p.phase = (float)(U::PI - U::PI / 8); p.r0 = 8.178f; p.sharp = 3; p.ragged = 0;
        p.innerHole = 1; p.bulge = 1.5f; p.bulgeR = 0.45f; p.bulgeQ = 1; p.bar = 2.2f; p.barAngle = 2.67f; p.barLen = 1.6f;
        p.dust = 1; p.hii = 0.5f; p.morph = (float)mwMerge; p.ellQ = 0.714f;
        return p;
    }
    Rng r(g.seed ^ 0x6A1A);
    p.phase = (float)r.uniform(0, 2 * U::PI);
    p.barAngle = (float)r.uniform(0, U::PI);
    if (g.type == 0 || g.type == 1) {                       // spirals: Sa (tight, big bulge) .. Sc (open)
        double u = r.uniform();
        p.arms = u < 0.55 ? 2.0f : (u < 0.8 ? 3.0f : 4.0f);
        float open = (float)r.uniform();
        p.pitch = 0.17f + 0.25f * open;
        p.bulge = 2.2f - 1.6f * open; p.bulgeR = (float)r.uniform(0.45, 0.7);
        p.ragged = (float)r.uniform(0.1, 0.7); p.sharp = (float)r.uniform(2.5, 3.5);
        p.dust = (float)r.uniform(0.7, 1.3); p.hii = (float)r.uniform(0.4, 1.0);
        if (g.type == 1) { p.bar = (float)r.uniform(1.5, 2.8); p.barLen = (float)r.uniform(1.2, 2.0); p.innerHole = 1; p.arms = 2; }
    } else if (g.type == 3) {                               // lenticular: disc and bulge, no arms
        p.arms = 0; p.bulge = 2.5f; p.bulgeR = 0.6f; p.dust = 0.25f; p.hii = 0; p.ragged = 0;
    } else if (g.type == 2 || g.type == 5) {                // ellipticals and dwarf spheroidals
        p.morph = 1; p.ellQ = (float)r.uniform(0.55, 0.95); p.hii = 0; p.dust = 0;
    } else {                                                // irregulars
        p.irregular = 1; p.arms = 0; p.hii = 1.2f; p.dust = 0.3f;
    }
    auto has = [&](const char* k) { return g.name.find(k) != std::string::npos; };
    if (has("Whirlpool")) { p.arms = 2; p.pitch = 0.33f; p.ragged = 0.12f; p.dust = 1.5f; p.hii = 1.5f; p.bulge = 1.4f; p.sharp = 4.0f; }
    if (has("(M101)")) { p.arms = 4; p.pitch = 0.45f; p.ragged = 0.55f; p.bulge = 0.4f; p.hii = 1.4f; }
    if (has("Sombrero")) { p.arms = 0; p.ragged = 0.3f; p.bulge = 3.5f; p.bulgeR = 1.3f; p.bulgeQ = 0.75f;   // continuous dust disc
                           p.dust = 8.0f; p.diskH = 3.0f; p.diskZ = 0.2f; p.innerHole = 1; p.hii = 0.1f; }
    if (has("Andromeda")) { p.arms = 2; p.pitch = 0.13f; p.ragged = 0.35f; p.bulge = 2.0f; p.bulgeR = 0.55f; p.dust = 1.3f; p.hii = 0.6f; }
    if (has("Triangulum")) { p.arms = 2; p.pitch = 0.5f; p.ragged = 0.5f; p.bulge = 0.3f; p.hii = 2.0f; }
    if (has("Bode")) { p.arms = 2; p.pitch = 0.24f; p.ragged = 0.15f; p.bulge = 2.2f; }
    if (has("(M83)")) { p.arms = 2; p.pitch = 0.35f; p.bar = 2.2f; p.innerHole = 1; }
    if (has("NGC 1300")) { p.arms = 2; p.pitch = 0.3f; p.ragged = 0.1f; p.bar = 3.0f; p.barLen = 2.4f; p.innerHole = 1; }
    if (has("NGC 1365")) { p.arms = 2; p.bar = 2.6f; p.barLen = 2.6f; p.innerHole = 1; }
    if (has("Black Eye")) { p.dust = 3.0f; p.bulge = 1.8f; }
    if (has("Needle")) { p.arms = 2; p.pitch = 0.2f; p.bulge = 1.2f; p.dust = 1.6f; }
    if (has("Cigar")) { p.irregular = 1; p.arms = 0; p.dust = 2.0f; p.hii = 2.0f; }
    if (has("Large Magellanic")) { p.irregular = 1; p.bar = 1.5f; p.barLen = 1.8f; p.hii = 1.6f; }
    return p;
}


// Stars of other galaxies: 150 thousand to 1.5 million per galaxy depending on its luminosity
// (the Milky Way's galaxy-wide sample is 2 million). Generated on worker threads, since a big
// set takes a moment; until it is done the galaxy simply has no resolved stars.
static std::vector<ProcStar> makeGalaxyStars(GalaxyShape shape, double radius, double lum, double tForm,
                                             uint32_t seed, double tNow) {
    const double scale = radius / 15000.0;
    const int N = (int)clampd(lum / 5e10 * 1.0e6, 1.5e5, 1.5e6);
    // independent chunks (one RNG each) so the result does not depend on the thread count
    const int CH = 16, per = (N + CH - 1) / CH;
    std::vector<ProcStar> out(N);
    std::vector<std::thread> th;
    for (int c = 0; c < CH; ++c)
        th.emplace_back([&, c] {
            Rng r(hashCombine(seed ^ 0x57A25EEDull, (uint64_t)c));
            for (int k = c * per; k < std::min(N, (c + 1) * per); ++k) {
                mw::SampledStar st = mw::sampleShapedStar(r, shape, tForm, tNow);
                dvec3 p = st.pos * scale;               // galaxy-local pc
                out[k] = {(float)p.x, (float)p.y, (float)p.z, (float)st.mass, (float)(st.birth0 / 1e9),
                          (float)(st.tEnd / 1e9), -1.0f, st.regen ? 1.0f : 0.0f};
            }
        });
    for (auto& t : th) t.join();
    return out;
}

const std::vector<ProcStar>& Universe::galaxyStars(int gi, bool wait) {
    ++galStarClock_;
    auto it = galStars_.find(gi);
    if (it == galStars_.end()) {
        if (galStars_.size() >= 6) {           // forget the finished set unused the longest
            auto old = galStars_.end();
            for (auto j = galStars_.begin(); j != galStars_.end(); ++j)
                if (j->second.ready && (old == galStars_.end() || j->second.lastUse < old->second.lastUse)) old = j;
            if (old != galStars_.end()) galStars_.erase(old);
        }
        const Galaxy& g = galaxies[gi];
        it = galStars_.emplace(gi, GalStarSet{}).first;
        it->second.job = std::async(std::launch::async, makeGalaxyStars, galaxyShape(gi), g.radius, g.lum, g.tForm,
                                    g.seed, tJ2000);
    }
    GalStarSet& set = it->second;
    set.lastUse = galStarClock_;
    if (!set.ready && (wait || set.job.wait_for(std::chrono::seconds(0)) == std::future_status::ready)) {
        set.stars = set.job.get();
        set.ready = true;
    }
    return set.stars;
}

// Star names in other galaxies: "<galaxy> XX-XXX", the code a scrambled (but reversible) star index,
// so a name typed into the search finds the star again without visiting it first.
static const char* kCodeDigits = "0123456789ABCDEFGHJKLMNPQRSTUVWXYZ";
static const int64_t kCodeM = 34LL * 34 * 34 * 34 * 34, kCodeA = 16807, kCodeB = 911237;

std::string Universe::galaxyStarCode(int i) {
    int64_t k = ((int64_t)i * kCodeA + kCodeB) % kCodeM;
    std::string code;
    for (int j = 0; j < 5; ++j) { code = kCodeDigits[k % 34] + code; k /= 34; if (j == 2) code = "-" + code; }
    return code;
}

int Universe::galaxyStarIndex(const std::string& codeIn) {
    std::string code;
    for (char c : codeIn) if (c != '-') code += (char)std::toupper((unsigned char)c);
    if (code.size() != 5) return -1;
    int64_t k = 0;
    for (char c : code) {
        const char* p = std::strchr(kCodeDigits, c);
        if (!p || !c) return -1;
        k = k * 34 + (p - kCodeDigits);
    }
    // invert k = i*A + B (mod M); A is coprime to M = 2^4 * 17^4
    int64_t r0 = kCodeM, r1 = kCodeA, t0 = 0, t1 = 1;        // extended Euclid
    while (r1) { int64_t q = r0 / r1; std::tie(r0, r1) = std::make_pair(r1, r0 - q * r1); std::tie(t0, t1) = std::make_pair(t1, t0 - q * t1); }
    int64_t ainv = (t0 % kCodeM + kCodeM) % kCodeM;
    return (int)((((k - kCodeB) % kCodeM + kCodeM) % kCodeM) * ainv % kCodeM);
}

std::string Universe::galaxyShortName(int gi) const {
    // the catalogue number if the name has one: "Whirlpool Galaxy (M51)" -> "M51", "M87 (Virgo A)" -> "M87"
    const std::string& n = galaxies[gi].name;
    auto isCat = [](std::string s) {
        while (!s.empty() && s.back() == ' ') s.pop_back();
        size_t i = s.rfind("NGC", 0) == 0 ? 3 : s.rfind("IC", 0) == 0 ? 2 : s.rfind("M", 0) == 0 ? 1 : std::string::npos;
        if (i == std::string::npos) return std::string();
        if (i < s.size() && s[i] == ' ') ++i;
        if (i >= s.size()) return std::string();
        for (size_t j = i; j < s.size(); ++j) if (!std::isdigit((unsigned char)s[j])) return std::string();
        return s;
    };
    size_t lp = n.find('('), rp = n.find(')');
    if (lp != std::string::npos && rp != std::string::npos && rp > lp + 1) {
        std::string before = isCat(n.substr(0, lp)), inside = isCat(n.substr(lp + 1, rp - lp - 1));
        if (!before.empty()) return before;
        if (!inside.empty()) return inside;
    }
    return n;
}

void Universe::setLocalGalaxy(int gi) {
    if (gi == localSectors.galaxy()) return;
    localSectors = SectorManager();
    if (gi < 0) return;
    const Galaxy& g = galaxies[gi];
    localSectors.initGalaxy(tJ2000, galaxyShape(gi), g.radius / 15000.0, gi, galaxyShortName(gi), g.tForm, opt.starDensity);
}

dmat3 Universe::galaxyBasis(const Galaxy& g) const {
    return dmat3(g.major, glm::normalize(glm::cross(g.normal, g.major)), g.normal);
}

StarDesc Universe::describeGalaxyStar(int gi, int i) {
    const ProcStar& p = galaxyStars(gi, true)[i];
    StarDesc d;
    d.galaxy = gi;
    d.localPos = dvec3(p.x, p.y, p.z);
    d.seed = galaxyStarKey(gi, i);
    d.model.mass = p.mass;
    d.model.birth0 = (double)p.birth0 * 1e9;
    d.model.tEnd = (double)p.tEnd * 1e9;
    d.model.regen = p.regen > 0.5f;
    d.name = galaxyShortName(gi) + " " + galaxyStarCode(i);
    StarState st = stellar::evolve(d.model, time.cosmic, 1.0);
    d.spectral = st.phase == Phase::WhiteDwarf ? "D" : spectralLetter(st.T > 0 ? st.T : 5000);
    if (st.phase == Phase::Giant) d.spectral += " III";
    else if (st.phase == Phase::MainSequence) d.spectral += " V";
    return d;
}

// ---------------------------------------------------------------------------- generic objects
dvec3 Universe::objectWorld(const ObjRef& r) const {
    switch (r.kind) {
    case ObjRef::Star: { auto it = systems.find(r.sys); return it == systems.end() ? dvec3(0) : starWorld(it->second.star); }
    case ObjRef::Body: { auto it = systems.find(r.sys); return it == systems.end() ? dvec3(0) : bodyWorld(it->second, r.idx); }
    case ObjRef::Galaxy: return galaxyWorld(galaxies[r.idx]);
    default: return dvec3(0);
    }
}

double Universe::objectRadius(const ObjRef& r) const {
    switch (r.kind) {
    case ObjRef::Star: {
        auto it = systems.find(r.sys);
        if (it == systems.end()) return U::RSUN;
        StarState s = starState(it->second.star);
        return std::max(s.R * U::RSUN, 10 * U::KM);
    }
    case ObjRef::Body: { auto it = systems.find(r.sys); return it == systems.end() ? 1e-10 : it->second.bodies[r.idx].radius; }
    case ObjRef::Galaxy: return galaxies[r.idx].radius;
    default: return 0;
    }
}

std::string Universe::objectName(const ObjRef& r) const {
    switch (r.kind) {
    case ObjRef::Star: { auto it = systems.find(r.sys); return it == systems.end() ? "?" : it->second.star.name; }
    case ObjRef::Body: { auto it = systems.find(r.sys); return it == systems.end() ? "?" : it->second.bodies[r.idx].name; }
    case ObjRef::Galaxy: return galaxies[r.idx].name;
    default: return "";
    }
}

bool Universe::objectExists(const ObjRef& r) const {
    switch (r.kind) {
    case ObjRef::Star: { auto it = systems.find(r.sys); return it != systems.end() && starState(it->second.star).phase != Phase::Unborn; }
    case ObjRef::Body: { auto it = systems.find(r.sys); return it != systems.end() && bodyExists(it->second, r.idx); }
    case ObjRef::Galaxy: return galaxyBrightness(galaxies[r.idx]) > 0.02;
    default: return false;
    }
}

ObjRef Universe::findByName(const std::string& query, std::vector<std::pair<std::string, ObjRef>>* sugg) {
    std::string q = toLower(query);
    if (q.empty()) return {};
    std::vector<std::pair<int, std::pair<std::string, ObjRef>>> found;
    auto consider = [&](const std::string& name, ObjRef ref) {
        std::string n = toLower(name);
        int score = n == q ? 0 : n.rfind(q, 0) == 0 ? 1 : n.find(q) != std::string::npos ? 2 : -1;
        if (score >= 0) found.push_back({score * 1000 + (int)n.size(), {name, ref}});
    };
    for (size_t i = 0; i < catalog.size() && found.size() < 400; ++i) {
        ObjRef r; r.kind = ObjRef::Star; r.sys = catalogKey((int)i);
        consider(catalog[i].name, r);
    }
    // planets of the Sun and of known exoplanet hosts
    for (size_t i = 0; i < catalog.size(); ++i) {
        if (!catalog[i].hasKnownPlanets) continue;
        bool any = false;
        if (i == 0) any = true;
        else for (auto& v : exoRows_[catalog[i].name]) if (toLower(v[0]).find(q) != std::string::npos) any = true;
        if (!any) continue;
        System& s = systemForCatalog((int)i);
        for (size_t b = 0; b < s.bodies.size(); ++b) {
            ObjRef r; r.kind = ObjRef::Body; r.sys = s.key; r.idx = (int)b;
            consider(s.bodies[b].name, r);
        }
    }
    // procedural planets of catalogue stars, e.g. "vega b"
    for (size_t i = 1; i < catalog.size(); ++i) {
        if (catalog[i].hasKnownPlanets) continue;
        std::string n = toLower(catalog[i].name) + " ";
        if (q.size() <= n.size() || q.compare(0, n.size(), n) != 0) continue;
        System& s = systemForCatalog((int)i);
        for (size_t b = 0; b < s.bodies.size(); ++b) {
            ObjRef r; r.kind = ObjRef::Body; r.sys = s.key; r.idx = (int)b;
            consider(s.bodies[b].name, r);
        }
    }
    // stars (and their planets) of other galaxies by name, "<galaxy> XX-XX [letter]"
    {
        std::vector<std::string> tok;
        for (size_t p = 0; p < q.size();) {
            size_t e = q.find(' ', p);
            if (e == std::string::npos) e = q.size();
            if (e > p) tok.push_back(q.substr(p, e - p));
            p = e + 1;
        }
        for (int k = (int)tok.size() - 1; k >= 1 && k >= (int)tok.size() - 2; --k) {
            if (tok[k].size() != 6 || tok[k][2] != '-') continue;
            int idx = galaxyStarIndex(tok[k]);
            if (idx < 0) continue;
            std::string prefix;
            for (int j = 0; j < k; ++j) prefix += (j ? " " : "") + tok[j];
            for (size_t gi = 1; gi < galaxies.size(); ++gi) {
                if (toLower(galaxyShortName((int)gi)) != prefix) continue;
                if (idx >= (int)galaxyStars((int)gi, true).size()) break;
                uint64_t key = galaxyStarKey((int)gi, idx);
                System& s = ensureSystem(key, describeGalaxyStar((int)gi, idx));
                generateBodies(s);
                ObjRef r; r.kind = ObjRef::Star; r.sys = key;
                consider(s.star.name, r);
                for (size_t b = 0; b < s.bodies.size(); ++b) {
                    ObjRef rb; rb.kind = ObjRef::Body; rb.sys = key; rb.idx = (int)b;
                    consider(s.bodies[b].name, rb);
                }
                break;
            }
        }
    }
    // procedural systems visited before (Milky Way sector stars, stars of other galaxies)
    for (auto& [key, s] : systems) {
        if (s.star.catalogIdx >= 0 || found.size() >= 400) continue;
        ObjRef r; r.kind = ObjRef::Star; r.sys = key;
        consider(s.star.name, r);
        for (size_t b = 0; b < s.bodies.size(); ++b) {
            ObjRef rb; rb.kind = ObjRef::Body; rb.sys = key; rb.idx = (int)b;
            consider(s.bodies[b].name, rb);
        }
    }
    for (size_t i = 0; i < galaxies.size(); ++i) {
        if (!galaxies[i].real && q.rfind("ovg", 0) != 0) continue;
        ObjRef r; r.kind = ObjRef::Galaxy; r.idx = (int)i;
        consider(galaxies[i].name, r);
    }
    std::stable_sort(found.begin(), found.end(), [](auto& a, auto& b) { return a.first < b.first; });
    for (size_t i = 0; i < found.size(); ++i)      // a system can be found both by its code and as visited
        for (size_t j = found.size(); j-- > i + 1;)
            if (found[j].second.second == found[i].second.second) found.erase(found.begin() + j);
    if (sugg) { sugg->clear(); for (size_t i = 0; i < found.size() && i < 8; ++i) sugg->push_back(found[i].second); }
    return found.empty() ? ObjRef{} : found[0].second.second;
}

// ---------------------------------------------------------------------------- sectors
static std::vector<SectorManager::BandDef>& bandTable() {
    static std::vector<SectorManager::BandDef> b = {
        // mass range, slot density (pc^-3 at the Sun), scale height, arm contrast, visibility radius (pc)
        {0.08, 0.30, 0.060, 300, 0.2, 5},
        {0.30, 0.60, 0.025, 300, 0.2, 13},
        {0.60, 1.00, 0.009, 280, 0.3, 36},
        {1.00, 1.60, 0.005, 220, 0.4, 90},
        {1.60, 3.00, 0.0006, 120, 0.6, 230},
        {3.00, 8.00, 0.00008, 70, 0.8, 650},
        {8.00, 60.0, 0.000002, 60, 0.9, 2000},
    };
    return b;
}

const std::vector<SectorManager::BandDef>& SectorManager::bands() { return bandTable(); }

void SectorManager::setDepth(double scale) {
    // Radii above were tuned for a magnitude limit of ~7.5; a star stays visible to
    // 10^(dm/5) times the distance when the limit is dm magnitudes deeper.
    static bool done = false;
    if (done) return;
    done = true;
    for (auto& b : bandTable()) b.radius *= scale;
}

void SectorManager::initGalaxy(double tNow, const GalaxyShape& shape, double scale, int galaxy,
                               const std::string& prefix, double tForm, double dens) {
    tNow_ = tNow; density_ = dens; hyg_ = false; sun_ = dvec3(1e30);
    galaxy_ = galaxy; shape_ = shape; scale_ = scale; prefix_ = prefix; tDisk_ = tForm + 2e9;
    salt_ = splitmix64(0x10CA1ull + (uint64_t)galaxy);
    cells_.clear(); visible_.clear(); keys_.clear(); lastSig_ = 0;
}

// Star density of another galaxy, from the same shape as its volume and sampled stars: an
// exponential disc with arms and a central hole for barred spirals, a bulge of old stars, or a
// smooth spheroid (ellipticals) / loose blob (irregulars). Normalised so that a disc has the solar
// neighbourhood's densities at the Sun's equivalent radius, scaled to the galaxy's size.
double SectorManager::density(const dvec3& p, int band, bool upper) const {
    const BandDef& b = bands()[band];
    if (galaxy_ < 0) return mw::thinDiskDensityRel(p, b.hz, b.contrast) * norm_[band] * density_;
    const GalaxyShape& s = shape_;
    dvec3 q = p / (1000.0 * scale_);                    // shape kpc
    double R = std::sqrt(q.x * q.x + q.y * q.y), z = std::abs(q.z);
    bool young = b.mlo >= 1.6;
    double rho;
    if (s.morph > 0.5) {
        double r = std::sqrt(R * R + (z / s.ellQ) * (z / s.ellQ));
        rho = young ? 0.0 : 40.0 * std::exp(-r / 1.5);
    } else if (s.irregular > 0.5) {
        double r2 = R * R + (z / 0.4) * (z / 0.4);
        rho = 3.0 * std::exp(-r2 / (2 * 2.5 * 2.5));
    } else {
        double hz = b.hz / 1000.0 * s.diskZ / 0.3;
        double disc = std::exp(-(R - s.r0) / s.diskH) * std::exp(-z / hz);
        if (R > 15) disc *= std::exp(-(R - 15) / 0.8);
        if (s.innerHole > 0.5) {
            double rIn = 0.55 * s.diskH * s.innerHole;
            disc *= 0.3 + 0.7 * smoothstepd(0.5 * rIn, 1.1 * rIn, R);
        }
        if (s.arms > 0) {
            double c = b.contrast, arm;
            if (upper) arm = (1 - c) + c * 2.2;
            else {
                double phi = std::atan2(q.y, q.x), lr = std::log(std::max(R, 0.2) / s.r0);
                double ph = s.arms * (phi - lr / std::tan(s.pitch) - s.phase)
                          + s.ragged * 2.5 * std::sin(3.0 * phi + 1.7 * lr + 3.0 * s.phase);
                arm = (1 - c) + c * 2.2 * std::pow(0.5 + 0.5 * std::cos(ph), (double)s.sharp);
            }
            disc *= arm;
        }
        double rb = std::sqrt(R * R + (z / s.bulgeQ) * (z / s.bulgeQ));
        double bulge = s.bulge * 25.0 * std::exp(-rb / s.bulgeR) * (young ? 0.02 : 1.0);
        rho = disc + bulge;
    }
    // Real cores are hundreds of times denser than the solar neighbourhood; drawing that would
    // mean tens of millions of points, so the local field saturates at 6x (the glow carries the rest).
    return std::min(rho, 6.0) * b.density * density_;
}

void SectorManager::init(double tNow, double, const dvec3& sun, double dens, bool hyg) {
    tNow_ = tNow; sun_ = sun; density_ = dens; hyg_ = hyg;
    for (auto& b : bands()) norm_.push_back(b.density / mw::thinDiskDensityRel(dvec3(-mw::R0, 0, 0), b.hz, b.contrast));
}

static uint64_t cellKey(int band, int ix, int iy, int iz) {
    const int64_t off = 1 << 19;
    return ((uint64_t)band << 60) | ((uint64_t)(ix + off) << 40) | ((uint64_t)(iy + off) << 20) | (uint64_t)(iz + off);
}

void SectorManager::generate(int band, int ix, int iy, int iz, Cell& cell) {
    const BandDef& b = bands()[band];
    double cs = b.radius / 2.5;
    uint64_t key = cellKey(band, ix, iy, iz);
    Rng r(key);
    dvec3 lo(ix * cs, iy * cs, iz * cs);
    dvec3 c = lo + dvec3(cs * 0.5);
    dvec3 pm(c.x, c.y, clampd(0.0, lo.z, lo.z + cs));
    // other galaxies: bound by the point of the cell nearest the centre (densities fall outwards)
    if (galaxy_ >= 0) pm = dvec3(clampd(0.0, lo.x, lo.x + cs), clampd(0.0, lo.y, lo.y + cs), clampd(0.0, lo.z, lo.z + cs));
    double rhoMax = density(pm, band, true) * 1.6;
    if (rhoMax <= 0) return;
    int n = r.poisson(rhoMax * cs * cs * cs);
    double alpha = b.mhi <= 0.5 ? 1.3 : 2.35;
    for (int j = 0; j < n; ++j) {
        dvec3 p = lo + dvec3(r.uniform(), r.uniform(), r.uniform()) * cs;
        double rho = density(p, band, false);
        double accept = r.uniform();
        double mass = mw::sampleSalpeter(r, b.mlo, b.mhi, alpha);
        double life = stellar::totalLife(mass);
        StarModel m; m.mass = mass;
        double u1 = r.uniform(), u2 = r.uniform(), u3 = r.uniform();
        if (life < 3e9) {
            m.regen = true;
            m.birth0 = (galaxy_ >= 0 ? tDisk_ : mw::T_DISK) + u1 * life * 1.05;
            m.tEnd = tNow_ + std::min(-std::log(std::max(u2, 1e-9)) * 3e10, 2e11);
        } else {
            m.birth0 = u2 < 0.85 ? mixd(mw::T_DISK * 0.6, tNow_, u3) : mixd(tNow_, tNow_ + 3e10, u3);
            m.tEnd = m.birth0;
        }
        if (accept > rho / rhoMax) continue;
        // Do not duplicate the real catalogue near the Sun.
        double d = glm::length(p - sun_);
        if (d < (hyg_ ? 25.0 : 5.0)) continue;
        StarState st = stellar::evolve(m, tNow_, 1.0);
        if (st.L > 0) {
            double mag = 4.74 - 2.5 * std::log10(st.L) + 5 * std::log10(d / 10);
            if (mag < (hyg_ ? 7.5 : 3.5)) continue;
        }
        cell.stars.push_back({(float)p.x, (float)p.y, (float)p.z, (float)mass, (float)(m.birth0 / 1e9),
                              (float)(m.tEnd / 1e9), (float)band, m.regen ? 1.0f : 0.0f});
    }
}

bool SectorManager::update(const dvec3& cam) {
    std::vector<uint64_t> needed;
    std::vector<std::array<int, 4>> missing;       // band, x, y, z of cells to generate
    uint64_t sig = 0;
    const auto& bs = bands();
    for (int bi = 0; bi < (int)bs.size(); ++bi) {
        double cs = bs[bi].radius / 2.5;
        int cx = (int)std::floor(cam.x / cs), cy = (int)std::floor(cam.y / cs), cz = (int)std::floor(cam.z / cs);
        int R = 4;
        for (int x = cx - R; x <= cx + R; ++x)
            for (int y = cy - R; y <= cy + R; ++y)
                for (int z = cz - R; z <= cz + R; ++z) {
                    dvec3 c((x + 0.5) * cs, (y + 0.5) * cs, (z + 0.5) * cs);
                    if (glm::length(c - cam) > bs[bi].radius + 0.87 * cs) continue;
                    uint64_t k = cellKey(bi, x, y, z);
                    needed.push_back(k);
                    sig += splitmix64(k);
                    if (!cells_.count(k)) missing.push_back({bi, x, y, z});
                }
    }
    // new cells are independent: generate them on all cores (a whole neighbourhood at once on
    // arrival would otherwise stall for a second or two)
    if (!missing.empty()) {
        std::vector<Cell> made(missing.size());
        std::atomic<size_t> next{0};
        auto work = [&] { for (size_t i; (i = next++) < missing.size();) generate(missing[i][0], missing[i][1], missing[i][2], missing[i][3], made[i]); };
        unsigned nt = missing.size() < 8 ? 1u : std::max(1u, std::min(16u, std::thread::hardware_concurrency()));
        std::vector<std::thread> th;
        for (unsigned t = 1; t < nt; ++t) th.emplace_back(work);
        work();
        for (auto& t : th) t.join();
        for (size_t i = 0; i < missing.size(); ++i)
            cells_[cellKey(missing[i][0], missing[i][1], missing[i][2], missing[i][3])] = std::move(made[i]);
    }
    if (sig == lastSig_ && !visible_.empty()) return false;
    lastSig_ = sig;
    std::unordered_set<uint64_t> keep(needed.begin(), needed.end());
    for (auto it = cells_.begin(); it != cells_.end();) {
        if (!keep.count(it->first)) it = cells_.erase(it); else ++it;
    }
    visible_.clear(); keys_.clear();
    for (uint64_t k : needed) {
        auto& c = cells_[k];
        for (size_t j = 0; j < c.stars.size(); ++j) {
            visible_.push_back(c.stars[j]);
            keys_.push_back(hashCombine(k ^ salt_, j) | (1ull << 63));
        }
    }
    return true;
}

StarDesc SectorManager::describe(size_t i) const {
    const ProcStar& p = visible_[i];
    StarDesc d;
    d.seed = keys_[i];
    d.corotPos = dvec3(p.x, p.y, p.z);
    if (galaxy_ >= 0) { d.galaxy = galaxy_; d.localPos = d.corotPos; d.corotPos = dvec3(0); }
    d.model.mass = p.mass;
    d.model.birth0 = (double)p.birth0 * 1e9;
    d.model.tEnd = (double)p.tEnd * 1e9;
    d.model.regen = p.regen > 0.5f;
    static const char* digits = "0123456789ABCDEFGHJKLMNPQRSTUVWXYZ";
    std::string code;
    uint64_t k = d.seed;
    for (int j = 0; j < 7; ++j) { code += digits[k % 34]; k /= 34; if (j == 2) code += '-'; }
    d.name = (prefix_.empty() ? "" : prefix_ + " ") + "OV " + std::to_string((int)p.band) + "-" + code;
    StarState st = stellar::evolve(d.model, tNow_, 1.0);
    d.spectral = st.phase == Phase::WhiteDwarf ? "D" : spectralLetter(st.T > 0 ? st.T : 5000);
    if (st.phase == Phase::Giant) d.spectral += " III";
    else if (st.phase == Phase::MainSequence) d.spectral += " V";
    return d;
}
