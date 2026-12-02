#include "gl_util.h"
#include <iostream>
#include <vector>
#include <algorithm>

static GLuint compile(GLenum type, const std::string& src, const char* name) {
    GLuint s = glCreateShader(type);
    const char* c = src.c_str();
    glShaderSource(s, 1, &c, nullptr);
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        GLint len = 0; glGetShaderiv(s, GL_INFO_LOG_LENGTH, &len);
        std::vector<char> log(len + 1);
        glGetShaderInfoLog(s, len, nullptr, log.data());
        std::cerr << "Shader compile error (" << name << (type == GL_VERTEX_SHADER ? " VS" : " FS") << "):\n" << log.data() << "\n";
    }
    return s;
}

GLuint compileProgram(const std::string& vs, const std::string& fs, const char* name) {
    const std::string header = "#version 330 core\n";
    GLuint v = compile(GL_VERTEX_SHADER, header + vs, name), f = compile(GL_FRAGMENT_SHADER, header + fs, name);
    GLuint p = glCreateProgram();
    glAttachShader(p, v); glAttachShader(p, f);
    glLinkProgram(p);
    GLint ok = 0;
    glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) {
        GLint len = 0; glGetProgramiv(p, GL_INFO_LOG_LENGTH, &len);
        std::vector<char> log(len + 1);
        glGetProgramInfoLog(p, len, nullptr, log.data());
        std::cerr << "Program link error (" << name << "):\n" << log.data() << "\n";
    }
    glDeleteShader(v); glDeleteShader(f);
    return p;
}

void Framebuffer::create(int W, int H, bool withDepth, int ns, bool ldr) {
    destroy();
    w = W; h = H; samples = std::max(ns, 1);
    const GLenum fmt = ldr ? GL_RGBA8 : GL_RGBA16F;
    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glGenTextures(1, &color);
    if (samples > 1) {
        glBindTexture(GL_TEXTURE_2D_MULTISAMPLE, color);
        glTexImage2DMultisample(GL_TEXTURE_2D_MULTISAMPLE, samples, fmt, w, h, GL_TRUE);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D_MULTISAMPLE, color, 0);
    } else {
        glBindTexture(GL_TEXTURE_2D, color);
        glTexImage2D(GL_TEXTURE_2D, 0, fmt, w, h, 0, GL_RGBA, ldr ? GL_UNSIGNED_BYTE : GL_FLOAT, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, color, 0);
    }
    if (withDepth) {
        glGenTextures(1, &depth);
        if (samples > 1) {
            glBindTexture(GL_TEXTURE_2D_MULTISAMPLE, depth);
            glTexImage2DMultisample(GL_TEXTURE_2D_MULTISAMPLE, samples, GL_DEPTH_COMPONENT32F, w, h, GL_TRUE);
            glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D_MULTISAMPLE, depth, 0);
        } else {
            glBindTexture(GL_TEXTURE_2D, depth);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT32F, w, h, 0, GL_DEPTH_COMPONENT, GL_FLOAT, nullptr);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
            glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, depth, 0);
        }
    }
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) std::cerr << "Framebuffer incomplete\n";
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void Framebuffer::destroy() {
    if (color) glDeleteTextures(1, &color);
    if (depth) glDeleteTextures(1, &depth);
    if (fbo) glDeleteFramebuffers(1, &fbo);
    color = depth = fbo = 0;
}
