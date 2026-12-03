// Image textures (JPEG/PNG via stb_image), cached by path.
//
// Maps can exist at several resolutions (8k_/4k_/2k_ name prefixes). best() returns the largest
// one that is ready: the smallest is decoded synchronously the first time it is asked for, so
// something is always shown, and the largest is decoded on a worker thread and swapped in by
// pump() (called once per frame) when it is done.
#pragma once
#include <GL/glew.h>
#include <string>
#include <unordered_map>
#include <vector>
#include <memory>
#include <atomic>

class TextureCache {
public:
    enum class Fmt { Srgb, SrgbAlpha, Linear, Single };   // colour, colour+alpha, data (normals), one channel
    ~TextureCache();
    // Synchronous load. Returns 0 if the file is missing or cannot be decoded.
    GLuint get(const std::string& path, Fmt fmt);
    // Best available resolution of dir/<prefix>name, prefixes 8k_, 4k_, 2k_ (0 if none exists).
    GLuint best(const std::string& dir, const std::string& name, Fmt fmt);
    // Upload finished background decodes (main thread, GL context current).
    void pump();
    // Mean linear-light colour of the smallest dir/<prefix>name map (decoded once, not uploaded).
    // Returns false if there is no such map.
    bool average(const std::string& dir, const std::string& name, float out[3]);
private:
    // A background decode. The worker only touches its own Job, so the cache can be destroyed
    // while one is still running (the job is then simply leaked at exit).
    struct Job { std::string key; int w = 0, h = 0; unsigned char* px = nullptr; Fmt fmt = Fmt::Srgb; std::atomic<bool> done{false}; };
    std::unordered_map<std::string, GLuint> cache_;            // key -> texture (0 = failed / missing)
    std::unordered_map<std::string, std::shared_ptr<Job>> jobs_;
    std::unordered_map<std::string, std::string> bestPath_;     // dir+name -> chosen files "small|large"
    struct Avg { bool ok = false; float c[3] = {0, 0, 0}; };
    std::unordered_map<std::string, Avg> avg_;
    GLuint upload(int w, int h, const unsigned char* px, Fmt fmt);
};
