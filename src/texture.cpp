#include "texture.h"
#include <iostream>
#include <algorithm>
#include <fstream>
#include <thread>
#include <cmath>

#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_JPEG
#define STBI_ONLY_PNG
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wmisleading-indentation"
#endif
#include "third_party/stb_image.h"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

static int channelsFor(TextureCache::Fmt f) {
    switch (f) {
    case TextureCache::Fmt::SrgbAlpha: return 4;
    case TextureCache::Fmt::Single: return 1;
    default: return 3;
    }
}

static bool fileExists(const std::string& p) { std::ifstream f(p, std::ios::binary); return (bool)f; }

TextureCache::~TextureCache() {
    for (auto& [k, j] : jobs_) if (j->done.load(std::memory_order_acquire) && j->px) stbi_image_free(j->px), j->px = nullptr;
}

GLuint TextureCache::upload(int w, int h, const unsigned char* px, Fmt fmt) {
    GLint internal = GL_SRGB8;
    GLenum format = GL_RGB;
    switch (fmt) {
    case Fmt::Srgb: internal = GL_SRGB8; format = GL_RGB; break;
    case Fmt::SrgbAlpha: internal = GL_SRGB8_ALPHA8; format = GL_RGBA; break;
    case Fmt::Linear: internal = GL_RGB8; format = GL_RGB; break;
    case Fmt::Single: internal = GL_R8; format = GL_RED; break;
    }
    while (glGetError() != GL_NO_ERROR) {}
    GLuint tex = 0;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, internal, w, h, 0, format, GL_UNSIGNED_BYTE, px);
    if (glGetError() != GL_NO_ERROR) {          // e.g. out of video memory: skip this one
        glDeleteTextures(1, &tex);
        std::cerr << "texture: upload of " << w << "x" << h << " failed (out of video memory?)\n";
        return 0;
    }
    glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);          // longitude wraps
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);   // poles do not
    if (GLEW_EXT_texture_filter_anisotropic) {
        GLfloat maxAniso = 1;
        glGetFloatv(GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT, &maxAniso);
        glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY_EXT, std::min(8.0f, maxAniso));
    }
    return tex;
}

GLuint TextureCache::get(const std::string& path, Fmt fmt) {
    std::string key = path + "#" + std::to_string((int)fmt);
    auto it = cache_.find(key);
    if (it != cache_.end()) return it->second;
    GLuint tex = 0;
    int w = 0, h = 0, n = 0;
    unsigned char* px = stbi_load(path.c_str(), &w, &h, &n, channelsFor(fmt));
    if (px) { tex = upload(w, h, px, fmt); stbi_image_free(px); }
    else std::cerr << "texture: cannot load " << path << " (" << stbi_failure_reason() << ")\n";
    cache_[key] = tex;
    return tex;
}

GLuint TextureCache::best(const std::string& dir, const std::string& name, Fmt fmt) {
    std::string id = dir + name + "#" + std::to_string((int)fmt);
    auto bp = bestPath_.find(id);
    if (bp == bestPath_.end()) {
        std::string small, large;
        for (const char* pre : {"2k_", "4k_", "8k_"}) {
            std::string p = dir + pre + name;
            if (!fileExists(p)) continue;
            if (small.empty()) small = p;
            large = p;
        }
        bp = bestPath_.emplace(id, small + "|" + large).first;
    }
    const std::string& v = bp->second;
    size_t bar = v.find('|');
    std::string small = v.substr(0, bar), large = v.substr(bar + 1);
    if (small.empty()) return 0;
    if (large != small) {
        std::string key = large + "#" + std::to_string((int)fmt);
        auto it = cache_.find(key);
        if (it != cache_.end() && it->second) return it->second;   // the big one is ready
        if (it == cache_.end() && !jobs_.count(key)) {
            // decode the big map in the background; pump() uploads it
            auto job = std::make_shared<Job>();
            job->key = key;
            job->fmt = fmt;
            jobs_[key] = job;
            std::thread([job, large, fmt] {
                int w = 0, h = 0, n = 0;
                job->px = stbi_load(large.c_str(), &w, &h, &n, channelsFor(fmt));
                job->w = w; job->h = h;
                job->done.store(true, std::memory_order_release);
            }).detach();
        }
    }
    return get(small, fmt);   // meanwhile, the small one
}

void TextureCache::pump() {
    // at most one large upload per frame keeps the hitch small
    for (auto it = jobs_.begin(); it != jobs_.end(); ++it) {
        std::shared_ptr<Job> j = it->second;
        if (!j->done.load(std::memory_order_acquire)) continue;
        jobs_.erase(it);
        GLuint tex = j->px ? upload(j->w, j->h, j->px, j->fmt) : 0;
        if (j->px) { stbi_image_free(j->px); j->px = nullptr; }
        cache_[j->key] = tex;
        break;
    }
}

bool TextureCache::average(const std::string& dir, const std::string& name, float out[3]) {
    std::string key = dir + name;
    auto it = avg_.find(key);
    if (it == avg_.end()) {
        Avg a;
        for (const char* pre : {"2k_", "4k_", "8k_"}) {
            std::string p = dir + pre + name;
            if (!fileExists(p)) continue;
            int w = 0, h = 0, n = 0;
            unsigned char* px = stbi_load(p.c_str(), &w, &h, &n, 3);
            if (!px) break;
            float lut[256];
            for (int i = 0; i < 256; ++i) lut[i] = std::pow(i / 255.0f, 2.2f);   // sRGB -> linear
            double sum[3] = {0, 0, 0}, wsum = 0;
            for (int y = 0; y < h; y += 2) {
                double wy = std::cos((y + 0.5) / h * 3.14159265 - 1.5707963);    // equal-area weight
                for (int x = 0; x < w; x += 2) {
                    const unsigned char* q = px + (size_t(y) * w + x) * 3;
                    for (int c = 0; c < 3; ++c) sum[c] += lut[q[c]] * wy;
                    wsum += wy;
                }
            }
            stbi_image_free(px);
            for (int c = 0; c < 3; ++c) a.c[c] = (float)(sum[c] / std::max(wsum, 1e-9));
            a.ok = true;
            break;
        }
        it = avg_.emplace(key, a).first;
    }
    if (it->second.ok) for (int c = 0; c < 3; ++c) out[c] = it->second.c[c];
    return it->second.ok;
}
