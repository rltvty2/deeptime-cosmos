#include "renderer.h"
#include "shaders.h"
#include "galaxymodel.h"
#include <iostream>
#include <cstdlib>
#include <cstdio>
#include <random>

bool ViewInfo::project(const dvec3& world, vec2& out) const {
    dvec3 rel = world - camWorld;
    dvec3 c = glm::conjugate(orient) * rel;
    if (c.z >= 0) return false;
    out.x = (float)(w * 0.5 + focalPx * c.x / -c.z);
    out.y = (float)(h * 0.5 - focalPx * c.y / -c.z);
    return true;
}

static void depthFarTest(bool reversed) { glDepthFunc(reversed ? GL_GEQUAL : GL_LEQUAL); }

bool Renderer::init(int w, int h) {
    using namespace glsl;
    std::string C = common, E = evolution;
    starSh_.id = compileProgram(C + E + starVS, starFS, "star");
    galPtSh_.id = compileProgram(galPointVS, galPointFS, "galaxy points");
    hubSh_.id = compileProgram(galHubbleVS, galPointFS, "hubble-flow galaxies");
    galQuadSh_.id = compileProgram(galQuadVS, C + galQuadFS, "galaxy quads");
    glowSh_.id = compileProgram(fullscreenVS, C + glowFS, "galaxy glow");
    compSh_.id = compileProgram(fullscreenVS, compositeFS, "composite");
    bgSh_.id = compileProgram(fullscreenVS, C + backgroundFS, "background");
    toneSh_.id = compileProgram(fullscreenVS, tonemapCommon + tonemapFS, "tonemap");
    planetSh_.id = compileProgram(sphereVS, C + weather + planetFS, "planet");
    cloudSh_.id = compileProgram(sphereVS, weather + cloudFS, "cloud deck");
    auroraSh_.id = compileProgram(sphereVS, auroraFS, "aurora");
    coronaSh_.id = compileProgram(coronaVS, coronaFS, "corona");
    {   // a fresh sky every run, as in apsides
        std::random_device rd;
        std::mt19937 gen(rd());
        std::uniform_real_distribution<float> d(0.f, 512.f);
        cloudSeed_ = vec3(d(gen), d(gen), d(gen));
        std::printf("Cloud seed: %.2f %.2f %.2f\n", cloudSeed_.x, cloudSeed_.y, cloudSeed_.z);
    }
    sunSh_.id = compileProgram(sphereVS, C + starSurfaceFS, "star surface");
    ringSh_.id = compileProgram(ringVS, C + ringFS, "ring");
    lineSh_.id = compileProgram(lineVS, lineFS, "lines");
    atmSh_.id = compileProgram(sphereVS, atmosphereFS, "atmosphere");
    toneMSSh_.id = compileProgram(fullscreenVS, tonemapCommon + tonemapMSFS, "tonemap msaa");
    downSh_.id = compileProgram(fullscreenVS, bloomDownFS, "bloom down");
    upSh_.id = compileProgram(fullscreenVS, bloomUpFS, "bloom up");
    lumSh_.id = compileProgram(fullscreenVS, luminanceFS, "luminance");
    adaptSh_.id = compileProgram(fullscreenVS, adaptFS, "adaptation");
    // luminance pyramid and the two 1x1 adaptation targets (ping-pong)
    glGenTextures(1, &lumTex_);
    glBindTexture(GL_TEXTURE_2D, lumTex_);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R16F, 256, 256, 0, GL_RED, GL_FLOAT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glGenerateMipmap(GL_TEXTURE_2D);
    glGenFramebuffers(1, &lumFbo_);
    glBindFramebuffer(GL_FRAMEBUFFER, lumFbo_);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, lumTex_, 0);
    for (int i = 0; i < 2; ++i) {
        glGenTextures(1, &adaptTex_[i]);
        glBindTexture(GL_TEXTURE_2D, adaptTex_[i]);
        float one = 1.0f;
        glTexImage2D(GL_TEXTURE_2D, 0, GL_R32F, 1, 1, 0, GL_RED, GL_FLOAT, &one);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glGenFramebuffers(1, &adaptFbo_[i]);
        glBindFramebuffer(GL_FRAMEBUFFER, adaptFbo_[i]);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, adaptTex_[i], 0);
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    fxaaSh_.id = compileProgram(fullscreenVS, fxaaFS, "fxaa");
    GLint mc = 1, md = 1;
    glGetIntegerv(GL_MAX_COLOR_TEXTURE_SAMPLES, &mc);
    glGetIntegerv(GL_MAX_DEPTH_TEXTURE_SAMPLES, &md);
    maxSamples_ = std::max(1, std::min(mc, md));
    msaa_ = std::min(msaa_, maxSamples_);

    reversedZ = GLEW_VERSION_4_5 || GLEW_ARB_clip_control;
    if (reversedZ) glClipControl(GL_LOWER_LEFT, GL_ZERO_TO_ONE);
    else std::cerr << "warning: glClipControl unavailable; depth precision reduced\n";

    glGenVertexArrays(1, &emptyVao_);
    // sphere mesh
    {
        const int SL = 256, ST = 128;   // fine enough that a close Earth limb shows no facets
        std::vector<float> v;
        std::vector<unsigned> idx;
        for (int i = 0; i <= ST; ++i) {
            double th = U::PI * i / ST;
            for (int j = 0; j <= SL; ++j) {
                double ph = 2 * U::PI * j / SL;
                v.push_back((float)(std::sin(th) * std::cos(ph)));
                v.push_back((float)(std::sin(th) * std::sin(ph)));
                v.push_back((float)std::cos(th));
            }
        }
        for (int i = 0; i < ST; ++i)
            for (int j = 0; j < SL; ++j) {
                unsigned a = i * (SL + 1) + j, b = a + SL + 1;
                idx.insert(idx.end(), {a, b, a + 1, a + 1, b, b + 1});
            }
        glGenVertexArrays(1, &sphereVao_);
        glBindVertexArray(sphereVao_);
        glGenBuffers(1, &sphereVbo_);
        glBindBuffer(GL_ARRAY_BUFFER, sphereVbo_);
        glBufferData(GL_ARRAY_BUFFER, v.size() * 4, v.data(), GL_STATIC_DRAW);
        glGenBuffers(1, &sphereIbo_);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, sphereIbo_);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, idx.size() * 4, idx.data(), GL_STATIC_DRAW);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 12, nullptr);
        sphereCount_ = (int)idx.size();
    }
    auto mkStarVao = [&](GLuint& vao, GLuint& vbo) {
        glGenVertexArrays(1, &vao);
        glGenBuffers(1, &vbo);
        glBindVertexArray(vao);
        glBindBuffer(GL_ARRAY_BUFFER, vbo);
        glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 32, (void*)0);
        glEnableVertexAttribArray(1); glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, 32, (void*)12);
        glEnableVertexAttribArray(2); glVertexAttribPointer(2, 1, GL_FLOAT, GL_FALSE, 32, (void*)28);
    };
    mkStarVao(sampleVao_, sampleVbo_);
    mkStarVao(sectorVao_, sectorVbo_);
    mkStarVao(directVao_, directVbo_);
    // galaxy points: rel(3) + colour/lum(4)
    glGenVertexArrays(1, &galPtVao_); glGenBuffers(1, &galPtVbo_);
    glBindVertexArray(galPtVao_); glBindBuffer(GL_ARRAY_BUFFER, galPtVbo_);
    glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 28, (void*)0);
    glEnableVertexAttribArray(1); glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, 28, (void*)12);
    glGenVertexArrays(1, &hubVao_); glGenBuffers(1, &hubVbo_);
    glBindVertexArray(hubVao_); glBindBuffer(GL_ARRAY_BUFFER, hubVbo_);
    glEnableVertexAttribArray(0); glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, 32, (void*)0);
    glEnableVertexAttribArray(1); glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, 32, (void*)16);
    // galaxy quads: 5 x vec4 per instance
    glGenVertexArrays(1, &galQVao_); glGenBuffers(1, &galQVbo_);
    glBindVertexArray(galQVao_); glBindBuffer(GL_ARRAY_BUFFER, galQVbo_);
    for (int i = 0; i < 5; ++i) {
        glEnableVertexAttribArray(i);
        glVertexAttribPointer(i, 4, GL_FLOAT, GL_FALSE, 80, (void*)(intptr_t)(i * 16));
        glVertexAttribDivisor(i, 1);
    }
    glGenVertexArrays(1, &lineVao_); glGenBuffers(1, &lineVbo_);
    glBindVertexArray(lineVao_); glBindBuffer(GL_ARRAY_BUFFER, lineVbo_);
    glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 12, nullptr);
    glBindVertexArray(0);
    glEnable(GL_PROGRAM_POINT_SIZE);
    GLfloat psr[2] = {1, 64};
    glGetFloatv(GL_POINT_SIZE_RANGE, psr);
    maxPointSize_ = std::max(psr[1], 8.0f);
    resize(w, h);
    return true;
}

void Renderer::resize(int w, int h) {
    w_ = w; h_ = h;
    hdr_.create(w, h, true, msaa_);
    if (fxaa_) ldr_.create(w, h, false, 1, true); else ldr_.destroy();
    glow_.create(std::max(w / 2, 1), std::max(h / 2, 1), false);
    if (msaa_ > 1) resolved_.create(w, h, false); else resolved_.destroy();
    for (auto& b : bloom_) b.destroy();
    bloom_.clear();
    int bw = w, bh = h;
    for (int i = 0; i < 6 && bw > 8 && bh > 8; ++i) {
        bw = std::max(bw / 2, 1); bh = std::max(bh / 2, 1);
        bloom_.emplace_back();
        bloom_.back().create(bw, bh, false);
    }
    adaptReset_ = true;
}

void Renderer::setAntialiasing(int samples, bool fxaa) {
    int s = 1;
    while (s * 2 <= std::min(std::max(samples, 1), maxSamples_)) s *= 2;   // power of two, within limits
    msaa_ = s;
    fxaa_ = fxaa;
    if (w_ > 0) resize(w_, h_);
}

