// Sun, moon and the Nishita atmosphere on the CPU side (light colour, ambient light, exposure).
#pragma once
#include "gl_util.h"
#include "params.h"
struct SkyState {
    glm::vec3 sunDir, lightDir, lightCol, ambUp, ambDown;
    float night = 0, exposure = 1;
};
class Sky {
public:
    void initGL();
    void update(const Params& p);             // re-bakes the sky texture only when the sun moved
    void bind() const { lut_.color.bind(TU_SKY); }
    static glm::vec3 direction(float elevationDeg, float azimuthDeg);
    static glm::vec3 transmittance(glm::vec3 dir);             // from the ground to space
    static glm::vec3 radiance(glm::vec3 dir, glm::vec3 sun);   // CPU twin of sky_lut.frag
    SkyState state;
    const Target& lut() const { return lut_; }
private:
    Shader shader_; Target lut_; float lastEl_ = 1e9f, lastAz_ = 1e9f;
};
