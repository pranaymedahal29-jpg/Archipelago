#include "gl_util.h"
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#elif defined(__APPLE__)
#include <mach-o/dyld.h>
#else
#include <unistd.h>
#endif
namespace fs = std::filesystem;

std::vector<Shader*> Shader::all;
std::string Shader::lastError;
int glutil::errorCount = 0;

std::string glutil::exeDir() {
#ifdef _WIN32
    wchar_t b[4096]; DWORD n = GetModuleFileNameW(nullptr, b, 4096);
    return n ? fs::path(std::wstring(b, n)).parent_path().u8string() : ".";
#elif defined(__APPLE__)
    char b[4096]; uint32_t n = sizeof b;
    return _NSGetExecutablePath(b, &n) == 0 ? fs::canonical(b).parent_path().string() : ".";
#else
    char b[4096]; ssize_t n = readlink("/proc/self/exe", b, sizeof b);
    return n > 0 ? fs::path(std::string(b, n)).parent_path().string() : ".";
#endif
}

std::string glutil::findFile(const std::string& rel) {
    std::error_code ec;
    fs::path exe = fs::u8path(exeDir());
    // The source tree goes first so F5 hot reload picks up edits without rebuilding.
    for (fs::path base : {fs::u8path(ARCH_SOURCE_DIR), exe, fs::path("."), exe / "..", exe / ".." / ".."})
        if (fs::exists(base / rel, ec)) return (base / rel).u8string();
    return "";
}

static bool readShader(const std::string& name, std::string& out, int depth = 0) {
    std::string path = glutil::findFile("shaders/" + name);
    std::ifstream f(fs::u8path(path));
    if (path.empty() || !f || depth > 8) { Shader::lastError = "Cannot open shaders/" + name; return false; }
    std::string line; int n = 0;
    while (std::getline(f, line)) {
        n++;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        size_t p = line.find("#include \"");
        if (p != std::string::npos) {
            size_t a = p + 10, b = line.find('"', a);
            if (!readShader(line.substr(a, b - a), out, depth + 1)) return false;
            out += "#line " + std::to_string(n + 1) + "\n";
        } else out += line + "\n";
    }
    return true;
}

static GLuint compile(GLenum type, const std::string& file, const std::string& defines) {
    std::string body;
    if (!readShader(file, body)) return 0;
    std::string src = "#version 330 core\n" + defines + "\n#line 1\n" + body;
    const char* s = src.c_str();
    GLuint sh = glCreateShader(type);
    glShaderSource(sh, 1, &s, nullptr); glCompileShader(sh);
    GLint ok; glGetShaderiv(sh, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[4096]; glGetShaderInfoLog(sh, sizeof log, nullptr, log);
        Shader::lastError = file + ":\n" + log;
        glDeleteShader(sh); return 0;
    }
    return sh;
}

void Shader::init(const std::string& vs, const std::string& fs, const std::string& d) {
    vs_ = vs; fs_ = fs; defines_ = d;
    all.push_back(this);
    if (!build()) fprintf(stderr, "Shader error: %s\n", lastError.c_str());
}

bool Shader::build() {
    GLuint v = compile(GL_VERTEX_SHADER, vs_, defines_);
    GLuint f = v ? compile(GL_FRAGMENT_SHADER, fs_, defines_) : 0;
    if (!v || !f) { if (v) glDeleteShader(v); return false; }
    GLuint p = glCreateProgram();
    glAttachShader(p, v); glAttachShader(p, f); glLinkProgram(p);
    glDeleteShader(v); glDeleteShader(f);
    GLint ok; glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[4096]; glGetProgramInfoLog(p, sizeof log, nullptr, log);
        lastError = vs_ + " + " + fs_ + " (link):\n" + log;
        glDeleteProgram(p); return false;
    }
    if (id) glDeleteProgram(id);
    id = p; cache_.clear();
    glUseProgram(p);
    static const std::pair<const char*, int> samplers[] = {
        {"tHeight", TU_HEIGHT}, {"tNormal", TU_NORMAL}, {"tHeightPrev", TU_HEIGHT_PREV}, {"tNormalPrev", TU_NORMAL_PREV},
        {"tNoise", TU_NOISE}, {"tSky", TU_SKY}, {"tShadow", TU_SHADOW}, {"tOceanDisp", TU_OCEAN_DISP},
        {"tOceanDeriv", TU_OCEAN_DERIV}, {"tRipple", TU_RIPPLE}, {"tSceneColor", TU_SCENE_COLOR},
        {"tSceneDepth", TU_SCENE_DEPTH}, {"tReflect", TU_REFLECT}, {"tForest", TU_FOREST}, {"tA", TU_A}, {"tB", TU_B}};
    for (auto& s : samplers) { GLint l = glGetUniformLocation(p, s.first); if (l >= 0) glUniform1i(l, s.second); }
    GLuint ub = glGetUniformBlockIndex(p, "Frame");
    if (ub != GL_INVALID_INDEX) glUniformBlockBinding(p, ub, 0);
    return true;
}