void Renderer::drawLines(const std::vector<vec3>& pts, GLenum mode, const vec4& color, const ViewInfo& v, float ps) {
    if (pts.empty()) return;
    lineSh_.use();
    lineSh_.set("uViewProj", v.viewProj);
    lineSh_.set("uColor", color);
    lineSh_.set("uPointSize", ps);
    glBindVertexArray(lineVao_);
    glBindBuffer(GL_ARRAY_BUFFER, lineVbo_);
    glBufferData(GL_ARRAY_BUFFER, pts.size() * sizeof(vec3), pts.data(), GL_STREAM_DRAW);
    glDrawArrays(mode, 0, (GLsizei)pts.size());
}

// ---------------------------------------------------------------------------- main entry
void Renderer::render(Universe& u, const ViewInfo& v, const RenderSettings& s, const std::vector<uint64_t>& active) {
    realTime_ += 1.0f / 60.0f;
    tex_.pump();   // swap in any large surface maps that finished decoding
    glBindFramebuffer(GL_FRAMEBUFFER, hdr_.fbo);
    glViewport(0, 0, w_, h_);
    glClearColor(0, 0, 0, 1);
    glClearDepth(reversedZ ? 0.0 : 0.0);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_GREATER);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);

    dbg = getenv("OURVERSE_SKIP") ? atoi(getenv("OURVERSE_SKIP")) : 0;
    // 1. opaque bodies
    if (!(dbg & 1)) drawSystems(u, v, s, active);

    // 2. background light: plasma / CMB, galaxy glow, galaxies, stars (additive)
    glDepthMask(GL_FALSE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE);
    if (!(dbg & 2)) drawBackground(u, v);
    std::vector<std::pair<int, float>> volumes;
    ++frameNo_;
    if (s.showGalaxies && !(dbg & 4)) drawGalaxies(u, v, s, volumes);
    if (s.showGlow && !(dbg & 8)) {
        drawGlow(u, v, s, 0);
        for (auto& [gi, fade] : volumes) drawGlow(u, v, s, gi, fade);
    }
    if (!(dbg & 16)) { drawStars(u, v, s, active); drawGalaxyStars(u, v, s, volumes); }
    drawCoronas(u, v, active);

    // 3. rings, orbits, belts (alpha blended)
    drawSystemOverlays(u, v, s, active);

    // 4. bloom and eye adaptation work on a single-sample copy of the scene
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    GLuint sceneTex = hdr_.color;
    if (hdr_.samples > 1 && (s.bloom || s.autoExposure)) {
        glBindFramebuffer(GL_READ_FRAMEBUFFER, hdr_.fbo);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, resolved_.fbo);
        glBlitFramebuffer(0, 0, w_, h_, 0, 0, w_, h_, GL_COLOR_BUFFER_BIT, GL_NEAREST);
        sceneTex = resolved_.color;
    }
    postProcess(s, sceneTex);

    // 5. tonemap (resolving MSAA per sample), then optional FXAA, to the window
    glBindFramebuffer(GL_FRAMEBUFFER, fxaa_ ? ldr_.fbo : 0);
    glViewport(0, 0, w_, h_);
    glDisable(GL_BLEND);
    Shader& tsh = hdr_.samples > 1 ? toneMSSh_ : toneSh_;
    tsh.use();
    tsh.set("uDepth", 0.0f);
    tsh.set("uExposure", s.exposure);
    tsh.set("uBloomStrength", s.bloom && !bloom_.empty() ? s.bloomStrength : 0.0f);
    tsh.set("uUseAutoExp", s.autoExposure ? 1.0f : 0.0f);
    tsh.set("uBloom", 1);
    tsh.set("uAutoExp", 2);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, bloom_.empty() ? hdr_.color : bloom_[0].color);
    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D, adaptTex_[adaptCur_]);
    glActiveTexture(GL_TEXTURE0);
    if (hdr_.samples > 1) {
        tsh.set("uSamples", hdr_.samples);
        tsh.set("uTexMS", 0);
        tsh.set("uInvRes", vec2(1.0f / w_, 1.0f / h_));
        glBindTexture(GL_TEXTURE_2D_MULTISAMPLE, hdr_.color);
    } else {
        tsh.set("uTex", 0);
        glBindTexture(GL_TEXTURE_2D, hdr_.color);
    }
    glBindVertexArray(emptyVao_);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    if (fxaa_) {
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        fxaaSh_.use();
        fxaaSh_.set("uDepth", 0.0f);
        fxaaSh_.set("uTex", 0);
        fxaaSh_.set("uInvRes", vec2(1.0f / w_, 1.0f / h_));
        glBindTexture(GL_TEXTURE_2D, ldr_.color);
        glDrawArrays(GL_TRIANGLES, 0, 3);
    }
}

// ---------------------------------------------------------------------------- post-processing
void Renderer::postProcess(const RenderSettings& s, GLuint sceneTex) {
    if (bloom_.empty() || (!s.bloom && !s.autoExposure)) return;
    glBindVertexArray(emptyVao_);
    glActiveTexture(GL_TEXTURE0);
    // downsample chain
    downSh_.use();
    downSh_.set("uDepth", 0.0f);
    downSh_.set("uSrc", 0);
    int srcW = w_, srcH = h_;
    for (size_t i = 0; i < bloom_.size(); ++i) {
        glBindFramebuffer(GL_FRAMEBUFFER, bloom_[i].fbo);
        glViewport(0, 0, bloom_[i].w, bloom_[i].h);
        glBindTexture(GL_TEXTURE_2D, i == 0 ? sceneTex : bloom_[i - 1].color);
        downSh_.set("uSrcTexel", vec2(1.0f / srcW, 1.0f / srcH));
        downSh_.set("uKaris", i == 0 ? 1 : 0);
        glDrawArrays(GL_TRIANGLES, 0, 3);
        srcW = bloom_[i].w; srcH = bloom_[i].h;
    }
    // eye adaptation from the quarter-resolution level (already well filtered)
    if (s.autoExposure) {
        glBindFramebuffer(GL_FRAMEBUFFER, lumFbo_);
        glViewport(0, 0, 256, 256);
        lumSh_.use();
        lumSh_.set("uDepth", 0.0f);
        lumSh_.set("uSrc", 0);
        glBindTexture(GL_TEXTURE_2D, bloom_[std::min<size_t>(1, bloom_.size() - 1)].color);
        glDrawArrays(GL_TRIANGLES, 0, 3);
        glBindTexture(GL_TEXTURE_2D, lumTex_);
        glGenerateMipmap(GL_TEXTURE_2D);
        int next = 1 - adaptCur_;
        glBindFramebuffer(GL_FRAMEBUFFER, adaptFbo_[next]);
        glViewport(0, 0, 1, 1);
        adaptSh_.use();
        adaptSh_.set("uDepth", 0.0f);
        adaptSh_.set("uLum", 0);
        adaptSh_.set("uPrev", 1);
        adaptSh_.set("uLod", 8.0f);                // 256 -> 1x1
        adaptSh_.set("uDt", s.dt);
        adaptSh_.set("uKey", 0.45f);               // only very bright scenes (avg > key) are dimmed;
                                                   // a screen of sunlit cloud keeps its white
        adaptSh_.set("uMinExp", 0.04f);
        adaptSh_.set("uMaxExp", 1.0f);
        adaptSh_.set("uSpeed", 1.5f);
        adaptSh_.set("uReset", adaptReset_ ? 1 : 0);
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, adaptTex_[adaptCur_]);
        glActiveTexture(GL_TEXTURE0);
        glDrawArrays(GL_TRIANGLES, 0, 3);
        adaptCur_ = next;
        adaptReset_ = false;
    }
    // upsample and accumulate back to level 0
    if (s.bloom) {
        upSh_.use();
        upSh_.set("uDepth", 0.0f);
        upSh_.set("uSrc", 0);
        glEnable(GL_BLEND);
        glBlendFunc(GL_ONE, GL_ONE);
        for (size_t i = bloom_.size() - 1; i > 0; --i) {
            glBindFramebuffer(GL_FRAMEBUFFER, bloom_[i - 1].fbo);
            glViewport(0, 0, bloom_[i - 1].w, bloom_[i - 1].h);
            glBindTexture(GL_TEXTURE_2D, bloom_[i].color);
            upSh_.set("uSrcTexel", vec2(1.0f / bloom_[i].w, 1.0f / bloom_[i].h));
            glDrawArrays(GL_TRIANGLES, 0, 3);
        }
        glDisable(GL_BLEND);
    }
}

// ---------------------------------------------------------------------------- background
void Renderer::drawBackground(Universe& u, const ViewInfo& v) {
    double t = u.time.cosmic;
    if (t > 5e7) return;
    double T = u.cosmo.temperatureK(t);
    float opaque = (float)(1.0 - smoothstepd(2.6e5, 4.2e5, t));
    float glow = (float)std::min(3.0, 3.0 * std::pow(T / 3000.0, 4.0));
    if (opaque < 1e-3 && glow < 1e-3) return;
    bgSh_.use();
    bgSh_.set("uDepth", 0.0f);
    bgSh_.set("uRight", vec3(v.right()));
    bgSh_.set("uUp", vec3(v.up()));
    bgSh_.set("uFwd", vec3(v.fwd()));
    float ty = (float)std::tan(v.fovY / 2);
    bgSh_.set("uTan", vec2(ty * v.w / v.h, ty));
    bgSh_.set("uTempK", (float)std::min(T, 1e6));
    bgSh_.set("uOpaque", opaque);
    bgSh_.set("uGlow", glow);
    bgSh_.set("uLogT", (float)std::log10(t));
    depthFarTest(reversedZ);
    glBindVertexArray(emptyVao_);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glDepthFunc(GL_GREATER);
}

// ---------------------------------------------------------------------------- galaxies
static float galaxyLimitFor(const ViewInfo& v, const RenderSettings& s) {
    // Inside the Milky Way +4 mag; around the Local Group +6, so the sky between galaxies is not a
    // haze of background dots; far out (tens of Mpc and beyond) +10, so the cosmic web shows.
    double dGC = glm::length(v.camWorld);
    return s.magLimit + (float)(mixd(4.0, 6.0, smoothstepd(2e4, 2e5, dGC)) + 4.0 * smoothstepd(5e6, 5e7, dGC));
}

