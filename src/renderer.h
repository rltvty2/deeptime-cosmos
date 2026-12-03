#pragma once
#include "gl_util.h"
#include "universe.h"
#include "texture.h"

struct ViewInfo {
    dvec3 camWorld{0};
    dquat orient{1, 0, 0, 0};
    double fovY = 50 * U::DEG;
    int w = 1280, h = 720;
    double nearPlane = 1e-12;
    mat4 view{1}, proj{1}, viewProj{1};
    float focalPx = 1;           // pixels per radian
    dvec3 right() const { return orient * dvec3(1, 0, 0); }
    dvec3 up() const { return orient * dvec3(0, 1, 0); }
    dvec3 fwd() const { return orient * dvec3(0, 0, -1); }
    // world-space point -> screen pixels; returns false if behind the camera
    bool project(const dvec3& world, vec2& out) const;
};

struct RenderSettings {
    float magLimit = 8.5f;
    float exposure = 1.0f;
    float glowGain = 1.0f;
    bool orbits = true;
    bool showGlow = true;
    bool showGalaxies = true;
    bool bloom = true;
    float bloomStrength = 0.04f;
    bool autoExposure = true;
    int glareStyle = 0;          // 0 round, 1 four spikes, 2 six spikes, 3 lens sunstar, 4 eye glare, 5 Airy rings
    float dt = 1.0f / 60.0f;     // real seconds since the last frame (eye adaptation speed)
    ObjRef selected;
};

class Renderer {
public:
    bool init(int w, int h);
    void resize(int w, int h);
    void render(Universe& u, const ViewInfo& v, const RenderSettings& s, const std::vector<uint64_t>& activeSystems);
    void sectorsChanged() { sectorDirty_ = true; }
    void localSectorsChanged() { localDirty_ = true; }
    void setCloudSeed(const vec3& s) { cloudSeed_ = s; }   // reproducible weather (--weather-seed)
    // Anti-aliasing: MSAA sample count (1 = off) and an optional FXAA pass
    void setAntialiasing(int msaaSamples, bool fxaa);
    int msaa() const { return msaa_; }
    bool fxaa() const { return fxaa_; }
    int maxSamples() const { return maxSamples_; }

    // Per-frame data for UI picking / labels
    struct StarScreen { vec2 px; float bright; };
    std::vector<float> catalogBright;   // apparent brightness relative to the magnitude limit
    std::vector<std::pair<int, double>> galaxyStarDraws;   // other galaxies' stars drawn this frame: index, brightness boost
    std::vector<float> galaxyPx;        // apparent radius in pixels (-1 if not drawn)
    std::vector<float> galaxyBright;
    float lastGalMagLimit = 14;
    // apparent radius (px) and brightness relative to the galaxy magnitude limit, computed on demand
    void galaxyScreen(const Universe& u, const ViewInfo& v, size_t i, float& px, float& bright) const;
    bool reversedZ = true;
private:
    Shader starSh_, galPtSh_, galQuadSh_, glowSh_, compSh_, bgSh_, toneSh_, planetSh_, sunSh_, ringSh_, lineSh_;
    Framebuffer hdr_, glow_, ldr_;
    Shader toneMSSh_, fxaaSh_, downSh_, upSh_, lumSh_, adaptSh_, atmSh_, cloudSh_, auroraSh_, coronaSh_;
    void drawCoronas(Universe& u, const ViewInfo& v, const std::vector<uint64_t>& active);
    // Resolved stars of other galaxies (those currently drawn as volumes), generated on demand.
    struct GalaxyStars { int idx = -1; GLuint vao = 0, vbo = 0; int count = 0; long lastFrame = 0; };
    std::vector<GalaxyStars> galStars_;
    long frameNo_ = 0;
    GalaxyStars& galaxyStars(Universe& u, int gi);
    void drawGalaxyStars(Universe& u, const ViewInfo& v, const RenderSettings& s, const std::vector<std::pair<int, float>>& volumes);
    vec3 cloudSeed_{0};
    TextureCache tex_;
    struct BodyTextures { GLuint day = 0, night = 0, ring = 0, spec = 0, norm = 0; bool earth = false; };
    BodyTextures texturesFor(const Universe& u, const System& sys, const Body& b, bool wantRelief = false);
    dmat3 bodySpin(const Universe& u, const System& sys, int b, const dvec3& bodyPos);
    Framebuffer resolved_;                 // single-sample copy of the MSAA scene
    std::vector<Framebuffer> bloom_;       // downsample chain, level 0 = half resolution
    GLuint lumTex_ = 0, lumFbo_ = 0;       // 256x256 luminance with mipmaps
    GLuint adaptTex_[2] = {0, 0}, adaptFbo_[2] = {0, 0};
    int adaptCur_ = 0;
    bool adaptReset_ = true;
    void postProcess(const RenderSettings& s, GLuint sceneTex);
    int msaa_ = 4, maxSamples_ = 1;
    float maxPointSize_ = 64;
    int dbg = 0;   // DEEPTIME_SKIP bitmask: 1 bodies 2 background 4 galaxies 8 glow 16 stars 32 clouds 64 atmospheres 128 aurora
    bool fxaa_ = false;
    GLuint emptyVao_ = 0;
    GLuint sphereVao_ = 0, sphereVbo_ = 0, sphereIbo_ = 0; int sphereCount_ = 0;
    GLuint sampleVao_ = 0, sampleVbo_ = 0; int sampleCount_ = 0;
    GLuint sectorVao_ = 0, sectorVbo_ = 0; int sectorCount_ = 0; bool sectorDirty_ = true;
    GLuint localVao_ = 0, localVbo_ = 0; int localCount_ = 0; bool localDirty_ = true;   // sector stars of another galaxy
    GLuint directVao_ = 0, directVbo_ = 0;
    GLuint galPtVao_ = 0, galPtVbo_ = 0;
    GLuint hubVao_ = 0, hubVbo_ = 0; int hubCount_ = -1;
    Shader hubSh_;
    GLuint galQVao_ = 0, galQVbo_ = 0;
    GLuint lineVao_ = 0, lineVbo_ = 0;
    int w_ = 0, h_ = 0;
    double lastStateTime_ = -1e300, lastFlash_ = -1;
    std::vector<StarState> catStates_;
    float realTime_ = 0;

    void drawStars(Universe& u, const ViewInfo& v, const RenderSettings& s, const std::vector<uint64_t>& active);
    // galaxies drawn as volumes this frame: (index, fade-in 0..1)
    void drawGalaxies(Universe& u, const ViewInfo& v, const RenderSettings& s, std::vector<std::pair<int, float>>& volumes);
    void drawGlow(Universe& u, const ViewInfo& v, const RenderSettings& s, int galaxyIdx, float fade = 1.0f);
    void drawBackground(Universe& u, const ViewInfo& v);
    void drawSystems(Universe& u, const ViewInfo& v, const RenderSettings& s, const std::vector<uint64_t>& active);
    void drawSystemOverlays(Universe& u, const ViewInfo& v, const RenderSettings& s, const std::vector<uint64_t>& active);
    void drawLines(const std::vector<vec3>& pts, GLenum mode, const vec4& color, const ViewInfo& v, float pointSize = 1);
    void setupStarAttribs(GLuint vao, GLuint vbo, bool procedural);
};
