// Minimal immediate-mode 2D overlay: rectangles and monospace text.
#pragma once
#include "gl_util.h"

class UI {
public:
    void init();
    void begin(int w, int h);
    void rect(float x, float y, float w, float h, const vec4& c);
    float text(float x, float y, const std::string& s, const vec4& c, float scale = 1.0f);
    float textShadow(float x, float y, const std::string& s, const vec4& c, float scale = 1.0f);
    float textWidth(const std::string& s, float scale = 1.0f) const;
    float lineH(float scale = 1.0f) const;
    void end();
private:
    std::vector<float> v_;
    GLuint vao_ = 0, vbo_ = 0, tex_ = 0;
    Shader sh_;
    int w_ = 1, h_ = 1;
    void quad(float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1, const vec4& c);
};
