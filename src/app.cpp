#include "app.h"
#include "galaxymodel.h"
#include <GL/glew.h>
#include <iostream>
#include <cstdio>
#include <cstring>
#include <ctime>

static const double kRates[] = {1.0 / U::YEAR_S, 60.0 / U::YEAR_S, 600.0 / U::YEAR_S, 3600.0 / U::YEAR_S,
                                6 * 3600.0 / U::YEAR_S, 1.0 / 365.25, 7.0 / 365.25, 30.0 / 365.25, 1.0, 10.0, 100.0, 1e3,
                                1e4, 1e5, 1e6, 1e7, 1e8, 1e9, 1e10, 1e11, 1e12};
static const int kNumRates = sizeof(kRates) / sizeof(kRates[0]);
static const double kLogRates[] = {0.05, 0.1, 0.25, 0.5, 1.0, 2.0, 4.0};
static const int kNumLog = 7;
static const double kTimelineMin = -51.0, kTimelineMax = 102.0;   // log10(years)

static const char* const* glareNames() {
    static const char* n[] = {"soft round glow", "four spikes (reflector telescope)", "six spikes (JWST)",
                              "camera-lens sunstar", "human-eye glare", "Airy rings"};
    return n;
}
static const char* const* glareKeys() {
    static const char* k[] = {"round", "cross", "jwst", "lens", "eye", "airy"};
    return k;
}

static dquat lookRotation(const dvec3& fwd, const dvec3& upHint) {
    dvec3 f = glm::normalize(fwd);
    dvec3 r = glm::cross(f, upHint);
    if (glm::length(r) < 1e-9) r = glm::cross(f, dvec3(1, 0, 0));
    r = glm::normalize(r);
    dvec3 u = glm::cross(r, f);
    return glm::quat_cast(dmat3(r, u, -f));
}

App::~App() {
    if (ctx_) SDL_GL_DeleteContext(ctx_);
    if (win_) SDL_DestroyWindow(win_);
    SDL_Quit();
}

bool App::init(int argc, char** argv) {
    Options o;
#ifdef DEEPTIME_DATA_DIR
    o.dataDir = DEEPTIME_DATA_DIR;
#endif
    {
        FILE* f = std::fopen("data/stars.csv", "r");
        if (f) { std::fclose(f); o.dataDir = "data"; }
    }
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        auto next = [&]() { return i + 1 < argc ? std::string(argv[++i]) : std::string(); };
        if (a == "--stars") o.galaxyStars = std::atoi(next().c_str());
        else if (a == "--galaxies") o.galaxies = std::atoi(next().c_str());
        else if (a == "--density") o.starDensity = std::atof(next().c_str());
        else if (a == "--depth") o.sectorDepth = std::atof(next().c_str());
        else if (a == "--data") o.dataDir = next();
        else if (a == "--size") { std::string s = next(); std::sscanf(s.c_str(), "%dx%d", &w_, &h_); sizeGiven_ = true; }
        else if (a == "--windowed") fullscreen_ = false;
        else if (a == "--shot") shotPath_ = next();
        else if (a == "--frames") shotFrames_ = std::atoi(next().c_str());
        else if (a == "--goto") gotoName_ = next();
        else if (a == "--keys") startKeys_ = next();
        else if (a == "--click") clickArg_ = next();
        else if (a == "--look") lookName_ = next();
        else if (a == "--zoom") zoomGoal_ = std::atof(next().c_str());
        else if (a == "--sunward") sunward_ = true;
        else if (a == "--nightward") sunward_ = true, nightward_ = true;
        else if (a == "--series") series_ = std::atoi(next().c_str());
        else if (a == "--weather-seed") { std::string v = next(); weatherSeed_ = vec3(0); hasWeatherSeed_ = std::sscanf(v.c_str(), "%f,%f,%f", &weatherSeed_.x, &weatherSeed_.y, &weatherSeed_.z) >= 1; }
        else if (a == "--pos-mly") { std::string v = next(); std::sscanf(v.c_str(), "%lf,%lf,%lf", &startPos_.x, &startPos_.y, &startPos_.z); hasStartPos_ = true; }
        else if (a == "--time") startTime_ = std::atof(next().c_str()), hasStartTime_ = true;
        else if (a == "--hidden") hidden_ = true;
        else if (a == "--msaa") msaaReq_ = std::atoi(next().c_str());
        else if (a == "--fxaa") fxaaReq_ = true;
        else if (a == "--no-vsync") vsync_ = false;
        else if (a == "--no-bloom") rs_.bloom = false;
        else if (a == "--no-autoexp") rs_.autoExposure = false;
        else if (a == "--glare") {
            std::string v = next();
            for (int k = 0; k < 6; ++k) if (v == glareKeys()[k]) rs_.glareStyle = k;
        }
        else if (a == "--bloom") rs_.bloomStrength = (float)std::atof(next().c_str());
        else if (a == "--no-aa") { msaaReq_ = 1; fxaaReq_ = false; }
        else if (a == "--help" || a == "-h") {
            std::cout << "deeptime-cosmos [--stars N] [--galaxies N] [--density X] [--depth X] [--data DIR] [--size WxH] [--windowed]\n"
                         "         [--goto NAME] [--look NAME] [--time YEARS_FROM_NOW] [--keys KEYS] [--click X,Y[,go]]\n"
                         "         [--shot FILE.ppm] [--frames N] [--hidden] [--msaa 1|2|4|8] [--fxaa] [--no-aa]\n"
                         "         [--depth X] [--bloom STRENGTH] [--no-bloom] [--no-autoexp] [--no-vsync]\n"
                         "         [--glare round|cross|jwst|lens|eye|airy] [--zoom F] [--sunward]\n"
                         "         [--weather-seed X,Y,Z]\n";
            return false;
        }
    }
    if (SDL_Init(SDL_INIT_VIDEO) != 0) { std::cerr << "SDL_Init: " << SDL_GetError() << "\n"; return false; }
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
    int versions[][2] = {{4, 5}, {4, 1}, {3, 3}};
    for (auto& v : versions) {
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, v[0]);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, v[1]);
        win_ = SDL_CreateWindow("Deeptime Cosmos", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, w_, h_,
                                SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI | (hidden_ ? SDL_WINDOW_HIDDEN : 0));
        if (!win_) continue;
        ctx_ = SDL_GL_CreateContext(win_);
        if (ctx_) break;
        SDL_DestroyWindow(win_); win_ = nullptr;
    }
    if (!ctx_) { std::cerr << "Could not create an OpenGL 3.3+ context: " << SDL_GetError() << "\n"; return false; }
    if (hidden_ || sizeGiven_) fullscreen_ = false;
    if (fullscreen_) SDL_SetWindowFullscreen(win_, SDL_WINDOW_FULLSCREEN_DESKTOP);
    SDL_GL_SetSwapInterval(vsync_ ? 1 : 0);
    glewExperimental = GL_TRUE;
    if (glewInit() != GLEW_OK) { std::cerr << "glewInit failed\n"; return false; }
    glGetError();
    std::cout << "OpenGL " << glGetString(GL_VERSION) << " on " << glGetString(GL_RENDERER) << "\n";
    SDL_GL_GetDrawableSize(win_, &w_, &h_);

    u_.init(o);
    r_.init(w_, h_);
    r_.setAntialiasing(msaaReq_, fxaaReq_);
    if (hasWeatherSeed_) { r_.setCloudSeed(weatherSeed_); std::cout << "Weather seed set from the command line\n"; }
    std::cout << "Anti-aliasing: MSAA " << r_.msaa() << "x (max " << r_.maxSamples() << "x), FXAA " << (r_.fxaa() ? "on" : "off") << "\n";
    ui_.init();

    // Start above the Solar System, looking at the Sun, with Earth selected.
    ObjRef sun; sun.kind = ObjRef::Star; sun.sys = Universe::catalogKey(0);
    setAnchor(sun);
    dmat3 ecl = frames::eclipticToGalactic();
    dvec3 eclN = ecl[2], eclX = ecl[0];
    cam_.offset = glm::normalize(eclN * 0.55 + eclX * 1.0) * 6.0 * U::AU;
    cam_.orient = lookRotation(-cam_.offset, eclN);
    ObjRef earth = u_.findByName("Earth");
    select(earth);
    toast("Welcome to Deeptime Cosmos - press F1 for controls");
    if (hasStartTime_) u_.setTimeCosmic(u_.tJ2000 + startTime_);   // before any camera placement
    for (char c : startKeys_) {
        SDL_Keysym k{}; k.sym = (SDL_Keycode)c;
        if (c == 'P') { paused_ = true; continue; }
        handleKey(k);
    }
    if (!gotoName_.empty()) {
        ObjRef r = u_.findByName(gotoName_);
        if (r.valid()) {
            select(r);
            if (sunward_ && r.kind == ObjRef::Body) {
                // start on the line from the body towards its star, so the lit side faces us
                setAnchor(r);
                System* s = u_.system(r.sys);
                dvec3 toStar = glm::normalize(u_.starWorld(s->star) - u_.objectWorld(r));
                if (nightward_) toStar = -toStar;
                dvec3 side = glm::normalize(glm::cross(toStar, dvec3(0, 0, 1)));
                cam_.offset = glm::normalize(toStar + (nightward_ ? 0.05 : 0.25) * side) * glm::length(cam_.offset);
                cam_.orient = lookRotation(-cam_.offset, dvec3(0, 0, 1));
            }
            gotoObject(r); cam_.flightDur = 0.05;
        }
        else std::cerr << "--goto: nothing named " << gotoName_ << "\n";
    }
    if (hasStartPos_) {
        cam_.anchor = {};
        cam_.offset = startPos_ * 1e6 * U::LY;
        cam_.orient = lookRotation(-cam_.offset, dvec3(0, 0, 1));
    }
    if (!lookName_.empty()) {
        ObjRef r = u_.findByName(lookName_);
        if (r.valid()) { select(r); cam_.orient = lookRotation(u_.objectWorld(r) - camWorld(), cam_.orient * dvec3(0, 1, 0)); }
    }
    return true;
}

