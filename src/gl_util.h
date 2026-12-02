#pragma once
#include <GL/glew.h>
#include <string>
#include "common.h"

GLuint compileProgram(const std::string& vs, const std::string& fs, const char* name);

struct Shader {
    GLuint id = 0;
    void use() const { glUseProgram(id); }
    GLint loc(const char* n) const { return glGetUniformLocation(id, n); }
    void set(const char* n, float v) const { glUniform1f(loc(n), v); }
    void set(const char* n, int v) const { glUniform1i(loc(n), v); }
    void set(const char* n, const vec2& v) const { glUniform2fv(loc(n), 1, &v[0]); }
    void set(const char* n, const vec3& v) const { glUniform3fv(loc(n), 1, &v[0]); }
    void set(const char* n, const vec4& v) const { glUniform4fv(loc(n), 1, &v[0]); }
    void set(const char* n, const mat3& m) const { glUniformMatrix3fv(loc(n), 1, GL_FALSE, &m[0][0]); }
    void set(const char* n, const mat4& m) const { glUniformMatrix4fv(loc(n), 1, GL_FALSE, &m[0][0]); }
};

struct Framebuffer {
    GLuint fbo = 0, color = 0, depth = 0;
    int w = 0, h = 0, samples = 1;
    // samples > 1 creates multisampled textures (GL_TEXTURE_2D_MULTISAMPLE); ldr = RGBA8 instead of RGBA16F
    void create(int w, int h, bool withDepth, int samples = 1, bool ldr = false);
    void destroy();
};