GLint Shader::loc(const char* n) const {
    auto it = cache_.find(n);
    if (it != cache_.end()) return it->second;
    return cache_[n] = glGetUniformLocation(id, n);
}

int Shader::reloadAll() {
    int bad = 0; std::string first;
    for (auto* s : all) if (!s->build()) { if (!bad++) first = lastError; }
    lastError = first;
    return bad;
}

void Texture::create2D(int w_, int h_, GLenum internal, GLenum fmt, GLenum type, const void* data,
                       GLenum minF, GLenum magF, GLenum wrap) {
    if (!id) glGenTextures(1, &id);
    target = GL_TEXTURE_2D; w = w_; h = h_;
    glActiveTexture(GL_TEXTURE0 + TU_A); glBindTexture(target, id);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(target, 0, internal, w, h, 0, fmt, type, data);
    glTexParameteri(target, GL_TEXTURE_MIN_FILTER, minF);
    glTexParameteri(target, GL_TEXTURE_MAG_FILTER, magF);
    glTexParameteri(target, GL_TEXTURE_WRAP_S, wrap);
    glTexParameteri(target, GL_TEXTURE_WRAP_T, wrap);
    if (minF != GL_LINEAR && minF != GL_NEAREST) glGenerateMipmap(target);
}

void Texture::createArray(int w_, int h_, int l_, GLenum internal, GLenum fmt, GLenum type,
                          GLenum minF, GLenum magF, GLenum wrap) {
    if (!id) glGenTextures(1, &id);
    target = GL_TEXTURE_2D_ARRAY; w = w_; h = h_; layers = l_;
    glActiveTexture(GL_TEXTURE0 + TU_A); glBindTexture(target, id);
    glTexImage3D(target, 0, internal, w, h, layers, 0, fmt, type, nullptr);
    glTexParameteri(target, GL_TEXTURE_MIN_FILTER, minF);
    glTexParameteri(target, GL_TEXTURE_MAG_FILTER, magF);
    glTexParameteri(target, GL_TEXTURE_WRAP_S, wrap);
    glTexParameteri(target, GL_TEXTURE_WRAP_T, wrap);
    if (minF != GL_LINEAR && minF != GL_NEAREST) glGenerateMipmap(target);
}

void Target::create(int w_, int h_, GLenum fmt, bool withDepth, GLenum filter) {
    destroy();
    w = w_; h = h_;
    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    color.create2D(w, h, fmt, GL_RGBA, GL_FLOAT, nullptr, filter, filter, GL_CLAMP_TO_EDGE);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, color.id, 0);
    if (withDepth) {
        depth.create2D(w, h, GL_DEPTH_COMPONENT32F, GL_DEPTH_COMPONENT, GL_FLOAT, nullptr, GL_NEAREST, GL_NEAREST, GL_CLAMP_TO_EDGE);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, depth.id, 0);
    }
    glutil::checkFbo("Target");
}

void Target::destroy() {
    if (fbo) glDeleteFramebuffers(1, &fbo);
    fbo = 0; color.destroy(); depth.destroy();
}

static GLuint emptyVao = 0;
void glutil::initFullscreen() { glGenVertexArrays(1, &emptyVao); }
void glutil::drawFullscreen() { glBindVertexArray(emptyVao); glDrawArrays(GL_TRIANGLES, 0, 3); }

void glutil::enableAnisotropy(const Texture& t, float amount) {
    if (!GLAD_GL_EXT_texture_filter_anisotropic) return;
    float mx; glGetFloatv(GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT, &mx);
    t.bind(TU_A); glTexParameterf(t.target, GL_TEXTURE_MAX_ANISOTROPY_EXT, amount < mx ? amount : mx);
}

bool glutil::checkFbo(const char* what) {
    GLenum s = glCheckFramebufferStatus(GL_FRAMEBUFFER);
    if (s != GL_FRAMEBUFFER_COMPLETE) { fprintf(stderr, "Framebuffer '%s' incomplete: 0x%x\n", what, s); errorCount++; return false; }
    return true;
}

int glutil::drainErrors(const char* where) {
    int n = 0;
    while (GLenum e = glGetError()) {
        if (n++ > 16) break;
        if (errorCount++ < 20) fprintf(stderr, "GL error 0x%x at %s\n", e, where);
    }
    return n;
}