void Renderer::galaxyScreen(const Universe& u, const ViewInfo& v, size_t i, float& px, float& bright) const {
    const Galaxy& g = u.galaxies[i];
    double b = u.galaxyBrightness(g);
    double d = std::max(glm::length(u.galaxyWorld(g) - v.camWorld), 1.0);
    px = (float)(g.radius / d * v.focalPx);
    double L = g.lum * b;
    double mag = 4.74 - 2.5 * std::log10(std::max(L, 1e-6)) + 5 * std::log10(d / 10);
    bright = b < 0.003 ? 0.0f : (float)std::pow(10.0, -0.4 * (mag - lastGalMagLimit));
}

void Renderer::drawGalaxies(Universe& u, const ViewInfo& v, const RenderSettings& s, std::vector<std::pair<int, float>>& volumes) {
    const size_t N = u.galaxies.size();
    galaxyPx.assign(N, -1.0f);
    galaxyBright.assign(N, 0.0f);
    std::vector<float> pts;
    std::vector<vec4> quads;
    const float galLimit = galaxyLimitFor(v, s);
    lastGalMagLimit = galLimit;
    const vec3 camR(v.right()), camU(v.up());
    const double a = u.cosmo.scaleFactor(u.time.cosmic);
    std::vector<int> quadOwner;                         // galaxy index of each quad instance
    std::vector<std::pair<double, int>> volCand;        // (apparent radius px, index)

    // Full CPU treatment: Local Group, real galaxies (labels), and anything near enough to be an image.
    auto cpuGalaxy = [&](size_t i, bool drawPoint) {
        const Galaxy& g = u.galaxies[i];
        double bright = u.galaxyBrightness(g);
        if (bright < 0.003) return;
        dvec3 wp = u.galaxyWorld(g);
        dvec3 rel = wp - v.camWorld;
        double d = glm::length(rel);
        if (d > 1e28) return;
        double px = g.radius / std::max(d, 1.0) * v.focalPx;
        galaxyPx[i] = (float)px;
        double sfr = u.galaxySFR(g);
        double L = g.lum * bright;
        double mag = 4.74 - 2.5 * std::log10(std::max(L, 1e-6)) + 5 * std::log10(std::max(d, 1.0) / 10);
        galaxyBright[i] = (float)std::pow(10.0, -0.4 * (mag - galLimit));
        bool isMW = (i == 0);
        // large on screen: candidate for a volumetric rendering (the picture fades out)
        if (!isMW && px > 40.0) volCand.push_back({px, (int)i});
        if (isMW && px > 30) return;
        bool spiral = g.type <= 1;
        vec3 col = glm::mix(vec3(1.0f, 0.85f, 0.65f), vec3(0.65f, 0.75f, 1.0f), (float)clampd(sfr * 0.35 * (spiral || g.type == 4 ? 1 : 0.2), 0, 0.7));
        float qa = (float)smoothstepd(3, 8, px);
        if (qa < 1.0f && drawPoint) {
            float pl = (float)(L * (1.0 - qa));
            vec3 r(rel);
            pts.insert(pts.end(), {r.x, r.y, r.z, col.r, col.g, col.b, pl});
        }
        if (qa > 0.0f) {
            float sb = (float)(0.004 * L / (g.radius * g.radius));
            vec3 r(rel);
            vec3 nU(g.major), nV(glm::normalize(glm::cross(g.normal, g.major)));
            float seed = (float)((g.seed % 10000) / 10000.0);
            if (g.type != 2 && g.type != 5) {
                quads.push_back(vec4(r, (float)g.radius));
                quads.push_back(vec4(nU, (float)g.type));
                quads.push_back(vec4(nV, seed));
                quads.push_back(vec4(col, sb));
                quads.push_back(vec4((float)sfr, 0.0f, qa, 0.0f));
                quadOwner.push_back((int)i);
            }
            float br = (g.type == 2 || g.type == 5) ? 1.0f : (g.type == 3 ? 0.45f : 0.28f);
            float bsb = (g.type == 2 || g.type == 5) ? sb * 2.5f : sb * 0.6f;
            if (g.type != 4) {
                quads.push_back(vec4(r, (float)g.radius * br));
                quads.push_back(vec4(camR, (float)g.type));
                quads.push_back(vec4(camU, seed));
                quads.push_back(vec4(vec3(1.0f, 0.85f, 0.65f), bsb));
                quads.push_back(vec4(0.0f, 1.0f, qa, 0.0f));
                quadOwner.push_back((int)i);
            }
        }
    };
    const double fpx = v.focalPx;
    for (size_t i = 0; i < N; ++i) {
        const Galaxy& g = u.galaxies[i];
        if (g.group != 0) { cpuGalaxy(i, true); continue; }
        // Hubble flow: points are drawn on the GPU; only near ones need CPU work (cheap test)
        dvec3 rel = g.pos * a - v.camWorld;
        double d2 = glm::dot(rel, rel);
        double near = std::max(g.radius * fpx / 2.5, g.radius * 2.5);
        if (g.real || d2 < near * near) cpuGalaxy(i, false);
    }

    // Hubble-flow galaxies: static GPU buffer
    if (hubCount_ < 0) {
        std::vector<float> buf;
        for (const Galaxy& g : u.galaxies) {
            if (g.group != 0) continue;
            float sfrType = ((g.type == 2 || g.type == 3 || g.type == 5) ? 0.1f : 1.0f) * ((g.type <= 1 || g.type == 4) ? 1.0f : 0.2f);
            buf.insert(buf.end(), {(float)g.pos.x, (float)g.pos.y, (float)g.pos.z, (float)g.lum,
                                   (float)g.radius, (float)(g.tForm / 1e9), sfrType, 0.0f});
        }
        glBindBuffer(GL_ARRAY_BUFFER, hubVbo_);
        glBufferData(GL_ARRAY_BUFFER, buf.size() * 4, buf.data(), GL_STATIC_DRAW);
        hubCount_ = (int)(buf.size() / 8);
    }
    if (hubCount_ > 0 && a < 1e20) {
        const vec3 hi(v.camWorld), lo(v.camWorld - dvec3(hi));
        hubSh_.use();
        hubSh_.set("uViewProj", v.viewProj);
        hubSh_.set("uCamHi", hi);
        hubSh_.set("uCamLo", lo);
        hubSh_.set("uA", (float)a);
        hubSh_.set("uT", (float)(u.time.cosmic / 1e9));
        hubSh_.set("uEvo", (float)u.galaxyEvolution());
        hubSh_.set("uSFR", (float)u.galaxySFRBase());
        hubSh_.set("uMagLimit", galLimit);
        hubSh_.set("uPointScale", 1.0f);
        hubSh_.set("uFocalPx", (float)v.focalPx);
        glBindVertexArray(hubVao_);
        glDrawArrays(GL_POINTS, 0, hubCount_);
    }
    if (!pts.empty()) {
        galPtSh_.use();
        galPtSh_.set("uViewProj", v.viewProj);
        galPtSh_.set("uMagLimit", galLimit);
        galPtSh_.set("uPointScale", 1.0f);
        glBindVertexArray(galPtVao_);
        glBindBuffer(GL_ARRAY_BUFFER, galPtVbo_);
        glBufferData(GL_ARRAY_BUFFER, pts.size() * 4, pts.data(), GL_STREAM_DRAW);
        glDrawArrays(GL_POINTS, 0, (GLsizei)(pts.size() / 7));
    }
    // The 4 galaxies largest on screen become volumes, fading in from 40 to 80 px radius while
    // their flat pictures fade out.
    std::sort(volCand.begin(), volCand.end(), [](auto& a, auto& b) { return a.first > b.first; });
    volumes.clear();
    for (size_t k = 0; k < volCand.size() && k < 4; ++k)
        volumes.push_back({volCand[k].second, (float)smoothstepd(40.0, 80.0, volCand[k].first)});
    for (size_t q = 0; q < quadOwner.size(); ++q)
        for (auto& [gi, fade] : volumes)
            if (gi == quadOwner[q]) quads[q * 5 + 4].z *= 1.0f - fade;
    if (!quads.empty()) {
        galQuadSh_.use();
        galQuadSh_.set("uViewProj", v.viewProj);
        glBindVertexArray(galQVao_);
        glBindBuffer(GL_ARRAY_BUFFER, galQVbo_);
        glBufferData(GL_ARRAY_BUFFER, quads.size() * sizeof(vec4), quads.data(), GL_STREAM_DRAW);
        glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, (GLsizei)(quads.size() / 5));
    }
}

// Shape of a galaxy for the volume shader. The Milky Way uses the exact model its procedural stars
// come from; others are drawn from their type and seed, and well-known galaxies get their traits.
static GalaxyShape galaxyShape(const Galaxy& g, int idx, double mwMerge) {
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

Renderer::GalaxyStars& Renderer::galaxyStars(Universe& u, int gi) {
    for (auto& gs : galStars_) if (gs.idx == gi) { gs.lastFrame = frameNo_; return gs; }
    // keep at most six galaxies' stars; replace the one unused the longest
    GalaxyStars* slot = nullptr;
    if (galStars_.size() < 6) { galStars_.emplace_back(); slot = &galStars_.back(); }
    else {
        slot = &galStars_[0];
        for (auto& gs : galStars_) if (gs.lastFrame < slot->lastFrame) slot = &gs;
    }
    const Galaxy& g = u.galaxies[gi];
    GalaxyShape shape = galaxyShape(g, gi, u.milkyWayMergeFactor());
    const double scale = g.radius / 15000.0;
    const int N = (int)clampd(g.lum / 5e10 * 80000.0, 15000.0, 100000.0);
    std::vector<ProcStar> buf;
    buf.reserve(N);
    Rng r(g.seed ^ 0x57A25EEDull);
    for (int k = 0; k < N; ++k) {
        mw::SampledStar st = mw::sampleShapedStar(r, shape, g.tForm, u.tJ2000);
        dvec3 p = st.pos * scale;                       // galaxy-local pc
        buf.push_back({(float)p.x, (float)p.y, (float)p.z, (float)st.mass, (float)(st.birth0 / 1e9),
                       (float)(st.tEnd / 1e9), -1.0f, st.regen ? 1.0f : 0.0f});
    }
    if (!slot->vao) {
        glGenVertexArrays(1, &slot->vao);
        glGenBuffers(1, &slot->vbo);
        glBindVertexArray(slot->vao);
        glBindBuffer(GL_ARRAY_BUFFER, slot->vbo);
        glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 32, (void*)0);
        glEnableVertexAttribArray(1); glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, 32, (void*)12);
        glEnableVertexAttribArray(2); glVertexAttribPointer(2, 1, GL_FLOAT, GL_FALSE, 32, (void*)28);
    }
    glBindBuffer(GL_ARRAY_BUFFER, slot->vbo);
    glBufferData(GL_ARRAY_BUFFER, buf.size() * sizeof(ProcStar), buf.data(), GL_STATIC_DRAW);
    slot->idx = gi;
    slot->count = (int)buf.size();
    slot->lastFrame = frameNo_;
    return *slot;
}

