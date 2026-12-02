#include "ui.h"
#include "shaders.h"
#include "font_atlas.h"

void UI::init() {
    sh_.id = compileProgram(glsl::uiVS, glsl::uiFS, "ui");
    glGenVertexArrays(1, &vao_);
    glGenBuffers(1, &vbo_);
    glBindVertexArray(vao_);
    glBindBuffer(GL_ARRAY_BUFFER, vbo_);
    glEnableVertexAttribArray(0); glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 32, (void*)0);
    glEnableVertexAttribArray(1); glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 32, (void*)8);
    glEnableVertexAttribArray(2); glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, 32, (void*)16);
    glGenTextures(1, &tex_);
    glBindTexture(GL_TEXTURE_2D, tex_);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, FONT_W, FONT_H, 0, GL_RED, GL_UNSIGNED_BYTE, FONT_PIXELS);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glBindVertexArray(0);
}

void UI::begin(int w, int h) { w_ = w; h_ = h; v_.clear(); }

void UI::quad(float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1, const vec4& c) {
    float q[6][4] = {{x0, y0, u0, v0}, {x1, y0, u1, v0}, {x1, y1, u1, v1}, {x0, y0, u0, v0}, {x1, y1, u1, v1}, {x0, y1, u0, v1}};
    for (auto& p : q) v_.insert(v_.end(), {p[0], p[1], p[2], p[3], c.r, c.g, c.b, c.a});
}

void UI::rect(float x, float y, float w, float h, const vec4& c) { quad(x, y, x + w, y + h, -1, -1, -1, -1, c); }

float UI::lineH(float s) const { return FONT_CH * s; }
float UI::textWidth(const std::string& s, float sc) const { return s.size() * FONT_CW * sc; }

float UI::text(float x, float y, const std::string& s, const vec4& c, float sc) {
    float cx = x;
    for (unsigned char ch : s) {
        if (ch < 32 || ch > 126) ch = '?';
        int i = ch - 32;
        float u0 = (float)((i % FONT_COLS) * FONT_CW) / FONT_W, v0 = (float)((i / FONT_COLS) * FONT_CH) / FONT_H;
        float u1 = u0 + (float)FONT_CW / FONT_W, v1 = v0 + (float)FONT_CH / FONT_H;
        if (ch != ' ') quad(cx, y, cx + FONT_CW * sc, y + FONT_CH * sc, u0, v0, u1, v1, c);
        cx += FONT_CW * sc;
    }
    return cx - x;
}

float UI::textShadow(float x, float y, const std::string& s, const vec4& c, float sc) {
    text(x + 1, y + 1, s, vec4(0, 0, 0, c.a * 0.8f), sc);
    return text(x, y, s, c, sc);
}

void UI::end() {
    if (v_.empty()) return;
    glDisable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    sh_.use();
    sh_.set("uScreen", vec2((float)w_, (float)h_));
    sh_.set("uFont", 0);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, tex_);
    glBindVertexArray(vao_);
    glBindBuffer(GL_ARRAY_BUFFER, vbo_);
    glBufferData(GL_ARRAY_BUFFER, v_.size() * 4, v_.data(), GL_STREAM_DRAW);
    glDrawArrays(GL_TRIANGLES, 0, (GLsizei)(v_.size() / 8));
    glDisable(GL_BLEND);
}