void App::toggleFullscreen() {
    fullscreen_ = !fullscreen_;
    if (fullscreen_) {
        SDL_SetWindowFullscreen(win_, SDL_WINDOW_FULLSCREEN_DESKTOP);
    } else {
        // back to a centred window at 3/4 of the screen
        SDL_SetWindowFullscreen(win_, 0);
        SDL_DisplayMode dm;
        if (SDL_GetDesktopDisplayMode(SDL_GetWindowDisplayIndex(win_), &dm) == 0)
            SDL_SetWindowSize(win_, dm.w * 3 / 4, dm.h * 3 / 4);
        SDL_SetWindowPosition(win_, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);
    }
    SDL_GL_GetDrawableSize(win_, &w_, &h_);
    r_.resize(w_, h_);
}

// ---------------------------------------------------------------------------- anchors / selection
dvec3 App::anchorWorld() const {
    if (!cam_.anchor.valid()) return dvec3(0);
    return u_.objectWorld(cam_.anchor);
}

void App::setAnchor(const ObjRef& r) {
    if ((r.kind == ObjRef::Star || r.kind == ObjRef::Body) && !u_.system(r.sys) && r.sys >= 1 && r.sys <= u_.catalog.size())
        u_.systemForCatalog((int)r.sys - 1);
    dvec3 world = camWorld();
    cam_.anchor = r;
    cam_.offset = world - anchorWorld();
}

void App::select(const ObjRef& r) {
    if ((r.kind == ObjRef::Star || r.kind == ObjRef::Body) && !u_.system(r.sys) && r.sys >= 1 && r.sys <= u_.catalog.size())
        u_.systemForCatalog((int)r.sys - 1);
    selected_ = r;
    rs_.selected = r;
}

void App::gotoObject(const ObjRef& r) {
    if (!r.valid()) return;
    setAnchor(r);
    double rad = u_.objectRadius(r);
    double goal;
    if (r.kind == ObjRef::Galaxy) goal = rad * 2.8;
    else if (r.kind == ObjRef::Star) goal = std::max(rad * 8, 0.02 * U::AU);
    else goal = rad * 4;
    goal *= zoomGoal_;
    double d = glm::length(cam_.offset);
    if (d < 1e-30) { cam_.offset = -dvec3(cam_.orient * dvec3(0, 0, -1)) * goal; d = goal; }
    cam_.flying = true;
    cam_.flightT = 0;
    cam_.fromDist = d;
    cam_.toDist = goal;
    cam_.flightDir = cam_.offset / d;
    cam_.fromQ = cam_.orient;
    cam_.toQ = lookRotation(-cam_.flightDir, cam_.orient * dvec3(0, 1, 0));
    cam_.flightDur = clampd(1.5 + 0.12 * std::abs(std::log10(d / goal)), 1.5, 5.0);
}

// ---------------------------------------------------------------------------- time
double App::rateYearsPerSec() const { return kRates[rateIdx_] * dir_; }

std::string App::rateString() const {
    if (paused_) return "PAUSED";
    if (logMode_) {
        char b[64];
        std::snprintf(b, sizeof b, "%s x10^%.2g per second (log)", dir_ > 0 ? "forward" : "backward", kLogRates[logIdx_]);
        return b;
    }
    return std::string(dir_ > 0 ? "+" : "-") + formatDuration(kRates[rateIdx_]) + " / s";
}

std::string App::dateString() const {
    double y = u_.time.j2000;
    if (std::abs(y) < 6000) {
        double jd = 2451545.0 + y * 365.25;
        double Z = std::floor(jd + 0.5), F = jd + 0.5 - Z, A;
        if (Z < 2299161) A = Z;
        else { double al = std::floor((Z - 1867216.25) / 36524.25); A = Z + 1 + al - std::floor(al / 4); }
        double B = A + 1524, C = std::floor((B - 122.1) / 365.25), D = std::floor(365.25 * C), E = std::floor((B - D) / 30.6001);
        double day = B - D - std::floor(30.6001 * E) + F;
        int month = (int)(E < 14 ? E - 1 : E - 13);
        long year = (long)(month > 2 ? C - 4716 : C - 4715);
        int d = (int)day;
        double fr = (day - d) * 24;
        int hh = (int)fr, mm = (int)((fr - hh) * 60), ss = (int)(((fr - hh) * 60 - mm) * 60);
        char b[96];
        std::snprintf(b, sizeof b, "%s%04ld-%02d-%02d %02d:%02d:%02d UT", year <= 0 ? "Year " : "", year, month, d, hh, mm, ss);
        return b;
    }
    char b[96];
    double year = 2000.0 + y;
    if (std::abs(year) < 1e9) std::snprintf(b, sizeof b, "Year %.0f", year);
    else std::snprintf(b, sizeof b, "Year %.4e", year);
    return b;
}

void App::jumpTo(double t, const char* what) {
    u_.setTimeCosmic(t);
    toast(std::string("Jumped to: ") + what);
}