void Renderer::drawGalaxyStars(Universe& u, const ViewInfo& v, const RenderSettings& s, const std::vector<std::pair<int, float>>& volumes) {
    if (volumes.empty()) return;
    // the star program still holds this frame's settings from drawStars (time, flashes, limits)
    starSh_.use();
    starSh_.set("uProcedural", 1);
    starSh_.set("uExtinction", 0.0f);      // the Milky Way's dust model does not apply out there
    starSh_.set("uSelPos", vec3(1e30f));
    for (auto& [gi, fade] : volumes) {
        const Galaxy& g = u.galaxies[gi];
        double bright = u.galaxyBrightness(g);
        if (fade <= 0.0f || bright < 0.003) continue;
        GalaxyStars& gs = galaxyStars(u, gi);
        const double scale = g.radius / 15000.0;
        dmat3 B(g.major, glm::normalize(glm::cross(g.normal, g.major)), g.normal);
        dvec3 local = glm::transpose(B) * (v.camWorld - u.galaxyWorld(g));   // camera in galaxy pc
        vec3 hi(local), lo(local - dvec3(hi));
        starSh_.set("uCamHi", hi);
        starSh_.set("uCamLo", lo);
        starSh_.set("uRot", mat3(B));
        // As for the Milky Way's sample: seen from outside, the sample stands in for the whole
        // galaxy, so its brightness is kept independent of distance and of the sample size.
        double dIn = glm::length(local) / (12000.0 * scale);
        double boost = std::max(1.0, dIn * dIn * 120000.0 / std::max(gs.count, 1)) * fade * std::min(bright, 1.5);
        starSh_.set("uLumBoost", (float)boost);
        starSh_.set("uFadeNear", 1e-3f);
        glBindVertexArray(gs.vao);
        glDrawArrays(GL_POINTS, 0, gs.count);
    }
    starSh_.set("uExtinction", 8.0f);
}

void Renderer::drawGlow(Universe& u, const ViewInfo& v, const RenderSettings& s, int gi, float fade) {
    const Galaxy& g = u.galaxies[gi];
    double bright = u.galaxyBrightness(g);
    if (bright < 0.003 || fade <= 0.0f) return;
    dvec3 center = u.galaxyWorld(g);
    double scale = g.radius / 15000.0;
    dmat3 B;
    if (gi == 0) B = u.corotToWorld();
    else B = dmat3(g.major, glm::normalize(glm::cross(g.normal, g.major)), g.normal);
    dmat3 toLocal = glm::transpose(B);
    dvec3 local = toLocal * (v.camWorld - center) / (1000.0 * scale);
    if (glm::length(local) > 1e7) return;

    // Only shade the galaxy's part of the screen (its bounding sphere), unless we are inside it.
    const double boundR = 30000.0 * scale;               // covers the shader's box
    dvec3 rel = center - v.camWorld;
    double dist = glm::length(rel);
    int x0 = 0, y0 = 0, x1 = w_, y1 = h_;
    if (dist > boundR * 1.05) {
        dvec3 c = glm::conjugate(v.orient) * rel;        // camera space, looking down -z
        if (c.z > boundR) return;                         // entirely behind the camera
        if (-c.z > boundR) {
            double rpx = std::tan(std::asin(boundR / dist)) * v.focalPx * 1.15 + 2;
            double cx = w_ * 0.5 + v.focalPx * c.x / -c.z, cy = h_ * 0.5 + v.focalPx * c.y / -c.z;   // y up
            x0 = (int)std::max(0.0, cx - rpx); x1 = (int)std::min((double)w_, cx + rpx);
            y0 = (int)std::max(0.0, cy - rpx); y1 = (int)std::min((double)h_, cy + rpx);
            if (x1 <= x0 || y1 <= y0) return;
        }
    }
    float gs = (float)glow_.w / w_;
    glEnable(GL_SCISSOR_TEST);
    glScissor((int)(x0 * gs), (int)(y0 * gs), (int)std::ceil((x1 - x0) * gs) + 1, (int)std::ceil((y1 - y0) * gs) + 1);

    glBindFramebuffer(GL_FRAMEBUFFER, glow_.fbo);
    glViewport(0, 0, glow_.w, glow_.h);
    glClearColor(0, 0, 0, 0);
    glClear(GL_COLOR_BUFFER_BIT);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    GalaxyShape p = galaxyShape(g, gi, u.milkyWayMergeFactor());
    glowSh_.use();
    glowSh_.set("uDepth", 0.0f);
    glowSh_.set("uCam", vec3(local));
    glowSh_.set("uToLocal", mat3(toLocal));
    glowSh_.set("uRight", vec3(v.right()));
    glowSh_.set("uUp", vec3(v.up()));
    glowSh_.set("uFwd", vec3(v.fwd()));
    float ty = (float)std::tan(v.fovY / 2);
    glowSh_.set("uTan", vec2(ty * v.w / v.h, ty));
    // external galaxies are seen from outside, where the inside-tuned scale was ~2.5x too dim
    // compared with their flat pictures
    float ext = gi == 0 ? 1.0f : 2.5f;
    glowSh_.set("uBright", (float)(0.22 * bright * (g.lum / 5e10) / (scale * scale)) * s.glowGain * fade * ext);
    glowSh_.set("uSFR", (float)u.galaxySFR(g));
    glowSh_.set("uScale", (float)scale);
    glowSh_.set("uSeed", (float)(g.seed % 1000));
    glowSh_.set("uSteps", 96);
    glowSh_.set("uArms", p.arms); glowSh_.set("uPitch", p.pitch); glowSh_.set("uArmPhase", p.phase);
    glowSh_.set("uArmR0", p.r0); glowSh_.set("uArmSharp", p.sharp); glowSh_.set("uRagged", p.ragged);
    glowSh_.set("uDiskH", p.diskH); glowSh_.set("uDiskZ", p.diskZ); glowSh_.set("uInnerHole", p.innerHole);
    glowSh_.set("uBulge", p.bulge); glowSh_.set("uBulgeR", p.bulgeR); glowSh_.set("uBulgeQ", p.bulgeQ);
    glowSh_.set("uBar", p.bar); glowSh_.set("uBarAngle", p.barAngle); glowSh_.set("uBarLen", p.barLen);
    glowSh_.set("uDust", p.dust); glowSh_.set("uHII", p.hii); glowSh_.set("uMorph", p.morph);
    glowSh_.set("uEllQ", p.ellQ); glowSh_.set("uIrregular", p.irregular);
    glowSh_.set("uYoungGain", gi == 0 ? 1.0f : 1.8f);
    glBindVertexArray(emptyVao_);
    glDrawArrays(GL_TRIANGLES, 0, 3);

    glScissor(x0, y0, x1 - x0, y1 - y0);
    glBindFramebuffer(GL_FRAMEBUFFER, hdr_.fbo);
    glViewport(0, 0, w_, h_);
    glEnable(GL_DEPTH_TEST);
    depthFarTest(reversedZ);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE);
    compSh_.use();
    compSh_.set("uDepth", 0.0f);
    compSh_.set("uGain", (float)mixd(0.3, 1.0, smoothstepd(25.0, 45.0, glm::length(local))));
    compSh_.set("uGamma", (float)mixd(1.0, gi == 0 ? 0.8 : 0.9, smoothstepd(25.0, 45.0, glm::length(local))));
    compSh_.set("uTex", 0);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, glow_.color);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glDepthFunc(GL_GREATER);
    glDisable(GL_SCISSOR_TEST);
}

// ---------------------------------------------------------------------------- stars
// Glare and corona belong to a star too small to resolve; once its disc is large on screen they
// would wash over it, so they fade with the disc's apparent radius in pixels.
static float resolvedFade(double discPx) { return (float)(1.0 / (1.0 + std::pow(discPx / 40.0, 1.5))); }

// Typical geometric albedos (Solar System values for the corresponding kinds of world).
static double geometricAlbedo(PlanetType t) {
    switch (t) {
    case PlanetType::Rocky: return 0.14;      // Mercury, the Moon
    case PlanetType::Desert: return 0.17;     // Mars
    case PlanetType::Terran: return 0.37;     // Earth
    case PlanetType::Ocean: return 0.30;
    case PlanetType::Ice: return 0.65;        // Europa, Enceladus (lower for dirty ice)
    case PlanetType::Lava: return 0.10;
    case PlanetType::Venus: return 0.69;
    case PlanetType::Gas: return 0.52;        // Jupiter, Saturn
    case PlanetType::IceGiant: return 0.45;   // Uranus, Neptune
    case PlanetType::HotJupiter: return 0.05;
    case PlanetType::Hazy: return 0.22;       // Titan
    default: return 0.3;
    }
}

// Average disc colour of a body as seen from afar (clouds whiten Earth-like and cloudy worlds).
// Disc-averaged colour of a body seen from afar, in linear light: the mean of its real surface
// map where it has one (equal-area weighted), otherwise of its procedural palette. Cloudy worlds
// are whitened by their cover (Earth is ~2/3 cloud).
static vec3 reflectorColour(const Body& b, TextureCache& tex, const std::string& texDir, bool solarSystem) {
    vec3 c = (b.col[0] + b.col[1] + b.col[2]) / 3.0f;
    if (solarSystem && b.real) {
        std::string n = toLower(b.name);
        std::string map = n == "earth" ? "earth_daymap.jpg" : n == "venus" ? "venus_atmosphere.jpg" : n + ".jpg";
        float a[3];
        if (tex.average(texDir, map, a)) c = vec3(a[0], a[1], a[2]);
    }
    if (b.type == PlanetType::Terran || b.type == PlanetType::Ocean) c = glm::mix(c, vec3(0.9f, 0.92f, 0.95f), 0.6f);
    if (b.type == PlanetType::Venus && !(solarSystem && b.real)) c = glm::mix(c, vec3(1.0f, 0.97f, 0.9f), 0.4f);
    return c / std::max(std::max(c.r, c.g), std::max(c.b, 1e-3f));
}

