// Thin helpers over raw OpenGL 3.3: shaders with #include, textures, framebuffers.
#pragma once
#include <glad/gl.h>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <algorithm>
#include <cctype>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

// Fixed texture units. Samplers are wired to these by name when a shader links,
// so the same name always means the same texture in every shader.
enum TexUnit {
    TU_HEIGHT = 0, TU_NORMAL, TU_HEIGHT_PREV, TU_NORMAL_PREV, TU_NOISE, TU_SKY, TU_SHADOW,
    TU_OCEAN_DISP, TU_OCEAN_DERIV, TU_RIPPLE, TU_SCENE_COLOR, TU_SCENE_DEPTH, TU_REFLECT,
    TU_FOREST, TU_A, TU_B
};

class Shader {
public:
    GLuint id = 0;
    Shader() = default;
    Shader(const Shader&) = delete;
    void init(const std::string& vs, const std::string& fs, const std::string& defines = "");
    bool build();                                   // keeps the old program if compiling fails
    const Shader& use() const { glUseProgram(id); return *this; }
    const Shader& set(const char* n, int v) const { glUniform1i(loc(n), v); return *this; }
    const Shader& set(const char* n, float v) const { glUniform1f(loc(n), v); return *this; }
    const Shader& set(const char* n, const glm::vec2& v) const { glUniform2fv(loc(n), 1, &v[0]); return *this; }
    const Shader& set(const char* n, const glm::vec3& v) const { glUniform3fv(loc(n), 1, &v[0]); return *this; }
    const Shader& set(const char* n, const glm::vec4& v) const { glUniform4fv(loc(n), 1, &v[0]); return *this; }
    const Shader& set(const char* n, const glm::mat4& v) const { glUniformMatrix4fv(loc(n), 1, GL_FALSE, &v[0][0]); return *this; }
    const Shader& setArray(const char* n, const glm::vec4* v, int c) const { glUniform4fv(loc(n), c, &v[0][0]); return *this; }
    GLint loc(const char* n) const;
    static int reloadAll();                         // returns the number of failures
    static std::string lastError;
    static std::vector<Shader*> all;
private:
    std::string vs_, fs_, defines_;
    mutable std::unordered_map<std::string, GLint> cache_;
};

struct Texture {
    GLuint id = 0; GLenum target = GL_TEXTURE_2D; int w = 0, h = 0, layers = 0;
    void create2D(int w, int h, GLenum internal, GLenum fmt, GLenum type, const void* data,
                  GLenum minF, GLenum magF, GLenum wrap);
    void createArray(int w, int h, int layers, GLenum internal, GLenum fmt, GLenum type,
                     GLenum minF, GLenum magF, GLenum wrap);
    void bind(int unit) const { glActiveTexture(GL_TEXTURE0 + unit); glBindTexture(target, id); }
    void destroy() { if (id) glDeleteTextures(1, &id); id = 0; }
};

// Colour and/or depth render target backed by textures.
struct Target {
    GLuint fbo = 0; Texture color, depth; int w = 0, h = 0;
    void create(int w, int h, GLenum colorFmt, bool withDepth, GLenum filter = GL_LINEAR);
    void bind() const { glBindFramebuffer(GL_FRAMEBUFFER, fbo); glViewport(0, 0, w, h); }
    void destroy();
};

struct Mesh {
    GLuint vao = 0, vbo = 0, ibo = 0; GLsizei count = 0;
};

namespace glutil {
    void initFullscreen();
    void drawFullscreen();                          // one triangle that covers the screen
    void enableAnisotropy(const Texture& t, float amount);
    std::string findFile(const std::string& relative);   // looks beside the exe, then in the source tree
    std::string exeDir();
    bool checkFbo(const char* what);
    int drainErrors(const char* where);             // prints and counts pending GL errors
    extern int errorCount;
}