// ---------------------------------------------------------------------------- events
void App::handleKey(const SDL_Keysym& k) {
    bool shift = k.mod & KMOD_SHIFT;
    double tNow = u_.tJ2000;
    switch (k.sym) {
    case SDLK_ESCAPE: if (showHelp_) showHelp_ = false; else if (selected_.valid()) select({}); else running_ = false; break;
    case SDLK_F1: case SDLK_h: if (k.sym == SDLK_h && !shift) { ObjRef e = u_.findByName("Earth"); select(e); gotoObject(e); } else showHelp_ = !showHelp_; break;
    case SDLK_SPACE: paused_ = !paused_; break;
    case SDLK_F2:
        r_.setAntialiasing(r_.msaa(), !r_.fxaa());
        toast(std::string("FXAA ") + (r_.fxaa() ? "on" : "off"));
        break;
    case SDLK_F6:
        rs_.glareStyle = (rs_.glareStyle + 1) % 6;
        toast(std::string("Star glare: ") + glareNames()[rs_.glareStyle]);
        break;
    case SDLK_F4:
        rs_.bloom = !rs_.bloom;
        toast(std::string("Bloom ") + (rs_.bloom ? "on" : "off"));
        break;
    case SDLK_F5:
        rs_.autoExposure = !rs_.autoExposure;
        toast(std::string("Automatic exposure ") + (rs_.autoExposure ? "on" : "off"));
        break;
    case SDLK_F3: {
        int next = r_.msaa() >= std::min(8, r_.maxSamples()) ? 1 : r_.msaa() * 2;
        r_.setAntialiasing(next, r_.fxaa());
        toast(r_.msaa() > 1 ? "MSAA " + std::to_string(r_.msaa()) + "x" : std::string("MSAA off"));
        break;
    }
    case SDLK_j: dir_ = -dir_; toast(dir_ > 0 ? "Time runs forward" : "Time runs backward"); break;
    case SDLK_l: case SDLK_PERIOD:
        if (logMode_) logIdx_ = std::min(logIdx_ + 1, kNumLog - 1); else rateIdx_ = std::min(rateIdx_ + 1, kNumRates - 1);
        paused_ = false; break;
    case SDLK_k: case SDLK_COMMA:
        if (logMode_) logIdx_ = std::max(logIdx_ - 1, 0); else rateIdx_ = std::max(rateIdx_ - 1, 0);
        paused_ = false; break;
    case SDLK_t: logMode_ = !logMode_; toast(logMode_ ? "Logarithmic time travel" : "Linear time"); break;
    case SDLK_n: {
        double unixNow = (double)std::time(nullptr);
        u_.setTimeJ2000((unixNow - 946728000.0) / U::YEAR_S);
        logMode_ = false; rateIdx_ = 0; dir_ = 1;
        toast("Now (real time)");
        break;
    }
    case SDLK_b:
        u_.setTimeCosmic(5.4e-44 / U::YEAR_S);
        logMode_ = true; logIdx_ = 4; dir_ = 1; paused_ = false;
        toast("The Big Bang. Time flows logarithmically: press K/L to change speed, T for linear");
        break;
    case SDLK_1: jumpTo(5.4e-44 / U::YEAR_S, "Planck time"); logMode_ = true; break;
    case SDLK_2: jumpTo(200.0 / U::YEAR_S * 1.0, "Big Bang nucleosynthesis"); logMode_ = true; break;
    case SDLK_3: jumpTo(3.0e5, "just before recombination"); break;
    case SDLK_4: jumpTo(2.0e8, "Cosmic Dawn - the first stars"); break;
    case SDLK_5: jumpTo(1.5e9, "a young Milky Way"); break;
    case SDLK_6: jumpTo(tNow - 4.568e9 + 3e5, "birth of the Solar System"); break;
    case SDLK_7: { double unixNow = (double)std::time(nullptr); u_.setTimeJ2000((unixNow - 946728000.0) / U::YEAR_S); toast("Now"); break; }
    case SDLK_8: jumpTo(tNow + 4.6e9, "Milky Way - Andromeda collision"); break;
    case SDLK_9: jumpTo(tNow + 7.3e9, "the Sun as a red giant"); break;
    case SDLK_0: jumpTo(1e13, "the late stelliferous era"); break;
    case SDLK_g: if (selected_.valid()) gotoObject(selected_); break;
    case SDLK_c:
        if (selected_.valid()) {
            dvec3 d = u_.objectWorld(selected_) - camWorld();
            if (glm::length(d) > 0) { cam_.flying = true; cam_.flightT = 0; cam_.flightDur = 1.0;
                cam_.fromDist = cam_.toDist = glm::length(cam_.offset); cam_.flightDir = cam_.fromDist > 0 ? cam_.offset / cam_.fromDist : dvec3(0, 0, 1);
                cam_.fromQ = cam_.orient; cam_.toQ = lookRotation(d, cam_.orient * dvec3(0, 1, 0)); }
        }
        break;
    case SDLK_x: setAnchor({}); toast("Camera detached (fixed in space)"); break;
    case SDLK_o: rs_.orbits = !rs_.orbits; toast(rs_.orbits ? "Orbits on" : "Orbits off"); break;
    case SDLK_u: showHud_ = !showHud_; if (showHud_) toast("HUD on (U hides it)"); break;
    case SDLK_F11: toggleFullscreen(); break;
    case SDLK_TAB: showLabels_ = !showLabels_; break;
    case SDLK_i: showInfo_ = !showInfo_; break;
    case SDLK_m: rs_.showGlow = !rs_.showGlow; toast(rs_.showGlow ? "Galactic glow on" : "Galactic glow off"); break;
    case SDLK_RIGHTBRACKET: rs_.magLimit = std::min(rs_.magLimit + 0.5f, 16.0f); toast("Star magnitude limit " + formatSci(rs_.magLimit, 3)); break;
    case SDLK_LEFTBRACKET: rs_.magLimit = std::max(rs_.magLimit - 0.5f, 0.0f); toast("Star magnitude limit " + formatSci(rs_.magLimit, 3)); break;
    case SDLK_EQUALS: case SDLK_PLUS: rs_.exposure *= 1.25f; break;
    case SDLK_MINUS: rs_.exposure /= 1.25f; break;
    case SDLK_SEMICOLON: rs_.glowGain /= 1.3f; break;
    case SDLK_QUOTE: rs_.glowGain *= 1.3f; break;
    case SDLK_RETURN: case SDLK_SLASH:
        if (k.sym == SDLK_RETURN && (k.mod & KMOD_ALT)) { toggleFullscreen(); break; }
        searching_ = true; search_.clear(); sugg_.clear(); suggIdx_ = 0; SDL_StartTextInput(); break;
    default: break;
    }
}

void App::handleEvent(const SDL_Event& e) {
    switch (e.type) {
    case SDL_QUIT: running_ = false; break;
    case SDL_WINDOWEVENT:
        if (e.window.event == SDL_WINDOWEVENT_SIZE_CHANGED) { SDL_GL_GetDrawableSize(win_, &w_, &h_); r_.resize(w_, h_); }
        break;
    case SDL_TEXTINPUT:
        if (searching_) { search_ += e.text.text; u_.findByName(search_, &sugg_); suggIdx_ = 0; }
        break;
    case SDL_KEYDOWN:
        if (searching_) {
            auto sym = e.key.keysym.sym;
            if (sym == SDLK_ESCAPE) { searching_ = false; SDL_StopTextInput(); }
            else if (sym == SDLK_BACKSPACE) { if (!search_.empty()) search_.pop_back(); u_.findByName(search_, &sugg_); suggIdx_ = 0; }
            else if (sym == SDLK_DOWN) suggIdx_ = std::min(suggIdx_ + 1, (int)sugg_.size() - 1);
            else if (sym == SDLK_UP) suggIdx_ = std::max(suggIdx_ - 1, 0);
            else if (sym == SDLK_RETURN || sym == SDLK_KP_ENTER) {
                if (!sugg_.empty()) {
                    ObjRef r = sugg_[std::max(0, suggIdx_)].second;
                    select(r); gotoObject(r);
                    toast("Flying to " + u_.objectName(r));
                } else toast("Nothing found for \"" + search_ + "\"");
                searching_ = false; SDL_StopTextInput();
            }
            break;
        }
        handleKey(e.key.keysym);
        break;
    case SDL_MOUSEBUTTONDOWN:
        mx_ = downX_ = e.button.x * w_ / std::max(1, [&] { int ww, hh; SDL_GetWindowSize(win_, &ww, &hh); return ww; }());
        my_ = downY_ = e.button.y * h_ / std::max(1, [&] { int ww, hh; SDL_GetWindowSize(win_, &ww, &hh); return hh; }());
        dragged_ = false;
        if (e.button.button == SDL_BUTTON_LEFT) {
            lmb_ = true;
            if (showHud_ && my_ > h_ - 46 && my_ < h_ - 14) timelineDrag_ = true;
        }
        if (e.button.button == SDL_BUTTON_RIGHT) rmb_ = true;
        break;
    case SDL_MOUSEBUTTONUP:
        if (e.button.button == SDL_BUTTON_LEFT) {
            lmb_ = false;
            if (timelineDrag_) { timelineDrag_ = false; break; }
            if (!dragged_) {
                ObjRef r = pick(mx_, my_);
                Uint32 now = SDL_GetTicks();
                if (r.valid() && r == selected_ && now - lastClick_ < 400) gotoObject(r);
                else select(r);
                lastClick_ = now;
            }
        }
        if (e.button.button == SDL_BUTTON_RIGHT) rmb_ = false;
        break;
    case SDL_MOUSEMOTION: {
        int ww, hh; SDL_GetWindowSize(win_, &ww, &hh);
        int x = e.motion.x * w_ / std::max(ww, 1), y = e.motion.y * h_ / std::max(hh, 1);
        double dx = x - mx_, dy = y - my_;
        mx_ = x; my_ = y;
        if (std::abs(x - downX_) + std::abs(y - downY_) > 3) dragged_ = true;
        if (timelineDrag_) break;
        double k = cam_.fovY / h_;
        if (lmb_) {
            dvec3 up = cam_.orient * dvec3(0, 1, 0), right = cam_.orient * dvec3(1, 0, 0);
            dquat q = glm::angleAxis(dx * k, up) * glm::angleAxis(dy * k, right);
            cam_.orient = glm::normalize(q * cam_.orient);
            cam_.flying = false;
        } else if (rmb_) {
            dvec3 up = cam_.orient * dvec3(0, 1, 0), right = cam_.orient * dvec3(1, 0, 0);
            dquat q = glm::angleAxis(-dx * k * 2, up) * glm::angleAxis(-dy * k * 2, right);
            cam_.offset = q * cam_.offset;
            cam_.orient = glm::normalize(q * cam_.orient);
            cam_.flying = false;
        }
        break;
    }
    case SDL_MOUSEWHEEL: {
        double steps = e.wheel.preciseY != 0 ? e.wheel.preciseY : e.wheel.y;
        cam_.flying = false;
        if (cam_.anchor.valid()) {
            double R = u_.objectRadius(cam_.anchor);
            double d = glm::length(cam_.offset);
            double alt = std::max(d - R * (cam_.anchor.kind == ObjRef::Galaxy ? 0 : 1), R * 0.001);
            alt *= std::pow(0.8, steps);
            double nd = (cam_.anchor.kind == ObjRef::Galaxy ? 0 : R) + alt;
            if (d > 0) cam_.offset *= nd / d;
        } else {
            cam_.offset += dvec3(cam_.orient * dvec3(0, 0, -1)) * refDist_ * 0.2 * steps;
        }
        break;
    }
    default: break;
    }
}