void Renderer::drawStars(Universe& u, const ViewInfo& v, const RenderSettings& s, const std::vector<uint64_t>& active) {
    const dmat3 R = u.corotToWorld();
    const dvec3 camCorot = glm::transpose(R) * v.camWorld;
    const vec3 hi(camCorot);
    const vec3 lo(camCorot - dvec3(hi));
    starSh_.use();
    starSh_.set("uViewProj", v.viewProj);
    starSh_.set("uCamHi", hi);
    starSh_.set("uCamLo", lo);
    starSh_.set("uRot", mat3(R));
    starSh_.set("uT", (float)(u.time.cosmic / 1e9));
    starSh_.set("uFlash", (float)(u.flashDur / 1e9));
    // Keep roughly a handful of procedural supernovae on screen at any time rate: the number
    // visible at once grows with the flash length, so draw a shrinking fraction of them.
    starSh_.set("uSNFraction", (float)std::min(1.0, 8000.0 / u.flashDur));
    vec3 selPos(1e30f);
    if (s.selected.kind == ObjRef::Star)
        if (System* ss = u.system(s.selected.sys); ss && ss->star.catalogIdx < 0) selPos = vec3(ss->star.corotPos);
    starSh_.set("uSelPos", selPos);
    starSh_.set("uMagLimit", s.magLimit);
    starSh_.set("uPointScale", 1.0f);
    starSh_.set("uMaxPoint", std::min(128.0f, maxPointSize_));
    starSh_.set("uGlareStyle", s.glareStyle);
    starSh_.set("uTime", realTime_);
    // ~0.8 magnitudes of extinction per kpc in the plane near the Sun, far more towards the centre
    starSh_.set("uExtinction", 8.0f);
    float bandR[8] = {0};
    const auto& bands = SectorManager::bands();
    for (size_t i = 0; i < bands.size() && i < 8; ++i) bandR[i] = (float)bands[i].radius;
    glUniform1fv(starSh_.loc("uBandR"), 8, bandR);

    // galaxy-wide sample
    if (sampleCount_ == 0 && !u.galacticSample.empty()) {
        glBindBuffer(GL_ARRAY_BUFFER, sampleVbo_);
        glBufferData(GL_ARRAY_BUFFER, u.galacticSample.size() * sizeof(ProcStar), u.galacticSample.data(), GL_STATIC_DRAW);
        sampleCount_ = (int)u.galacticSample.size();
    }
    double dGC = glm::length(camCorot);
    bool insideDisk = dGC < 20000 && std::abs(camCorot.z) < 3000;
    starSh_.set("uProcedural", 1);
    // Seen from outside, the sample stands in for the whole galaxy: keep its total brightness
    // independent of how many sample stars there are (tuned at 120k).
    double sampleScale = 120000.0 / std::max<size_t>(u.galacticSample.size(), 1);
    starSh_.set("uLumBoost", (float)std::max(1.0, (dGC / 12000.0) * (dGC / 12000.0) * sampleScale));
    starSh_.set("uFadeNear", insideDisk ? 650.0f : 1e-3f);
    glBindVertexArray(sampleVao_);
    glDrawArrays(GL_POINTS, 0, sampleCount_);

    // sector stars
    if (sectorDirty_) {
        auto& st = u.sectors.stars();
        glBindBuffer(GL_ARRAY_BUFFER, sectorVbo_);
        glBufferData(GL_ARRAY_BUFFER, st.size() * sizeof(ProcStar), st.data(), GL_DYNAMIC_DRAW);
        sectorCount_ = (int)st.size();
        sectorDirty_ = false;
    }
    starSh_.set("uLumBoost", 1.0f);
    if (sectorCount_ > 0) {
        glBindVertexArray(sectorVao_);
        glDrawArrays(GL_POINTS, 0, sectorCount_);
    }

    // catalogue stars and planet dots (positions computed on the CPU in double precision)
    const size_t NC = u.catalog.size();
    double tc = u.time.cosmic;
    if (catStates_.size() != NC || std::abs(tc - lastStateTime_) > std::min(500.0, u.flashDur * 0.1) || lastFlash_ != u.flashDur) {
        catStates_.resize(NC);
        for (size_t i = 0; i < NC; ++i) catStates_[i] = stellar::evolve(u.catalog[i].model, tc, u.flashDur);
        lastStateTime_ = tc; lastFlash_ = u.flashDur;
    }
    std::vector<ProcStar> direct;
    direct.reserve(NC + 64);
    catalogBright.assign(NC, 0.0f);
    const double dt = u.time.j2000;
    double sk = std::sin(mw::KAPPA * dt) / mw::KAPPA, sn = std::sin(mw::NU * dt) / mw::NU, cn = std::cos(mw::NU * dt);
    if (std::abs(dt) > 1e15) { sk = 0; sn = 0; cn = 1; }
    for (size_t i = 0; i < NC; ++i) {
        const auto& c = u.catalog[i];
        const StarState& st = catStates_[i];
        if (st.L <= 0) continue;
        dvec3 corot(c.pos0.x + c.vel.x * sk, c.pos0.y + c.vel.y * sk, c.pos0.z * cn + c.vel.z * sn);
        dvec3 rel = R * corot - v.camWorld;
        double d = std::max(glm::length(rel), 1e-15);
        double mag = 4.74 - 2.5 * std::log10(st.L) + 5 * std::log10(d / 10);
        catalogBright[i] = (float)std::pow(10.0, -0.4 * (mag - s.magLimit));
        direct.push_back({(float)rel.x, (float)rel.y, (float)rel.z, (float)st.L, (float)st.T, 0, 0, 0});
    }
    for (uint64_t key : active) {
        System* sys = u.system(key);
        if (!sys) continue;
        StarState st = u.starState(sys->star);
        if (st.L <= 0) continue;
        dvec3 sp = u.starWorld(sys->star);
        for (size_t b = 0; b < sys->bodies.size(); ++b) {
            if (!u.bodyExists(*sys, (int)b)) continue;
            dvec3 bp = u.bodyWorld(*sys, (int)b);
            const Body& body = sys->bodies[b];
            double ds = std::max(glm::length(bp - sp), 1e-12);
            double rb = body.radius;
            dvec3 rel = bp - v.camWorld;
            double dc = std::max(glm::length(rel), 1e-15);
            // the point hands over to the rendered disc between ~1 and 4 px
            double px = rb / dc * v.focalPx;
            double w = 1.0 - smoothstepd(2.5, 4.0, px);
            if (w <= 0) continue;
            // Reflected light: geometric albedo x (R/d)^2 x Lambert phase function. This gives
            // e.g. Jupiter at opposition from Earth about magnitude -2.7, as observed.
            double cosA = clampd(glm::dot((sp - bp) / ds, -rel / dc), -1.0, 1.0);
            double alpha = std::acos(cosA);
            double phase = (std::sin(alpha) + (U::PI - alpha) * cosA) / U::PI;
            double Lr = st.L * geometricAlbedo(body.type) * (rb / ds) * (rb / ds) * phase;
            if (Lr <= 0) continue;
            // Match the point to the disc it is turning into: the shader's core peak is
            // min(0.05 b, 40); near 1-3 px we steer it towards the disc's own brightness
            // (lit surface brightness x area) so the switch-over does not pop.
            double mag = 4.74 - 2.5 * std::log10(Lr) + 5 * std::log10(dc / 10);
            double bRaw = std::pow(10.0, -0.4 * (mag - s.magLimit));
            double peakRaw = std::min(0.05 * bRaw, 40.0);
            double dAU = ds / U::AU;
            double li = clampd(1.25 * std::pow(st.L / (dAU * dAU), 0.3), 0.0, 6.0);   // as in drawSystems
            double peakDisc = 1.19 * px * px * 0.45 * li * phase;
            // Reflected light is shown on a compressed (log) scale: bright planets are clearly the
            // brightest points of their neighbourhood, but never saturate like stars and stay
            // consistent with the lit discs they turn into.
            double peakPoint = bRaw <= 1 ? peakRaw : std::min(peakRaw, 0.5 + 0.5 * std::log10(bRaw));
            double peak = mixd(peakPoint, peakDisc, smoothstepd(0.7, 3.0, px)) * w;
            if (peak <= 1e-6) continue;
            Lr *= (peak / 0.05) / bRaw;
            // reflected light = surface colour x the colour of the starlight falling on it
            vec3 c = reflectorColour(body, tex_, u.opt.dataDir + "/textures/", sys->star.catalogIdx == 0) *
                     stellar::blackbody(std::max(st.T, 1500.0));
            c /= std::max(std::max(c.r, c.g), std::max(c.b, 1e-3f));
            // T < 0 tells the shader this is a reflector with an explicit colour (a.z, a.w, regen slot)
            direct.push_back({(float)rel.x, (float)rel.y, (float)rel.z, (float)Lr, -1.0f, c.r, c.g, c.b});
        }
    }
    if (!direct.empty()) {
        starSh_.set("uProcedural", 0);
        glBindVertexArray(directVao_);
        glBindBuffer(GL_ARRAY_BUFFER, directVbo_);
        glBufferData(GL_ARRAY_BUFFER, direct.size() * sizeof(ProcStar), direct.data(), GL_STREAM_DRAW);
        glDrawArrays(GL_POINTS, 0, (GLsizei)direct.size());
    }
    // glare of nearby resolved stars, drawn over their discs
    std::vector<ProcStar> glare;
    for (uint64_t key : active) {
        System* sys = u.system(key);
        if (!sys) continue;
        StarState st = u.starState(sys->star);
        if (st.L <= 0) continue;
        dvec3 rel = u.starWorld(sys->star) - v.camWorld;
        double ds = glm::length(rel);
        double px = st.R * U::RSUN / ds * v.focalPx;
        if (px < 1.0) continue;
        // The glare is drawn without a depth test (it spreads beyond the disc), so check here
        // whether planets or moons nearer than the star cover it: fade by the hidden fraction.
        double rs = st.R * U::RSUN / ds;                 // star's angular radius
        double visible = 1.0;
        for (uint64_t k2 : active) {
            System* s2 = u.system(k2);
            if (!s2) continue;
            for (size_t b = 0; b < s2->bodies.size() && visible > 0; ++b) {
                if (!u.bodyExists(*s2, (int)b)) continue;
                dvec3 br = u.bodyWorld(*s2, (int)b) - v.camWorld;
                double db = glm::length(br);
                double R = s2->bodies[b].radius;
                if (db >= ds || db <= R) continue;           // behind the star, or camera inside
                double rb = std::asin(R / db);               // body's angular radius
                double sep = std::acos(clampd(glm::dot(br / db, rel / ds), -1.0, 1.0));
                double overlap = clampd((rb + rs - sep) / (2.0 * std::min(rb, rs)), 0.0, 1.0);
                double maxCover = std::min(1.0, (rb * rb) / (rs * rs));   // a small body only dims
                visible *= 1.0 - overlap * maxCover;
            }
        }
        if (visible <= 0.001) continue;
        glare.push_back({(float)rel.x, (float)rel.y, (float)rel.z, (float)(st.L * 0.02 * visible * resolvedFade(px)), (float)st.T, 0, 0, 0});
    }
    if (!glare.empty()) {
        glDisable(GL_DEPTH_TEST);
        starSh_.set("uProcedural", 0);
        starSh_.set("uMaxPoint", std::min(256.0f, maxPointSize_));
        glBindVertexArray(directVao_);
        glBindBuffer(GL_ARRAY_BUFFER, directVbo_);
        glBufferData(GL_ARRAY_BUFFER, glare.size() * sizeof(ProcStar), glare.data(), GL_STREAM_DRAW);
        glDrawArrays(GL_POINTS, 0, (GLsizei)glare.size());
        glEnable(GL_DEPTH_TEST);
    }
}

