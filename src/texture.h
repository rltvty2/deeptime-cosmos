// Image textures (JPEG/PNG via stb_image), loaded lazily and cached by path.
#pragma once
#include <GL/glew.h>
#include <string>
#include <unordered_map>

class TextureCache {
public:
    // Returns 0 if the file is missing or cannot be decoded (the caller falls back to procedural).
    // srgb: colour maps are stored as sRGB so sampling returns linear values.
    GLuint get(const std::string& path, bool srgb);
private:
    std::unordered_map<std::string, GLuint> cache_;
};