// ---------------------------------------------------------------------------- picking
ObjRef App::pick(int x, int y) {
    vec2 m((float)x, (float)y);
    ObjRef best;
    double bestScore = 1e30;
    auto consider = [&](const ObjRef& r, const dvec3& world, double radiusPx, double bright) {
        vec2 p;
        if (!view_.project(world, p)) return;
        double d = glm::length(p - m);
        double hit = std::max(radiusPx, 7.0);
        if (d > hit) return;
        double score = d - 4.0 * std::log10(std::max(bright, 1e-6)) - (radiusPx > 7 ? 30 : 0);
        if (score < bestScore) { bestScore = score; best = r; }
    };
    for (uint64_t key : active_) {
        System* s = u_.system(key);
        if (!s) continue;
        for (size_t b = 0; b < s->bodies.size(); ++b) {
            if (!u_.bodyExists(*s, (int)b)) continue;
            dvec3 w = u_.bodyWorld(*s, (int)b);
            double px = s->bodies[b].radius / glm::length(w - view_.camWorld) * view_.focalPx;
            ObjRef r; r.kind = ObjRef::Body; r.sys = key; r.idx = (int)b;
            consider(r, w, px, 30.0);
        }
    }
    const dmat3 R = u_.corotToWorld();
    for (size_t i = 0; i < u_.catalog.size() && i < r_.catalogBright.size(); ++i) {
        if (r_.catalogBright[i] < 0.05f) continue;
        ObjRef r; r.kind = ObjRef::Star; r.sys = Universe::catalogKey((int)i);
        dvec3 w = R * u_.catalogCorot((int)i);
        StarState st = stellar::evolve(u_.catalog[i].model, u_.time.cosmic, u_.flashDur);
        double px = st.R * U::RSUN / glm::length(w - view_.camWorld) * view_.focalPx;
        consider(r, w, px, r_.catalogBright[i]);
    }
    // procedural stars near the cursor
    const auto& ss = u_.sectors.stars();
    const auto& bands = SectorManager::bands();
    int bestSector = -1; double bestSectorScore = 1e30;
    for (size_t i = 0; i < ss.size(); ++i) {
        dvec3 w = R * dvec3(ss[i].x, ss[i].y, ss[i].z);
        vec2 p;
        if (!view_.project(w, p) || glm::length(p - m) > 9) continue;
        StarModel mdl; mdl.mass = ss[i].mass; mdl.birth0 = ss[i].birth0 * 1e9; mdl.tEnd = ss[i].tEnd * 1e9; mdl.regen = ss[i].regen > 0.5f;
        StarState st = stellar::evolve(mdl, u_.time.cosmic, u_.flashDur);
        if (st.L <= 0) continue;
        double d = glm::length(w - view_.camWorld);
        if (d > bands[(int)ss[i].band].radius) continue;
        double mag = 4.74 - 2.5 * std::log10(st.L) + 5 * std::log10(std::max(d, 1e-12) / 10);
        double b = std::pow(10.0, -0.4 * (mag - rs_.magLimit));
        if (b < 0.05) continue;
        double sc = glm::length(p - m) - 4.0 * std::log10(b);
        if (sc < bestSectorScore) { bestSectorScore = sc; bestSector = (int)i; }
    }
    if (bestSector >= 0 && bestSectorScore < bestScore) {
        uint64_t key = u_.sectors.starKey(bestSector);
        System& sys = u_.ensureSystem(key, u_.sectors.describe(bestSector));
        u_.generateBodies(sys);
        best = ObjRef{}; best.kind = ObjRef::Star; best.sys = key;
        bestScore = bestSectorScore;
    }
    // sector stars around the camera inside another galaxy
    if (int lg = u_.localSectors.galaxy(); lg >= 0) {
        const Galaxy& g = u_.galaxies[lg];
        dvec3 c = u_.galaxyWorld(g);
        dmat3 B = u_.galaxyBasis(g);
        const auto& ls = u_.localSectors.stars();
        int bi = -1; double bsc = 1e30;
        for (size_t i = 0; i < ls.size(); ++i) {
            dvec3 w = c + B * dvec3(ls[i].x, ls[i].y, ls[i].z);
            vec2 p;
            if (!view_.project(w, p) || glm::length(p - m) > 9) continue;
            StarModel mdl; mdl.mass = ls[i].mass; mdl.birth0 = ls[i].birth0 * 1e9; mdl.tEnd = ls[i].tEnd * 1e9; mdl.regen = ls[i].regen > 0.5f;
            StarState st = stellar::evolve(mdl, u_.time.cosmic, u_.flashDur);
            if (st.L <= 0) continue;
            double d = glm::length(w - view_.camWorld);
            if (d > bands[(int)ls[i].band].radius) continue;
            double mag = 4.74 - 2.5 * std::log10(st.L) + 5 * std::log10(std::max(d, 1e-12) / 10);
            double b = std::pow(10.0, -0.4 * (mag - rs_.magLimit));
            if (b < 0.05) continue;
            double sc = glm::length(p - m) - 4.0 * std::log10(b);
            if (sc < bsc) { bsc = sc; bi = (int)i; }
        }
        if (bi >= 0 && bsc < bestScore) {
            uint64_t key = u_.localSectors.starKey(bi);
            System& sys = u_.ensureSystem(key, u_.localSectors.describe(bi));
            u_.generateBodies(sys);
            best = ObjRef{}; best.kind = ObjRef::Star; best.sys = key;
            bestScore = bsc;
        }
    }
    // stars of other galaxies drawn this frame, judged by the brightness they were drawn with
    int bestGal = -1, bestGalStar = -1; double bestGalScore = 1e30;
    for (auto [gi, boost] : r_.galaxyStarDraws) {
        const Galaxy& g = u_.galaxies[gi];
        const auto& gs = u_.galaxyStars(gi);
        dvec3 c = u_.galaxyWorld(g);
        dmat3 B = u_.galaxyBasis(g);
        for (size_t i = 0; i < gs.size(); ++i) {
            dvec3 w = c + B * dvec3(gs[i].x, gs[i].y, gs[i].z);
            vec2 p;
            if (!view_.project(w, p) || glm::length(p - m) > 9) continue;
            StarModel mdl; mdl.mass = gs[i].mass; mdl.birth0 = gs[i].birth0 * 1e9; mdl.tEnd = gs[i].tEnd * 1e9; mdl.regen = gs[i].regen > 0.5f;
            StarState st = stellar::evolve(mdl, u_.time.cosmic, u_.flashDur);
            if (st.L <= 0) continue;
            double d = glm::length(w - view_.camWorld);
            double mag = 4.74 - 2.5 * std::log10(st.L * boost) + 5 * std::log10(std::max(d, 1e-12) / 10);
            double b = std::pow(10.0, -0.4 * (mag - rs_.magLimit));
            if (b < 0.05) continue;
            double sc = glm::length(p - m) - 4.0 * std::log10(b);
            if (sc < bestGalScore) { bestGalScore = sc; bestGal = gi; bestGalStar = (int)i; }
        }
    }
    if (bestGal >= 0 && bestGalScore < bestScore) {
        uint64_t key = Universe::galaxyStarKey(bestGal, bestGalStar);
        System& sys = u_.ensureSystem(key, u_.describeGalaxyStar(bestGal, bestGalStar));
        u_.generateBodies(sys);
        best = ObjRef{}; best.kind = ObjRef::Star; best.sys = key;
        bestScore = bestGalScore;
    }
    for (size_t i = 0; i < u_.galaxies.size(); ++i) {
        float gpx, gbr;
        r_.galaxyScreen(u_, view_, i, gpx, gbr);
        if (gbr <= 0 || (gbr < 0.02f && gpx < 4)) continue;
        if (i == 0 && glm::length(view_.camWorld) < 30000) continue;   // inside the Milky Way
        if ((int)i == bestGal) continue;                               // a star of it is under the cursor
        ObjRef r; r.kind = ObjRef::Galaxy; r.idx = (int)i;
        consider(r, u_.galaxyWorld(u_.galaxies[i]), gpx * 0.6, gbr * 0.01);
    }
    return best;
}