// Translucent shells (cloud deck, atmosphere, aurora) must cover each pixel exactly once:
// from outside draw the near (front, counter-clockwise) side, from inside the far side.
static void drawShell(GLuint vao, int count, bool inside) {
    glEnable(GL_CULL_FACE);
    glCullFace(inside ? GL_FRONT : GL_BACK);
    glBindVertexArray(vao);
    glDrawElements(GL_TRIANGLES, count, GL_UNSIGNED_INT, nullptr);
    glDisable(GL_CULL_FACE);
}

// ---------------------------------------------------------------------------- coronas
// Corona brightness follows the flux the camera receives, gently (the Sun at 1 AU = 2.5), and is
// capped close in so the glow never outshines the photosphere.
static float coronaIntensity(const StarState& st, double distPc) {
    double dAU = distPc / U::AU;
    double flux = st.L / std::max(dAU * dAU, 1e-12);
    float inten = (float)(2.5 * clampd(std::pow(flux, 0.2), 0.08, 2.0));
    if (st.phase == Phase::Supernova) inten *= 4.0f;
    if (st.phase == Phase::WhiteDwarf || st.phase == Phase::BlackDwarf) inten *= 0.4f;
    return inten;
}
void Renderer::drawCoronas(Universe& u, const ViewInfo& v, const std::vector<uint64_t>& active) {
    for (uint64_t key : active) {
        System* sys = u.system(key);
        if (!sys) continue;
        StarState st = u.starState(sys->star);
        if (st.L <= 0 || st.phase == Phase::Unborn || st.phase == Phase::BlackHole || st.phase == Phase::NeutronStar) continue;
        dvec3 rel = u.starWorld(sys->star) - v.camWorld;
        double d = glm::length(rel);
        double R = st.R * U::RSUN;
        if (d <= R * 1.05) continue;
        // Brightness follows the flux the camera receives, gently (the Sun at 1 AU = 2.5), and so
        // does the glow's angular size: ~5 deg half-width from Earth, ~2 deg from Jupiter, never
        // below apsides' ~0.37 deg, so from Neptune the Sun is still a blazing point.
        double dAU = d / U::AU;
        double flux = st.L / std::max(dAU * dAU, 1e-12);
        double half = std::max(R * 5.6, d * (0.0065 + 0.085 * clampd(std::pow(flux, 0.3), 0.0, 2.5)));
        float inten = coronaIntensity(st, d) * resolvedFade(R / d * v.focalPx);
        vec3 col = stellar::blackbody(std::max(st.T, 1500.0));
        col /= std::max(std::max(col.r, col.g), col.b);
        coronaSh_.use();
        coronaSh_.set("uViewProj", v.viewProj);
        coronaSh_.set("uCenter", vec3(rel));
        coronaSh_.set("uRight", vec3(v.right()));
        coronaSh_.set("uUp", vec3(v.up()));
        coronaSh_.set("uHalf", (float)half);
        coronaSh_.set("uDiskFrac", (float)std::min(R / half, 0.95));
        coronaSh_.set("uTime", realTime_);
        coronaSh_.set("uInner", glm::mix(vec3(1.0f, 0.99f, 0.95f), col, 0.25f));
        coronaSh_.set("uOuter", glm::mix(vec3(1.0f, 0.68f, 0.34f), col, 0.5f));
        coronaSh_.set("uIntensity", inten);
        glBlendFunc(GL_ONE, GL_ONE);
        glBindVertexArray(emptyVao_);
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    }
}

// ---------------------------------------------------------------------------- planetary systems
static dmat3 frameFromAxis(const dvec3& n) {
    dvec3 a = std::abs(n.z) < 0.9 ? dvec3(0, 0, 1) : dvec3(1, 0, 0);
    dvec3 x = glm::normalize(glm::cross(a, n));
    return dmat3(x, glm::cross(n, x), n);
}

// Simulated seconds for the weather. Wrapped on a multiple of both the 2-day advection phase and the
// 4.5-day cyclone life (their least common multiple is 18 days), so float precision holds forever.
static float cloudTime(const Universe& u) {
    const double period = 1555200.0 * 64.0;
    double s = std::fmod(u.time.j2000 * U::YEAR_S, period);
    if (s < 0) s += period;
    return (float)s;
}

// Real surface maps exist for the Solar System's planets, the Moon and the Sun (data/textures).
// Maps come in up to three resolutions (8k_/4k_/2k_ prefixes); TextureCache::best shows the 2k one
// at once and swaps in the largest when its background decode finishes.
Renderer::BodyTextures Renderer::texturesFor(const Universe& u, const System& sys, const Body& b, bool wantRelief) {
    BodyTextures t;
    if (sys.star.catalogIdx != 0 || !b.real) return t;
    const std::string dir = u.opt.dataDir + "/textures/";
    using F = TextureCache::Fmt;
    std::string n = toLower(b.name);
    if (n == "earth") {
        t.earth = true;
        t.day = tex_.best(dir, "earth_daymap.jpg", F::Srgb);
        t.night = tex_.best(dir, "earth_nightmap.jpg", F::Srgb);
        t.spec = tex_.best(dir, "earth_specular_map.png", F::Single);
        // the 8k relief map costs ~135 MB of video memory: only fetch it once Earth is big on screen
        if (wantRelief) t.norm = tex_.best(dir, "earth_normal_map.png", F::Linear);
    } else if (n == "venus") {
        t.day = tex_.best(dir, "venus_atmosphere.jpg", F::Srgb);   // what you see from space: clouds
    } else if (n == "mercury" || n == "moon" || n == "mars" || n == "jupiter" || n == "saturn" || n == "uranus" || n == "neptune") {
        t.day = tex_.best(dir, n + ".jpg", F::Srgb);
    }
    if (n == "saturn") t.ring = tex_.best(dir, "saturn_ring_alpha.png", F::SrgbAlpha);
    return t;
}

// Orientation of a body's surface (columns: longitude 0, longitude 90 E, north pole).
dmat3 Renderer::bodySpin(const Universe& u, const System& sys, int bi, const dvec3& bp) {
    const Body& body = sys.bodies[bi];
    auto frame = [](const dvec3& x0, const dvec3& n) {
        dvec3 x = glm::normalize(x0 - n * glm::dot(x0, n));
        return dmat3(x, glm::cross(n, x), n);
    };
    if (sys.star.catalogIdx == 0 && body.real && body.name == "Earth") {
        // Earth Rotation Angle: the real day/night pattern for the current date and time
        double D = u.time.j2000 * 365.25;
        double era = 2 * U::PI * (0.7790572732640 + 1.00273781191135448 * D);
        era = std::fmod(era, 2 * U::PI);
        const dmat3& E2G = frames::equatorialToGalactic();
        return frame(E2G * dvec3(std::cos(era), std::sin(era), 0), E2G * dvec3(0, 0, 1));
    }
    if (body.parent >= 0 && std::abs(std::abs(body.rotPeriod) - body.orbit.period) < 0.05 * body.orbit.period) {
        // tidally locked: longitude 0 (centre of the map) faces the parent planet
        dvec3 toParent = u.bodyWorld(sys, body.parent) - bp;
        if (glm::length(toParent) > 0) return frame(glm::normalize(toParent), body.pole);
    }
    double turns = u.time.j2000 / body.rotPeriod;
    double ang = 2 * U::PI * (turns - std::floor(turns));
    dvec3 a = std::abs(body.pole.z) < 0.9 ? dvec3(0, 0, 1) : dvec3(1, 0, 0);
    dvec3 x = glm::normalize(glm::cross(a, body.pole));
    return dmat3(x, glm::cross(body.pole, x), body.pole) * frames::rotZ(ang);
}

