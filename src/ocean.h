// FFT ocean (Tessendorf 2001), evaluated on the GPU with fragment shaders so it runs on plain OpenGL 3.3.
#pragma once
#include "gl_util.h"
#include "params.h"

constexpr int OCEAN_N = 256;          // FFT size
constexpr int OCEAN_C = 3;            // cascades (wavelength bands)
constexpr int RIPPLE_N = 512;         // local ripple simulation
constexpr float RIPPLE_SIZE = 256.0f; // m

struct RippleSource { glm::vec2 pos; float radius, push, foam; };

class Ocean {
public:
    void initGL();
    void update(const Params& p, float time, float dt, bool readback = true);
    void updateRipples(glm::vec2 center, float dt, const std::vector<RippleSource>& src, float sea);
    void bind() const { disp_[cur_].bind(TU_OCEAN_DISP); deriv_.bind(TU_OCEAN_DERIV); rip_[ripCur_].color.bind(TU_RIPPLE); }
    void drawGrid(float r0) const;        // camera-centred polar grid (program already bound)
    // Wave height at a world position, from the GPU result read back into main memory.
    float heightAt(glm::vec2 p) const;
    void finishReadback();                // blocking variant, used when rendering stills and by the self-test
    glm::vec3 lengths() const { return L_; }
    glm::vec2 rippleCenter() const { return ripCenter_; }
    float expectedHs(const Params& p) const { return 0.21f * p.windSpeed * p.windSpeed / 9.81f * p.waveScale; }
    const std::vector<glm::vec4>& h0() const { return h0_; }
    const Texture& disp() const { return disp_[cur_]; }
    void resetFoam() { resetFoam_ = true; }
private:
    void buildSpectrum(const Params& p);
    Shader sSpec_, sFft_, sFinal_, sGerst_, sRip_;
    Texture h0Tex_, ping_[2][2], disp_[2], deriv_;
    GLuint fboPing_[2]{}, fboOut_[2][OCEAN_C]{}; int cur_ = 0;
    Target rip_[2]; int ripCur_ = 0; glm::vec2 ripCenter_{0}; bool ripInit_ = false; float ripAcc_ = 0;
    GLuint pbo_[2]{}; int pboIdx_ = 0; bool pboReady_[2]{};
    std::vector<glm::vec4> cpu_; int cpuRes_ = OCEAN_N / 4;
    std::vector<glm::vec4> h0_, waves_;
    glm::vec3 L_{820, 200, 38};
    std::string key_; bool resetFoam_ = true;
    GLuint vao_ = 0, vbo_ = 0, ibo_ = 0; GLsizei count_ = 0;
};