// ---------------------------------------------------------------------------- update
void App::updateActiveSystems() {
    dvec3 cw = camWorld();
    const dmat3 R = u_.corotToWorld();
    dvec3 camCorot = glm::transpose(R) * cw;
    if (u_.sectors.update(camCorot)) r_.sectorsChanged();
    active_.clear();
    // nearest catalogue star
    double best = 1e300; int bestI = -1;
    for (size_t i = 0; i < u_.catalog.size(); ++i) {
        double d = glm::length(u_.catalogCorot((int)i) - camCorot);
        if (d < best) { best = d; bestI = (int)i; }
    }
    double bestS = 1e300; int bestSi = -1;
    const auto& ss = u_.sectors.stars();
    for (size_t i = 0; i < ss.size(); ++i) {
        double d = glm::length(dvec3(ss[i].x, ss[i].y, ss[i].z) - camCorot);
        if (d < bestS) { bestS = d; bestSi = (int)i; }
    }
    refDist_ = std::min(best, bestS);
    // inside another galaxy whose stars are drawn: local sector stars around the camera, as here
    {
        int lg = -1; double lgd = 1e300;
        for (auto [gi, boost] : r_.galaxyStarDraws) {
            const Galaxy& g = u_.galaxies[gi];
            double d = glm::length(cw - u_.galaxyWorld(g));
            if (d < 1.5 * g.radius && d < lgd) { lg = gi; lgd = d; }
        }
        if (lg != u_.localSectors.galaxy()) { u_.setLocalGalaxy(lg); r_.localSectorsChanged(); }
    }
    int bestLi = -1; double bestL = 1e300;
    if (int lg = u_.localSectors.galaxy(); lg >= 0) {
        const Galaxy& g = u_.galaxies[lg];
        dvec3 local = glm::transpose(u_.galaxyBasis(g)) * (cw - u_.galaxyWorld(g));
        if (u_.localSectors.update(local)) r_.localSectorsChanged();
        const auto& ls = u_.localSectors.stars();
        for (size_t i = 0; i < ls.size(); ++i) {
            double d = glm::length(dvec3(ls[i].x, ls[i].y, ls[i].z) - local);
            if (d < bestL) { bestL = d; bestLi = (int)i; }
        }
        refDist_ = std::min(refDist_, bestL);
    }
    bool inOther = false;
    for (auto [gi, boost] : r_.galaxyStarDraws) {
        const Galaxy& g = u_.galaxies[gi];
        dvec3 c = u_.galaxyWorld(g);
        if (glm::length(cw - c) > 2.0 * g.radius) continue;
        inOther = true;
        dvec3 local = glm::transpose(u_.galaxyBasis(g)) * (cw - c);
        // A full scan of up to 1.5 million stars only when the camera has moved a fair part of the
        // last nearest distance; in between, that distance minus the movement is a safe bound.
        NearStar& ns = nearStar_[gi];
        const auto& stars = u_.galaxyStars(gi);
        double moved = glm::length(local - ns.at);
        if (ns.count != stars.size() || moved > 0.25 * ns.dist) {
            vec3 lf(local);
            float dmin2 = 1e30f;
            for (const ProcStar& p : stars) {
                vec3 d = vec3(p.x, p.y, p.z) - lf;
                dmin2 = std::min(dmin2, glm::dot(d, d));
            }
            ns = {local, (double)std::sqrt(dmin2), stars.size()};
            moved = 0;
        }
        refDist_ = std::min(refDist_, std::max(ns.dist - moved, ns.dist * 0.5));
    }
    const double activeR = 0.3;
    if (bestI >= 0 && best < activeR) active_.push_back(u_.systemForCatalog(bestI).key);
    if (bestSi >= 0 && bestS < activeR) {
        uint64_t key = u_.sectors.starKey(bestSi);
        System& s = u_.ensureSystem(key, u_.sectors.describe(bestSi));
        u_.generateBodies(s);
        active_.push_back(key);
    }
    if (bestLi >= 0 && bestL < activeR) {
        uint64_t key = u_.localSectors.starKey(bestLi);
        System& s = u_.ensureSystem(key, u_.localSectors.describe(bestLi));
        u_.generateBodies(s);
        active_.push_back(key);
    }
    for (const ObjRef* r : {&cam_.anchor, &selected_}) {
        if (r->kind != ObjRef::Star && r->kind != ObjRef::Body) continue;
        if (std::find(active_.begin(), active_.end(), r->sys) != active_.end()) continue;
        System* s = u_.system(r->sys);
        if (s && glm::length(u_.starWorld(s->star) - cw) < 0.6) { u_.generateBodies(*s); active_.push_back(r->sys); }
    }
    // reference distance for movement speed: nearest surface
    for (uint64_t key : active_) {
        System* s = u_.system(key);
        StarState st = u_.starState(s->star);
        refDist_ = std::min(refDist_, std::max(glm::length(u_.starWorld(s->star) - cw) - st.R * U::RSUN, 1e-13));
        for (size_t b = 0; b < s->bodies.size(); ++b) {
            if (!u_.bodyExists(*s, (int)b)) continue;
            double d = glm::length(u_.bodyWorld(*s, (int)b) - cw) - s->bodies[b].radius;
            refDist_ = std::min(refDist_, std::max(d, 1e-14));
        }
    }
    if (cam_.anchor.kind == ObjRef::Galaxy) refDist_ = std::max(refDist_, glm::length(cam_.offset) * 0.5);
    double dGC = glm::length(cw);
    if (dGC > 25000 && !inOther) refDist_ = std::max(refDist_, dGC * 0.3);
}

void App::update(double dt) {
    // time
    if (!paused_) {
        if (logMode_) {
            double f = std::pow(10.0, kLogRates[logIdx_] * dt * dir_);
            u_.setTimeCosmic(u_.time.cosmic * f);
        } else {
            u_.advance(rateYearsPerSec() * dt);
        }
    }
    double effRate = paused_ ? 0 : (logMode_ ? u_.time.cosmic * kLogRates[logIdx_] * 2.3 : std::abs(rateYearsPerSec()));
    // Supernova flashes last ~1 s of real time (they are months long in reality), capped so that
    // at extreme rates they do not outlast the stars themselves; see uSNFraction in the renderer.
    u_.flashDur = clampd(effRate * 1.0, 0.3, 1e6);
    if (u_.time.cosmic > 1e110 && dir_ > 0 && !paused_) { paused_ = true; toast("The end of time (as far as we go)"); }

    // timeline scrubbing
    if (timelineDrag_) {
        float x0 = 20, x1 = (float)w_ - 20;
        double f = clampd((mx_ - x0) / (x1 - x0), 0, 1);
        u_.setTimeCosmic(std::pow(10.0, mixd(kTimelineMin, kTimelineMax, f)));
    }

    // camera flight
    if (cam_.flying) {
        cam_.flightT += dt;
        double s = clampd(cam_.flightT / cam_.flightDur, 0, 1);
        double sr = smoothstepd(0, 0.35, s);
        cam_.orient = glm::slerp(cam_.fromQ, cam_.toQ, sr);
        double sm = smoothstepd(0.15, 1.0, s);
        double ld = mixd(std::log(cam_.fromDist), std::log(cam_.toDist), sm);
        cam_.offset = cam_.flightDir * std::exp(ld);
        if (s >= 1) cam_.flying = false;
    }

    // keyboard flight
    const Uint8* ks = SDL_GetKeyboardState(nullptr);
    if (!searching_) {
        dvec3 mv(0);
        if (ks[SDL_SCANCODE_W]) mv.z -= 1;
        if (ks[SDL_SCANCODE_S]) mv.z += 1;
        if (ks[SDL_SCANCODE_A]) mv.x -= 1;
        if (ks[SDL_SCANCODE_D]) mv.x += 1;
        if (ks[SDL_SCANCODE_R]) mv.y += 1;
        if (ks[SDL_SCANCODE_F]) mv.y -= 1;
        double speed = refDist_ * 1.0;
        if (ks[SDL_SCANCODE_LSHIFT] || ks[SDL_SCANCODE_RSHIFT]) speed *= 8;
        if (ks[SDL_SCANCODE_LCTRL]) speed *= 0.1;
        if (glm::length(mv) > 0) { cam_.offset += dvec3(cam_.orient * mv) * speed * dt; cam_.flying = false; }
        double roll = (ks[SDL_SCANCODE_Q] ? 1 : 0) - (ks[SDL_SCANCODE_E] ? 1 : 0);
        if (roll != 0) cam_.orient = glm::normalize(cam_.orient * glm::angleAxis(roll * dt * 1.2, dvec3(0, 0, -1)));
        double turn = (ks[SDL_SCANCODE_LEFT] ? 1 : 0) - (ks[SDL_SCANCODE_RIGHT] ? 1 : 0);
        double pitch = (ks[SDL_SCANCODE_UP] ? 1 : 0) - (ks[SDL_SCANCODE_DOWN] ? 1 : 0);
        if (turn != 0 || pitch != 0)
            cam_.orient = glm::normalize(cam_.orient * glm::angleAxis(turn * dt * 0.8, dvec3(0, 1, 0)) * glm::angleAxis(pitch * dt * 0.8, dvec3(1, 0, 0)));
    }
    // do not fly into the anchor body
    if (cam_.anchor.valid() && cam_.anchor.kind != ObjRef::Galaxy) {
        double R = u_.objectRadius(cam_.anchor);
        double d = glm::length(cam_.offset);
        if (d < R * 1.02 && d > 0) cam_.offset *= R * 1.02 / d;
    }
    updateActiveSystems();
    if (toastT_ > 0) toastT_ -= dt;
}