// Atmosphere settings, as vertical optical depths (column) and scale height in planet radii.
// Scale heights are exaggerated ~3x versus reality (keeping the column) so 16 samples suffice.
struct AtmosphereParams { bool on = false; vec3 colR{0}; float colM = 0; vec3 mieCol{1}; float g = 0.76f, H = 0.0045f; };
static AtmosphereParams atmosphereFor(const Body& b) {
    AtmosphereParams a;
    std::string n = toLower(b.name);
    auto set = [&](vec3 colR, float colM, vec3 mie, float g, float H) { a.on = true; a.colR = colR; a.colM = colM; a.mieCol = mie; a.g = g; a.H = H; };
    if (n == "earth" || (!b.real && (b.type == PlanetType::Terran || b.type == PlanetType::Ocean)))
        set(vec3(0.047f, 0.108f, 0.266f), 0.04f, vec3(1.0f), 0.76f, 0.0045f);
    else if (n == "mars" || (!b.real && b.type == PlanetType::Desert && b.hasAtm))
        set(vec3(0.004f, 0.008f, 0.018f), 0.3f, vec3(0.95f, 0.62f, 0.4f), 0.65f, 0.006f);
    else if (n == "venus" || b.type == PlanetType::Venus)
        set(vec3(0.04f, 0.06f, 0.1f), 0.35f, vec3(1.0f, 0.93f, 0.75f), 0.35f, 0.01f);   // the map already shows the cloud deck
    else if (n == "titan" || b.type == PlanetType::Hazy)
        set(vec3(0.03f, 0.03f, 0.04f), 1.2f, vec3(1.0f, 0.6f, 0.25f), 0.25f, 0.03f);  // thick, fairly isotropic orange haze
    else if (b.type == PlanetType::Gas)
        set(vec3(0.03f, 0.05f, 0.1f), 0.06f, vec3(1.0f, 0.95f, 0.85f), 0.7f, 0.004f);
    else if (b.type == PlanetType::IceGiant)
        set(vec3(0.03f, 0.08f, 0.16f), 0.04f, vec3(0.85f, 0.95f, 1.0f), 0.7f, 0.004f);
    else if (b.type == PlanetType::HotJupiter)
        set(vec3(0.02f, 0.02f, 0.03f), 0.12f, vec3(0.9f, 0.55f, 0.4f), 0.7f, 0.005f);
    return a;
}

void Renderer::drawSystems(Universe& u, const ViewInfo& v, const RenderSettings&, const std::vector<uint64_t>& active) {
    for (uint64_t key : active) {
        System* sys = u.system(key);
        if (!sys) continue;
        StarState st = u.starState(sys->star);
        dvec3 sp = u.starWorld(sys->star);
        // star sphere
        if (st.phase != Phase::Unborn) {
            dvec3 rel = sp - v.camWorld;
            double R = st.R * U::RSUN;
            double px = R / glm::length(rel) * v.focalPx;
            if (px > 0.5) {
                sunSh_.use();
                sunSh_.set("uViewProj", v.viewProj);
                sunSh_.set("uCenter", vec3(rel));
                sunSh_.set("uRadius", (float)R);
                sunSh_.set("uSpin", mat3(frameFromAxis(dvec3(0, 0, 1))));
                vec3 c = stellar::blackbody(st.T);
                c /= std::max(std::max(c.r, c.g), c.b);
                // the photosphere is always the brightest thing in view: well above its own corona
                float inten = st.phase == Phase::BlackHole ? 0.0f
                            : (st.phase == Phase::Supernova ? 200.0f
                               : std::max(4.0f, 3.0f * coronaIntensity(st, glm::length(rel)) * resolvedFade(px)));
                if (st.phase == Phase::BlackDwarf) inten = 0.02f;
                sunSh_.set("uColor", c);
                sunSh_.set("uIntensity", inten);
                sunSh_.set("uTime", realTime_);
                sunSh_.set("uSeed", (float)(sys->star.seed % 100));
                GLuint sunTex = sys->star.catalogIdx == 0 && st.phase == Phase::MainSequence
                                    ? tex_.best(u.opt.dataDir + "/textures/", "sun.jpg", TextureCache::Fmt::Srgb) : 0;
                sunSh_.set("uTexMode", sunTex ? 1 : 0);
                sunSh_.set("uTex", 0);
                glActiveTexture(GL_TEXTURE0);
                glBindTexture(GL_TEXTURE_2D, sunTex);
                glBindVertexArray(sphereVao_);
                glDrawElements(GL_TRIANGLES, sphereCount_, GL_UNSIGNED_INT, nullptr);
            }
        }
        if (sys->bodies.empty()) continue;
        vec3 starCol = stellar::blackbody(std::max(st.T, 1000.0));
        starCol /= std::max(std::max(starCol.r, starCol.g), starCol.b);
        planetSh_.use();
        planetSh_.set("uViewProj", v.viewProj);
        planetSh_.set("uTime", realTime_);
        planetSh_.set("uAmbient", 0.012f);
        for (size_t b = 0; b < sys->bodies.size(); ++b) {
            const Body& body = sys->bodies[b];
            if (!u.bodyExists(*sys, (int)b)) continue;
            dvec3 bp = u.bodyWorld(*sys, (int)b);
            dvec3 rel = bp - v.camWorld;
            double dist = glm::length(rel);
            double px = body.radius / dist * v.focalPx;
            if (px < 1.0) continue;
            dvec3 toStar = sp - bp;
            double dAU = glm::length(toStar) / U::AU;
            double flux = st.L / std::max(dAU * dAU, 1e-12);
            float li = (float)clampd(1.25 * std::pow(flux, 0.3), 0.0, 6.0);
            dmat3 spin = bodySpin(u, *sys, (int)b, bp);
            // surface maps
            BodyTextures bt = texturesFor(u, *sys, body, px > 100.0);
            planetSh_.set("uTexMode", bt.day ? 1 : 0);
            planetSh_.set("uHasNight", bt.night ? 1.0f : 0.0f);
            double year = 2000.0 + u.time.j2000;
            planetSh_.set("uCityLights", (float)smoothstepd(1880.0, 1990.0, year));
            // Earth (apsides): weather, ocean mask, relief
            planetSh_.set("uWeather", bt.earth && bt.day ? 1 : 0);
            // As in apsides, Earth is lit only by the Sun: no ambient fill, so the night side is
            // dark apart from its city lights. Other bodies keep a faint ambient.
            planetSh_.set("uAmbient", bt.earth ? 0.0f : 0.012f);
            planetSh_.set("uHasSpec", bt.spec ? 1.0f : 0.0f);
            planetSh_.set("uHasNorm", bt.norm ? 1.0f : 0.0f);
            planetSh_.set("uNormStr", 2.2f);
            planetSh_.set("uNormY", -1.0f);          // the map's green channel points south
            planetSh_.set("uToBody", mat3(glm::transpose(spin)));
            planetSh_.set("uCloudH", (float)(10.0 / body.radiusKm));   // cloud tops ~10 km up
            planetSh_.set("uCloudSeed", cloudSeed_);
            planetSh_.set("uCloudT", cloudTime(u));
            planetSh_.set("uDayTex", 0); planetSh_.set("uNightTex", 1); planetSh_.set("uRingTex", 3);
            planetSh_.set("uSpecTex", 4); planetSh_.set("uNormTex", 5);
            GLuint tx[6] = {bt.day, bt.night, 0, bt.ring, bt.spec, bt.norm};
            for (int k = 0; k < 6; ++k) { glActiveTexture(GL_TEXTURE0 + k); glBindTexture(GL_TEXTURE_2D, tx[k]); }
            glActiveTexture(GL_TEXTURE0);
            // eclipses: up to 4 bodies between this one and the star, nearest in angle first
            double starR = std::max(st.R * U::RSUN, 1e-30);
            dvec3 Ld = glm::normalize(toStar);
            double sunAng = starR / glm::length(toStar);
            std::vector<std::pair<double, vec4>> occ;
            for (size_t o = 0; o < sys->bodies.size(); ++o) {
                if (o == b || !u.bodyExists(*sys, (int)o)) continue;
                dvec3 op = u.bodyWorld(*sys, (int)o);
                dvec3 c = op - bp;
                double t = glm::dot(c, Ld);
                if (t <= 0) continue;
                double miss = glm::length(c - Ld * t);
                double reach = body.radius + sys->bodies[o].radius + t * sunAng;
                if (miss > reach) continue;
                occ.push_back({miss / reach, vec4(vec3(op - v.camWorld), (float)sys->bodies[o].radius)});
            }
            std::sort(occ.begin(), occ.end(), [](auto& x, auto& y) { return x.first < y.first; });
            vec4 occArr[4];
            int nOcc = (int)std::min<size_t>(4, occ.size());
            for (int k = 0; k < nOcc; ++k) occArr[k] = occ[k].second;
            planetSh_.set("uNumOcc", nOcc);
            if (nOcc) glUniform4fv(planetSh_.loc("uOcc"), nOcc, &occArr[0][0]);
            planetSh_.set("uSunAngR", (float)sunAng);
            // the planet's own rings shadow its surface
            planetSh_.set("uRingIn", (float)body.ringIn);
            planetSh_.set("uRingOut", (float)body.ringOut);
            planetSh_.set("uRingN", vec3(body.pole));
            planetSh_.set("uRingHasTex", bt.ring ? 1 : 0);
            planetSh_.set("uCenter", vec3(rel));
            planetSh_.set("uRadius", (float)body.radius);
            planetSh_.set("uSpin", mat3(spin));
            planetSh_.set("uLightDir", vec3(glm::normalize(toStar)));
            planetSh_.set("uLightCol", starCol * li);
            planetSh_.set("uType", (int)body.type);
            planetSh_.set("uCol0", body.col[0]);
            planetSh_.set("uCol1", body.col[1]);
            planetSh_.set("uCol2", body.col[2]);
            planetSh_.set("uAtm", body.atm);
            planetSh_.set("uHasAtm", (body.hasAtm && !atmosphereFor(body).on) ? 1.0f : 0.0f);
            planetSh_.set("uSeed", (float)(body.seed % 1000) / 1000.0f);
            planetSh_.set("uTeq", (float)u.bodyTeq(*sys, (int)b));
            glBindVertexArray(sphereVao_);
            glDrawElements(GL_TRIANGLES, sphereCount_, GL_UNSIGNED_INT, nullptr);
        }
    }
}

