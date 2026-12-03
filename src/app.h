#pragma once
#include <SDL2/SDL.h>
#include "renderer.h"
#include "ui.h"

struct Camera {
    ObjRef anchor;                 // the camera follows this object (None = fixed in the universe frame)
    dvec3 offset{0};               // world-space offset from the anchor
    dquat orient{1, 0, 0, 0};      // camera -> world; looks along -Z with +Y up
    double fovY = 50 * U::DEG;
    // automatic flight
    bool flying = false;
    double flightT = 0, flightDur = 3;
    double fromDist = 1, toDist = 1;
    dvec3 flightDir{0, 0, 1};
    dquat fromQ, toQ;
};

class App {
public:
    bool init(int argc, char** argv);
    void run();
    ~App();
private:
    SDL_Window* win_ = nullptr;
    SDL_GLContext ctx_ = nullptr;
    int w_ = 1280, h_ = 720;
    bool running_ = true;
    Universe u_;
    Renderer r_;
    UI ui_;
    RenderSettings rs_;
    Camera cam_;
    ViewInfo view_;
    // time control
    bool paused_ = false;
    bool logMode_ = false;
    int rateIdx_ = 0, logIdx_ = 4;      // start in real time: 1 second per second
    double dir_ = 1;
    // interaction
    ObjRef selected_;
    bool lmb_ = false, rmb_ = false, dragged_ = false, timelineDrag_ = false;
    int mx_ = 0, my_ = 0, downX_ = 0, downY_ = 0;
    Uint32 lastClick_ = 0;
    bool searching_ = false;
    std::string search_;
    std::vector<std::pair<std::string, ObjRef>> sugg_;
    int suggIdx_ = 0;
    bool showHelp_ = false, showLabels_ = true, showInfo_ = true;
    bool showHud_ = true;               // U: hide every overlay for a clean view
    bool fullscreen_ = true;            // borderless fullscreen at desktop resolution; F11 / Alt+Enter
    bool sizeGiven_ = false;
    void toggleFullscreen();
    std::vector<uint64_t> active_;
    double fps_ = 0, refDist_ = 1;
    std::string toast_;
    double toastT_ = 0;

    void handleEvent(const SDL_Event& e);
    void handleKey(const SDL_Keysym& k);
    void update(double dt);
    void updateActiveSystems();
    void buildView();
    void drawUI();
    void drawTimeline(float y);
    void drawLabels();
    void drawInfo();
    void drawHelp();
    ObjRef pick(int x, int y);
    void select(const ObjRef& r);
    void gotoObject(const ObjRef& r);
    void setAnchor(const ObjRef& r);
    dvec3 anchorWorld() const;
    dvec3 camWorld() const { return anchorWorld() + cam_.offset; }
    double rateYearsPerSec() const;
    std::string rateString() const;
    std::string dateString() const;
    void jumpTo(double cosmicT, const char* what);
    void toast(const std::string& s) { toast_ = s; toastT_ = 3.0; }
    // scripted runs (screenshots / testing)
    std::string shotPath_, gotoName_, startKeys_, lookName_, clickArg_;
    struct NearStar { dvec3 at{1e30}; double dist = 0; size_t count = 0; };   // nearest star of another galaxy
    std::unordered_map<int, NearStar> nearStar_;
    int shotFrames_ = 40, frame_ = 0;
    bool hidden_ = false, hasStartTime_ = false;
    int msaaReq_ = 4;
    bool fxaaReq_ = false, vsync_ = true;
    double zoomGoal_ = 1.0;   // --zoom: scale the --goto viewing distance (testing)
    bool sunward_ = false;
    int series_ = 0;
    bool nightward_ = false;  // --nightward: like --sunward but from the far side (star behind the body)          // --series N: save N consecutive frames (testing)
    bool hasWeatherSeed_ = false;
    vec3 weatherSeed_{0};     // --weather-seed X[,Y,Z]: the same sky every run    // --sunward: view the --goto target from its star's side (testing)
    double startTime_ = 0;
    dvec3 startPos_{0};
    bool hasStartPos_ = false;
    void saveScreenshot(const std::string& path);
};