void App::buildView() {
    view_.camWorld = camWorld();
    view_.orient = cam_.orient;
    view_.fovY = cam_.fovY;
    view_.w = w_; view_.h = h_;
    view_.focalPx = (float)(h_ * 0.5 / std::tan(cam_.fovY / 2));
    view_.nearPlane = clampd(refDist_ * 0.3, 1e-17, 1e-8);
    mat3 rot = mat3(glm::mat3_cast(glm::conjugate(cam_.orient)));
    view_.view = mat4(rot);
    float f = (float)(1.0 / std::tan(cam_.fovY / 2)), aspect = (float)w_ / h_;
    mat4 P(0.0f);
    P[0][0] = f / aspect; P[1][1] = f; P[2][3] = -1.0f; P[3][2] = (float)view_.nearPlane;
    view_.proj = P;
    view_.viewProj = P * view_.view;
}

// ---------------------------------------------------------------------------- UI
void App::drawTimeline(float y) {
    float x0 = 20, x1 = (float)w_ - 20, hgt = 10;
    ui_.rect(x0, y, x1 - x0, hgt, vec4(1, 1, 1, 0.08f));
    auto X = [&](double t) { return x0 + (float)((std::log10(t) - kTimelineMin) / (kTimelineMax - kTimelineMin)) * (x1 - x0); };
    const auto& eps = Cosmology::epochs();
    for (size_t i = 1; i < eps.size(); ++i) {
        float x = X(eps[i].start);
        ui_.rect(x, y - 2, 1, hgt + 4, vec4(0.6f, 0.7f, 1.0f, 0.35f));
    }
    struct Mark { double t; const char* n; };
    Mark marks[] = {{1e-43 / U::YEAR_S, "Planck"}, {1e-32 / U::YEAR_S, "inflation"}, {1.0 / U::YEAR_S, "1 s"}, {3.8e5, "CMB"},
                    {1e14, "last stars"}, {1e40, "black holes"}, {1e100, "dark era"}};
    for (auto& m : marks) {
        float tw = ui_.textWidth(m.n, 0.8f);
        float x = std::clamp(X(m.t) - tw / 2, 2.0f, (float)w_ - tw - 2);
        ui_.text(x, y + hgt + 3, m.n, vec4(0.7f, 0.75f, 0.85f, 0.8f), 0.8f);
    }
    float nx = X(u_.tJ2000);
    ui_.rect(nx - 1, y - 4, 2, hgt + 8, vec4(0.4f, 1.0f, 0.5f, 0.9f));
    float cx = X(std::max(u_.time.cosmic, 1e-60));
    ui_.rect(x0, y, std::max(cx - x0, 0.f), hgt, vec4(0.35f, 0.55f, 1.0f, 0.35f));
    ui_.rect(cx - 2, y - 5, 4, hgt + 10, vec4(1.0f, 0.85f, 0.4f, 1.0f));
}

// true if a far-away point is hidden behind a nearby planet or star disc
static bool occludedBy(const std::vector<std::pair<vec2, float>>& discs, const vec2& p) {
    for (auto& d : discs) if (glm::length(p - d.first) < d.second) return true;
    return false;
}

void App::drawLabels() {
    std::vector<std::pair<vec2, float>> discs;
    for (uint64_t key : active_) {
        System* s = u_.system(key);
        if (!s) continue;
        for (size_t b = 0; b < s->bodies.size(); ++b) {
            if (!u_.bodyExists(*s, (int)b)) continue;
            dvec3 w = u_.bodyWorld(*s, (int)b);
            vec2 p;
            double px = s->bodies[b].radius / glm::length(w - view_.camWorld) * view_.focalPx;
            if (px > 4 && view_.project(w, p)) discs.push_back({p, (float)px});
            if (s->bodies[b].ringOut > 0 && px > 4 && view_.project(w, p)) discs.push_back({p, (float)(px * s->bodies[b].ringOut / s->bodies[b].radius * 0.5)});
        }
        StarState st = u_.starState(s->star);
        dvec3 sw = u_.starWorld(s->star);
        vec2 p;
        double px = st.R * U::RSUN / glm::length(sw - view_.camWorld) * view_.focalPx;
        if (px > 4 && view_.project(sw, p)) discs.push_back({p, (float)px});
    }
    std::vector<vec4> placed;
    auto label = [&](float x, float y, const std::string& t, const vec4& c, float sc) {
        float w = ui_.textWidth(t, sc), h = ui_.lineH(sc);
        for (auto& r : placed) if (x < r.x + r.z && x + w > r.x && y < r.y + r.w && y + h > r.y) return;
        placed.push_back(vec4(x, y, w, h));
        ui_.textShadow(x, y, t, c, sc);
    };
    const vec4 starCol(0.85f, 0.9f, 1.0f, 0.75f), planetCol(0.6f, 0.85f, 1.0f, 0.85f), galCol(0.9f, 0.8f, 1.0f, 0.75f);
    int count = 0;
    // bodies of active systems
    for (uint64_t key : active_) {
        System* s = u_.system(key);
        if (!s) continue;
        dvec3 sp = u_.starWorld(s->star);
        for (size_t b = 0; b < s->bodies.size(); ++b) {
            const Body& body = s->bodies[b];
            if (!u_.bodyExists(*s, (int)b)) continue;
            dvec3 w = u_.bodyWorld(*s, (int)b);
            dvec3 pp = body.parent < 0 ? sp : u_.bodyWorld(*s, body.parent);
            double orbitPx = body.orbit.a / glm::length(pp - view_.camWorld) * view_.focalPx;
            if (orbitPx < 25) continue;
            vec2 p;
            if (!view_.project(w, p)) continue;
            double px = body.radius / glm::length(w - view_.camWorld) * view_.focalPx;
            label(p.x + (float)px + 5, p.y - 7, body.name, body.parent < 0 ? planetCol : vec4(0.7f, 0.7f, 0.75f, 0.7f), 0.85f);
        }
        vec2 p;
        if (view_.project(sp, p) && u_.starState(s->star).phase != Phase::Unborn)
            label(p.x + 8, p.y + 4, s->star.name, starCol, 0.9f);
    }
    // bright named catalogue stars
    std::vector<std::pair<float, int>> bright;
    for (size_t i = 0; i < r_.catalogBright.size(); ++i)
        if (r_.catalogBright[i] > 2.0f) bright.push_back({r_.catalogBright[i], (int)i});
    std::sort(bright.begin(), bright.end(), [](auto& a, auto& b) { return a.first > b.first; });
    const dmat3 R = u_.corotToWorld();
    for (auto& [b, i] : bright) {
        if (count++ > 40) break;
        uint64_t key = Universe::catalogKey(i);
        if (std::find(active_.begin(), active_.end(), key) != active_.end()) continue;
        vec2 p;
        if (!view_.project(R * u_.catalogCorot(i), p)) continue;
        if (p.x < 0 || p.y < 0 || p.x > w_ || p.y > h_ || occludedBy(discs, p)) continue;
        label(p.x + 7, p.y + 2, u_.catalog[i].name, starCol * vec4(1, 1, 1, clampd(b / 10, 0.4, 1)), 0.8f);
    }
    // galaxies
    for (size_t i = 0; i < u_.galaxies.size() && i < r_.galaxyPx.size(); ++i) {
        const Galaxy& g = u_.galaxies[i];
        if (!g.real || r_.galaxyPx[i] < 0) continue;
        if (r_.galaxyBright[i] < 0.5f && r_.galaxyPx[i] < 3) continue;
        if (i == 0 && glm::length(view_.camWorld) < 40000) continue;
        vec2 p;
        if (!view_.project(u_.galaxyWorld(g), p) || occludedBy(discs, p)) continue;
        label(p.x + 6, p.y + 6, g.name, galCol, 0.8f);
    }
    // selection marker
    if (selected_.valid() && u_.objectExists(selected_)) {
        vec2 p;
        if (view_.project(u_.objectWorld(selected_), p)) {
            double px = u_.objectRadius(selected_) / glm::length(u_.objectWorld(selected_) - view_.camWorld) * view_.focalPx;
            float r = (float)std::max(px * 1.15, 10.0);
            if (r < w_) {
                vec4 c(1.0f, 0.8f, 0.3f, 0.9f);
                float L = std::min(r * 0.5f, 10.0f);
                ui_.rect(p.x - r, p.y - r, L, 2, c); ui_.rect(p.x - r, p.y - r, 2, L, c);
                ui_.rect(p.x + r - L, p.y - r, L, 2, c); ui_.rect(p.x + r - 2, p.y - r, 2, L, c);
                ui_.rect(p.x - r, p.y + r - 2, L, 2, c); ui_.rect(p.x - r, p.y + r - L, 2, L, c);
                ui_.rect(p.x + r - L, p.y + r - 2, L, 2, c); ui_.rect(p.x + r - 2, p.y + r - L, 2, L, c);
            }
        }
    }
}