void Renderer::drawSystemOverlays(Universe& u, const ViewInfo& v, const RenderSettings& s, const std::vector<uint64_t>& active) {
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    for (uint64_t key : active) {
        System* sys = u.system(key);
        if (!sys) continue;
        StarState st = u.starState(sys->star);
        dvec3 sp = u.starWorld(sys->star);
        vec3 starCol = stellar::blackbody(std::max(st.T, 1000.0));
        starCol /= std::max(std::max(starCol.r, starCol.g), starCol.b);
        // protoplanetary disc around very young stars
        if ((st.phase == Phase::Protostar || (st.phase == Phase::MainSequence && st.age < 2e7)) && !sys->bodies.empty()) {
            double outer = 60 * U::AU * std::sqrt(std::max(sys->star.model.mass, 0.2));
            dmat3 f = frameFromAxis(sys->bodies[0].orbit.basis[2]);
            ringSh_.use();
            ringSh_.set("uViewProj", v.viewProj);
            ringSh_.set("uCenter", vec3(sp - v.camWorld));
            ringSh_.set("uAxisU", vec3(f[0])); ringSh_.set("uAxisV", vec3(f[1]));
            ringSh_.set("uInner", (float)(0.05 * U::AU)); ringSh_.set("uOuter", (float)outer);
            ringSh_.set("uMode", 1.0f);
            ringSh_.set("uHasTex", 0);
            ringSh_.set("uSeed", (float)(sys->star.seed % 100));
            ringSh_.set("uLightCol", starCol * (float)clampd(std::pow(st.L, 0.2), 0.3, 3.0));
            glBindVertexArray(emptyVao_);
            glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
        }
        double expansion = u.orbitExpansion(*sys);
        // Earth's cloud deck and aurora (apsides): the deck goes under the atmosphere pass
        int earthIdx = -1;
        if (sys->star.catalogIdx == 0)
            for (size_t b = 0; b < sys->bodies.size(); ++b)
                if (sys->bodies[b].real && sys->bodies[b].name == "Earth" && u.bodyExists(*sys, (int)b)) earthIdx = (int)b;
        dmat3 earthSpin(1.0);
        dvec3 earthRel(0);
        double earthPx = 0;
        if (earthIdx >= 0) {
            const Body& e = sys->bodies[earthIdx];
            dvec3 ep = u.bodyWorld(*sys, earthIdx);
            earthRel = ep - v.camWorld;
            earthPx = e.radius / glm::length(earthRel) * v.focalPx;
            earthSpin = bodySpin(u, *sys, earthIdx, ep);
            dvec3 toStar = sp - ep;
            double dAU = glm::length(toStar) / U::AU;
            float li = (float)clampd(1.25 * std::pow(st.L / std::max(dAU * dAU, 1e-12), 0.3), 0.0, 6.0);
            if (earthPx > 3.0 && !(dbg & 32)) {
                cloudSh_.use();
                cloudSh_.set("uViewProj", v.viewProj);
                cloudSh_.set("uCenter", vec3(earthRel));
                cloudSh_.set("uRadius", (float)(e.radius * (1.0 + 10.0 / e.radiusKm)));
                cloudSh_.set("uSpin", mat3(earthSpin));
                cloudSh_.set("uLightDir", vec3(glm::normalize(toStar)));
                cloudSh_.set("uLightCol", starCol * li);
                cloudSh_.set("uFade", (float)(1.0 - 0.8 * smoothstepd(340.0, 520.0, u.bodyTeq(*sys, earthIdx))));
                cloudSh_.set("uCloudSeed", cloudSeed_);
                cloudSh_.set("uCloudT", cloudTime(u));
                glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
                drawShell(sphereVao_, sphereCount_, glm::length(earthRel) < e.radius * (1.0 + 10.0 / e.radiusKm));
            }
        }
        // atmospheres: dst * transmittance + in-scattered light
        for (size_t b = 0; b < sys->bodies.size(); ++b) {
            const Body& body = sys->bodies[b];
            AtmosphereParams ap = atmosphereFor(body);
            if (!ap.on || !u.bodyExists(*sys, (int)b) || (dbg & 64)) continue;
            dvec3 bp = u.bodyWorld(*sys, (int)b);
            dvec3 rel = bp - v.camWorld;
            double dist = glm::length(rel);
            if (body.radius / dist * v.focalPx < 2.0) continue;
            float top = 1.0f + 7.0f * ap.H;
            dvec3 toStar = sp - bp;
            double dAU = glm::length(toStar) / U::AU;
            float li = (float)clampd(1.25 * std::pow(st.L / std::max(dAU * dAU, 1e-12), 0.3), 0.0, 6.0);
            atmSh_.use();
            atmSh_.set("uViewProj", v.viewProj);
            atmSh_.set("uCenter", vec3(rel));
            atmSh_.set("uRadius", (float)(body.radius * top));          // shell mesh radius
            atmSh_.set("uSpin", mat3(1.0f));
            atmSh_.set("uTop", top);
            atmSh_.set("uH", ap.H);
            atmSh_.set("uBetaR", ap.colR / ap.H);
            atmSh_.set("uBetaM", ap.colM / ap.H);
            atmSh_.set("uMieCol", ap.mieCol);
            atmSh_.set("uG", ap.g);
            atmSh_.set("uLightDir", vec3(glm::normalize(toStar)));
            atmSh_.set("uLightCol", starCol * li);
            atmSh_.set("uInside", dist < body.radius * top ? 1.0f : 0.0f);
            atmSh_.set("uPlanetR", (float)body.radius);
            glBlendFunc(GL_ONE, GL_SRC_ALPHA);
            drawShell(sphereVao_, sphereCount_, dist < body.radius * top);
            glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        }
        // aurora (apsides): emissive shell 80-400 km over Earth, added on top
        if (earthIdx >= 0 && earthPx > 20.0 && !(dbg & 128)) {
            const Body& e = sys->bodies[earthIdx];
            double ri = 1.0 + 80.0 / e.radiusKm, ro = 1.0 + 400.0 / e.radiusKm;
            auroraSh_.use();
            auroraSh_.set("uViewProj", v.viewProj);
            auroraSh_.set("uCenter", vec3(earthRel));
            auroraSh_.set("uRadius", (float)(e.radius * ro));          // shell mesh
            auroraSh_.set("uSpin", mat3(1.0f));
            auroraSh_.set("uPlanetR", (float)e.radius);
            auroraSh_.set("uRi", (float)ri);
            auroraSh_.set("uRo", (float)ro);
            auroraSh_.set("uKmPerR", (float)e.radiusKm);
            auroraSh_.set("uSunDir", vec3(glm::normalize(sp - (earthRel + v.camWorld))));
            auroraSh_.set("uToBody", mat3(glm::transpose(earthSpin)));
            auroraSh_.set("uTime", realTime_);
            auroraSh_.set("uIntensity", 4.0f);
            auroraSh_.set("uInside", glm::length(earthRel) < e.radius * ro ? 1.0f : 0.0f);
            glBlendFunc(GL_ONE, GL_ONE);
            drawShell(sphereVao_, sphereCount_, glm::length(earthRel) < e.radius * ro);
            glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        }
        for (size_t b = 0; b < sys->bodies.size(); ++b) {
            const Body& body = sys->bodies[b];
            if (!u.bodyExists(*sys, (int)b)) continue;
            dvec3 bp = u.bodyWorld(*sys, (int)b);
            dvec3 rel = bp - v.camWorld;
            double dist = glm::length(rel);
            // rings
            if (body.ringOut > 0 && body.ringOut / dist * v.focalPx > 1.5) {
                dmat3 f = frameFromAxis(body.pole);
                dvec3 toStar = glm::normalize(sp - bp);
                double dAU = glm::length(sp - bp) / U::AU;
                float li = (float)clampd(1.25 * std::pow(st.L / (dAU * dAU), 0.3), 0, 6);
                ringSh_.use();
                ringSh_.set("uViewProj", v.viewProj);
                ringSh_.set("uCenter", vec3(rel));
                ringSh_.set("uAxisU", vec3(f[0])); ringSh_.set("uAxisV", vec3(f[1]));
                ringSh_.set("uInner", (float)body.ringIn); ringSh_.set("uOuter", (float)body.ringOut);
                ringSh_.set("uPlanetR", (float)body.radius);
                ringSh_.set("uLightDir", vec3(toStar));
                ringSh_.set("uLightCol", starCol * li);
                ringSh_.set("uColor", glm::mix(body.col[2], vec3(0.8f, 0.75f, 0.65f), 0.5f));
                ringSh_.set("uMode", 0.0f);
                ringSh_.set("uSeed", (float)(body.seed % 100));
                GLuint ringTex = texturesFor(u, *sys, body).ring;
                ringSh_.set("uHasTex", ringTex ? 1 : 0);
                ringSh_.set("uTex", 0);
                glActiveTexture(GL_TEXTURE0);
                glBindTexture(GL_TEXTURE_2D, ringTex);
                glBindVertexArray(emptyVao_);
                glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
            }
            // orbit line
            if (!s.orbits) continue;
            dvec3 parentPos = body.parent < 0 ? sp : u.bodyWorld(*sys, body.parent);
            double scale = body.parent < 0 ? expansion : 1.0;
            double orbitPx = body.orbit.a * scale / glm::length(parentPos - v.camWorld) * v.focalPx;
            if (orbitPx < 12) continue;
            std::vector<vec3> pts;
            const int SEG = 180;
            for (int k = 0; k < SEG; ++k) {
                double nu = 2 * U::PI * k / SEG;
                pts.push_back(vec3(parentPos + body.orbit.pointAtTrueAnomaly(nu) * scale - v.camWorld));
            }
            bool sel = s.selected.kind == ObjRef::Body && s.selected.sys == key && s.selected.idx == (int)b;
            vec4 col = sel ? vec4(1.0f, 0.8f, 0.3f, 0.8f) : body.parent < 0 ? vec4(0.35f, 0.55f, 1.0f, 0.35f) : vec4(0.6f, 0.6f, 0.6f, 0.25f);
            if (!body.real) col = sel ? col : vec4(0.4f, 0.8f, 0.5f, 0.3f);
            drawLines(pts, GL_LINE_LOOP, col, v);
        }
        // belts
        if (!sys->belt.empty() && st.phase != Phase::Unborn && st.age > 2e7) {
            std::vector<vec3> pts;
            pts.reserve(sys->belt.size());
            for (auto& o : sys->belt) pts.push_back(vec3(sp + o.positionAt(u.time.j2000) * expansion - v.camWorld));
            drawLines(pts, GL_POINTS, vec4(0.65f, 0.6f, 0.55f, 0.55f), v, 1.5f);
        }
    }
    glDepthMask(GL_TRUE);
}