void App::drawInfo() {
    if (!selected_.valid()) return;
    std::vector<std::string> L;
    std::string title = u_.objectName(selected_);
    double dist = glm::length(u_.objectWorld(selected_) - view_.camWorld);
    if (selected_.kind == ObjRef::Star) {
        System* s = u_.system(selected_.sys);
        if (!s) return;
        StarState st = u_.starState(s->star);
        bool real = s->star.catalogIdx >= 0;
        L.push_back(real ? "Star (catalogue data)" : "Star (procedurally generated)");
        if (s->star.galaxy >= 0) L.push_back("In " + u_.galaxies[s->star.galaxy].name);
        if (!s->star.spectral.empty()) L.push_back("Spectral type: " + s->star.spectral + (real ? " (today)" : ""));
        L.push_back(std::string("Phase: ") + phaseName(st.phase));
        if (st.phase != Phase::Unborn) {
            L.push_back("Mass: " + formatSci(st.mass, 3) + " Msun  (initial " + formatSci(s->star.model.mass, 3) + ")");
            L.push_back("Luminosity: " + formatSci(st.L, 3) + " Lsun");
            L.push_back("Temperature: " + formatSci(st.T, 4) + " K");
            L.push_back("Radius: " + formatSci(st.R, 3) + " Rsun (" + formatDistance(st.R * U::RSUN) + ")");
            L.push_back("Age: " + formatDuration(st.age));
            const StarModel& m = s->star.model;
            double birth = stellar::effectiveBirth(m, u_.time.cosmic);
            double endMS = birth + stellar::lifeMS(m.mass), endAll = birth + stellar::totalLife(m.mass);
            double t = u_.time.cosmic;
            if (st.phase == Phase::MainSequence || st.phase == Phase::Protostar)
                L.push_back((m.mass < 0.5 ? "Becomes a white dwarf in " : "Leaves the main sequence in ") + formatDuration(endMS - t));
            else if (st.phase == Phase::Giant)
                L.push_back(std::string(m.mass >= 8 ? "Explodes as a supernova in " : "Sheds its envelope in ") + formatDuration(endAll - t));
        } else L.push_back("Forms in " + formatDuration(stellar::effectiveBirth(s->star.model, u_.time.cosmic) - u_.time.cosmic));
        if (real) L.push_back("Distance from Sun today: " + formatSci(u_.catalog[s->star.catalogIdx].distLy, 4) + " ly");
        u_.generateBodies(*s);
        int np = 0, nm = 0;
        for (auto& b : s->bodies) (b.parent < 0 ? np : nm)++;
        L.push_back("Planets: " + std::to_string(np) + (nm ? "  Moons: " + std::to_string(nm) : "") +
                    (np ? (s->knownPlanets ? "  (real)" : "  (procedural)") : ""));
    } else if (selected_.kind == ObjRef::Body) {
        System* s = u_.system(selected_.sys);
        if (!s) return;
        const Body& b = s->bodies[selected_.idx];
        L.push_back(std::string(b.parent < 0 ? "Planet" : "Moon") + (b.real ? " (real data)" : " (procedural)"));
        L.push_back(std::string("Class: ") + planetTypeName(b.type));
        L.push_back("Orbits: " + (b.parent < 0 ? s->star.name : s->bodies[b.parent].name));
        L.push_back("Radius: " + formatSci(b.radiusKm, 4) + " km");
        if (b.massMe > 0) L.push_back("Mass: " + formatSci(b.massMe, 3) + " Earth masses");
        L.push_back("Semi-major axis: " + formatDistance(b.orbit.a * (b.parent < 0 ? u_.orbitExpansion(*s) : 1)));
        L.push_back("Orbital period: " + formatDuration(b.orbit.period) + "  e = " + formatSci(b.orbit.e, 2));
        L.push_back("Day length: " + formatDuration(std::abs(b.rotPeriod)) + (b.rotPeriod < 0 ? " (retrograde)" : ""));
        if (u_.bodyExists(*s, selected_.idx)) L.push_back("Equilibrium temperature: " + formatSci(u_.bodyTeq(*s, selected_.idx), 3) + " K");
        else L.push_back(u_.starState(s->star).age < 2e7 && u_.starState(s->star).phase != Phase::Supernova ? "Not yet formed" : "Destroyed");
    } else {
        const Galaxy& g = u_.galaxies[selected_.idx];
        static const char* types[] = {"Spiral galaxy", "Barred spiral galaxy", "Elliptical galaxy", "Lenticular galaxy", "Irregular galaxy", "Dwarf spheroidal galaxy"};
        L.push_back(std::string(types[g.type]) + (g.real ? " (real)" : " (procedural)"));
        L.push_back("Diameter: " + formatDistance(g.radius * 2));
        L.push_back("Luminosity now: " + formatSci(g.lum * u_.galaxyBrightness(g), 3) + " Lsun");
        if (selected_.idx == 0) L.push_back(u_.milkyWayMergeFactor() > 0.5 ? "Merged with Andromeda: 'Milkomeda'" : "Our home galaxy");
        L.push_back("Formed ~" + formatDuration(g.tForm) + " after the Big Bang");
    }
    L.push_back("Distance: " + formatDistance(dist));
    float wpx = 0;
    for (auto& s : L) wpx = std::max(wpx, ui_.textWidth(s));
    wpx = std::max(wpx, ui_.textWidth(title, 1.3f)) + 24;
    float x = (float)w_ - wpx - 12, y = 12, lh = ui_.lineH();
    ui_.rect(x, y, wpx, lh * (L.size() + 1.6f) + 16, vec4(0.02f, 0.03f, 0.08f, 0.65f));
    ui_.text(x + 12, y + 8, title, vec4(1.0f, 0.85f, 0.45f, 1), 1.3f);
    y += 8 + lh * 1.5f;
    for (auto& s : L) { ui_.text(x + 12, y, s, vec4(0.85f, 0.88f, 0.95f, 0.95f)); y += lh; }
    ui_.text(x + 12, y + 2, "[G] go to  [C] center", vec4(0.6f, 0.65f, 0.8f, 0.8f), 0.85f);
}

void App::drawHelp() {
    const char* lines[] = {
        "DEEPTIME COSMOS - controls",
        "",
        "Mouse left-drag      look around          Mouse right-drag   orbit the followed object",
        "Mouse wheel          zoom to/from object  Click / dbl-click  select / fly to",
        "W A S D  R F         fly (speed adapts)   Q E                roll    Arrows: turn",
        "Shift / Ctrl         faster / slower      X                  detach camera from object",
        "G                    go to selection      C                  center selection",
        "Enter or /           search by name       H                  go home to Earth",
        "",
        "Space                pause time           J                  reverse time",
        "K / L  (or , .)      slower / faster      T                  toggle logarithmic time",
        "B                    rewind to the Big Bang (log time)   N    back to now, real time",
        "1 Planck time  2 Nucleosynthesis  3 Recombination  4 First stars  5 Young Milky Way",
        "6 Solar System forms  7 Now  8 Andromeda collision  9 Sun red giant  0 Far future",
        "Click / drag the timeline at the bottom to travel anywhere from 10^-51 to 10^102 years",
        "",
        "[ ]  star magnitude limit   - =  exposure   ; '  galaxy glow   M  glow on/off",
        "O orbits   U whole HUD   Tab labels   I info panel   F1 this help   Esc deselect / quit",
        "F11 or Alt+Enter: fullscreen / window",
        "F2 FXAA on/off   F3 MSAA off / 2x / 4x / 8x   F4 bloom on/off   F5 automatic exposure on/off",
        "F6 star glare style: round / four spikes / six spikes (JWST) / lens sunstar / eye glare / Airy rings",
    };
    float lh = ui_.lineH(), wpx = 0;
    for (auto l : lines) wpx = std::max(wpx, ui_.textWidth(l));
    float hgt = lh * (sizeof(lines) / sizeof(lines[0])) + 24;
    float x = (w_ - wpx) / 2 - 16, y = (h_ - hgt) / 2;
    ui_.rect(x, y, wpx + 32, hgt, vec4(0.02f, 0.03f, 0.08f, 0.85f));
    for (auto l : lines) { ui_.text(x + 16, y + 12, l, vec4(0.85f, 0.9f, 1.0f, 1)); y += lh; }
}

void App::drawUI() {
    ui_.begin(w_, h_);
    if (!showHud_) {
        // clean view: only what the user is actively using (search box, help) stays
        float lh = ui_.lineH();
        if (searching_) {
            float bw = 520, bx = (w_ - bw) / 2, by = h_ * 0.25f;
            ui_.rect(bx, by, bw, lh * (sugg_.size() + 2) + 20, vec4(0.02f, 0.03f, 0.08f, 0.9f));
            ui_.text(bx + 12, by + 10, "Search: " + search_ + "_", vec4(1, 1, 1, 1));
            for (size_t i = 0; i < sugg_.size(); ++i) {
                float yy = by + 10 + lh * (i + 1.4f);
                if ((int)i == suggIdx_) ui_.rect(bx + 6, yy - 2, bw - 12, lh, vec4(0.3f, 0.45f, 0.8f, 0.5f));
                ui_.text(bx + 16, yy, sugg_[i].first, vec4(0.85f, 0.9f, 1, 1));
            }
        }
        if (showHelp_) drawHelp();
        ui_.end();
        return;
    }
    if (showLabels_) drawLabels();
    float lh = ui_.lineH();
    // time panel
    const Epoch& ep = u_.cosmo.epoch(u_.time.cosmic);
    double a = u_.cosmo.scaleFactor(u_.time.cosmic);
    std::vector<std::pair<std::string, vec4>> T;
    T.push_back({dateString(), vec4(1, 0.9f, 0.6f, 1)});
    T.push_back({"Cosmic time: " + formatDuration(u_.time.cosmic) + " after the Big Bang", vec4(0.9f, 0.92f, 1, 1)});
    double rel = u_.time.cosmic - u_.tJ2000;
    if (std::abs(rel) > 1e3) T.push_back({"(" + std::string(rel > 0 ? "+" : "") + formatDuration(rel) + " from today)", vec4(0.7f, 0.75f, 0.85f, 1)});
    T.push_back({std::string("Epoch: ") + ep.name, vec4(0.6f, 0.85f, 1, 1)});
    T.push_back({std::string("  ") + ep.desc, vec4(0.7f, 0.78f, 0.9f, 0.9f)});
    T.push_back({"Background T: " + formatSci(u_.cosmo.temperatureK(u_.time.cosmic), 4) + " K   scale factor a = " + formatSci(a, 4), vec4(0.7f, 0.75f, 0.85f, 1)});
    T.push_back({"Time rate: " + rateString(), paused_ ? vec4(1, 0.5f, 0.4f, 1) : vec4(0.6f, 1, 0.7f, 1)});
    float wpx = 0;
    for (auto& t : T) wpx = std::max(wpx, ui_.textWidth(t.first));
    ui_.rect(12, 12, wpx + 24, lh * T.size() + 16, vec4(0.02f, 0.03f, 0.08f, 0.6f));
    float y = 20;
    for (auto& t : T) { ui_.text(24, y, t.first, t.second); y += lh; }
    // camera panel
    std::string follow = cam_.anchor.valid() ? "Following: " + u_.objectName(cam_.anchor) : "Camera fixed in space";
    std::string where;
    if (cam_.anchor.valid() && cam_.anchor.kind != ObjRef::Galaxy)
        where = "Altitude: " + formatDistance(std::max(glm::length(cam_.offset) - u_.objectRadius(cam_.anchor), 0.0));
    else where = "Distance to Galactic Centre: " + formatDistance(glm::length(view_.camWorld));
    char fbuf[32]; std::snprintf(fbuf, sizeof fbuf, "%.0f fps", fps_);
    ui_.rect(0, (float)h_ - 98, (float)w_, 98, vec4(0, 0, 0, 0.35f));
    ui_.textShadow(14, (float)h_ - 92, follow + "   " + where, vec4(0.75f, 0.8f, 0.9f, 0.9f), 0.9f);
    ui_.textShadow(14, (float)h_ - 74, std::string(fbuf) + "   F1: help   Enter: search   B: Big Bang   T: log time",
                   vec4(0.55f, 0.6f, 0.7f, 0.9f), 0.85f);
    drawTimeline((float)h_ - 44);
    if (showInfo_) drawInfo();
    if (toastT_ > 0) {
        float tw = ui_.textWidth(toast_);
        float al = (float)std::min(toastT_, 1.0);
        ui_.rect((w_ - tw) / 2 - 12, 70, tw + 24, lh + 12, vec4(0.05f, 0.08f, 0.15f, 0.7f * al));
        ui_.text((w_ - tw) / 2, 76, toast_, vec4(1, 1, 1, al));
    }
    if (searching_) {
        float bw = 520, bx = (w_ - bw) / 2, by = h_ * 0.25f;
        ui_.rect(bx, by, bw, lh * (sugg_.size() + 2) + 20, vec4(0.02f, 0.03f, 0.08f, 0.9f));
        ui_.text(bx + 12, by + 10, "Search: " + search_ + "_", vec4(1, 1, 1, 1));
        for (size_t i = 0; i < sugg_.size(); ++i) {
            float yy = by + 10 + lh * (i + 1.4f);
            if ((int)i == suggIdx_) ui_.rect(bx + 6, yy - 2, bw - 12, lh, vec4(0.3f, 0.45f, 0.8f, 0.5f));
            ui_.text(bx + 16, yy, sugg_[i].first, vec4(0.85f, 0.9f, 1, 1));
        }
    }
    if (showHelp_) drawHelp();
    ui_.end();
}

// ---------------------------------------------------------------------------- loop
void App::run() {
    Uint64 last = SDL_GetPerformanceCounter();
    double fpsAcc = 0; int fpsN = 0;
    while (running_) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) handleEvent(e);
        Uint64 now = SDL_GetPerformanceCounter();
        double dt = std::min((double)(now - last) / SDL_GetPerformanceFrequency(), 0.25);
        last = now;
        fpsAcc += dt; fpsN++;
        if (fpsAcc > 0.5) { fps_ = fpsN / fpsAcc; fpsAcc = 0; fpsN = 0; }
        update(dt);
        rs_.dt = (float)dt;
        buildView();
        r_.render(u_, view_, rs_, active_);
        if (!clickArg_.empty() && frame_ == 10) {   // --click X,Y[,go]: scripted click (testing)
            int cx = 0, cy = 0;
            if (std::sscanf(clickArg_.c_str(), "%d,%d", &cx, &cy) == 2) {
                ObjRef r = pick(cx, cy);
                std::printf("click %d,%d: %s", cx, cy, r.valid() ? u_.objectName(r).c_str() : "(nothing)");
                if (System* s = r.kind == ObjRef::Star ? u_.system(r.sys) : nullptr) std::printf(" (%.2f Msun, %zu bodies)", s->star.model.mass, s->bodies.size());
                std::printf("\n");
                std::fflush(stdout);
                if (r.valid()) { select(r); if (clickArg_.find(",go") != std::string::npos) gotoObject(r); }
            }
        }
        drawUI();
        if (!shotPath_.empty() && ++frame_ >= shotFrames_) {
            if (series_ > 0) {   // --series N: N consecutive frames, path_000.ppm ...
                char suffix[16];
                std::snprintf(suffix, sizeof suffix, "_%03d.ppm", frame_ - shotFrames_);
                std::string base = shotPath_.size() > 4 ? shotPath_.substr(0, shotPath_.size() - 4) : shotPath_;
                saveScreenshot(base + suffix);
                if (frame_ - shotFrames_ + 1 >= series_) running_ = false;
            } else { saveScreenshot(shotPath_); running_ = false; }
        }
        SDL_GL_SwapWindow(win_);
    }
}

void App::saveScreenshot(const std::string& path) {
    std::vector<unsigned char> px((size_t)w_ * h_ * 3);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadBuffer(GL_BACK);
    glReadPixels(0, 0, w_, h_, GL_RGB, GL_UNSIGNED_BYTE, px.data());
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) { std::cerr << "cannot write " << path << "\n"; return; }
    std::fprintf(f, "P6\n%d %d\n255\n", w_, h_);
    for (int y = h_ - 1; y >= 0; --y) std::fwrite(px.data() + (size_t)y * w_ * 3, 1, (size_t)w_ * 3, f);
    std::fclose(f);
    std::cout << "Saved " << path << "\n";
}
