#include "sky.h"
#include <algorithm>
#include <cmath>
using glm::vec3;
static const float PI = 3.14159265f, RG = 6360e3f, RT = 6460e3f, SUN = 20.0f;
static const vec3 bR = vec3(5.802f, 13.558f, 33.1f) * 1e-6f, bO = vec3(0.650f, 1.881f, 0.085f) * 1e-6f;
static const float bM = 3.996e-6f, bMe = 4.44e-6f;
static float sstep(float a, float b, float x) { float t = glm::clamp((x - a) / (b - a), 0.0f, 1.0f); return t * t * (3 - 2 * t); }
static float luma(vec3 c) { return glm::dot(c, vec3(0.2126f, 0.7152f, 0.0722f)); }

// Heights are tracked relative to the ground to stay accurate in single precision.
static float heightOn(float h0, float cosz, float t) {
    float r = RG + h0; double v = (double)t * t + 2.0 * r * cosz * t;
    return h0 + (float)(v / (std::sqrt((double)r * r + v) + r));
}
static float exitDist(float h0, float cosz, float R) { double r = RG + h0, b = r * cosz; return (float)(-b + std::sqrt(std::max(0.0, b * b - r * r + (double)R * R))); }
static vec3 dens(float h) { return vec3(std::exp(-h / 8000), std::exp(-h / 1200), std::max(0.0f, 1 - std::fabs(h - 25e3f) / 15e3f)); }
static vec3 opticalDepth(float h0, float cosz, int n) {
    float T = exitDist(h0, cosz, RT), prev = 0; vec3 od(0);
    for (int j = 0; j < n; j++) { float s1 = T * float((j + 1) * (j + 1)) / float(n * n); od += dens(heightOn(h0, cosz, 0.5f * (prev + s1))) * (s1 - prev); prev = s1; }
    return od;
}

vec3 Sky::direction(float el, float az) { el = glm::radians(el); az = glm::radians(az); return {std::cos(el) * std::cos(az), std::sin(el), std::cos(el) * std::sin(az)}; }
vec3 Sky::transmittance(vec3 d) { vec3 od = opticalDepth(150, std::max(d.y, 0.0f), 32); return glm::exp(-(bR * od.x + bMe * od.y + bO * od.z)); }

vec3 Sky::radiance(vec3 d, vec3 sun) {
    d.y = std::max(d.y, 0.0f);
    const int N = 24; float T = exitDist(150, d.y, RT), mu = glm::dot(d, sun), g = 0.76f, prev = 0;
    float pR = 3 / (16 * PI) * (1 + mu * mu), pM = 3 / (8 * PI) * (1 - g * g) * (1 + mu * mu) / ((2 + g * g) * std::pow(1 + g * g - 2 * g * mu, 1.5f));
    vec3 od(0), sum(0);
    for (int i = 0; i < N; i++) {
        float t1 = T * float((i + 1) * (i + 1)) / float(N * N), dt = t1 - prev, t = 0.5f * (prev + t1); prev = t1;
        float h = heightOn(150, d.y, t); vec3 de = dens(h) * dt; od += de * 0.5f;
        vec3 up = glm::normalize(vec3(0, RG + 150, 0) + d * t); float cz = glm::dot(up, sun), r = RG + h;
        float vis = (cz < 0 && r * r * (1 - cz * cz) < RG * RG) ? 0.0f : 1.0f;
        vec3 tauV = bR * od.x + bMe * od.y + bO * od.z, ms = 0.055f * glm::exp(-tauV) * sstep(-0.12f, 0.35f, sun.y) * vec3(0.85f, 0.95f, 1.0f);
        vec3 direct(0);
        if (vis > 0) { vec3 ol = opticalDepth(h, cz, 8); direct = glm::exp(-(tauV + bR * ol.x + bMe * ol.y + bO * ol.z)); }
        sum += (de.x * bR * pR + vec3(de.y * bM * pM)) * direct + (de.x * bR + vec3(de.y * bM)) * ms;
        od += de * 0.5f;
    }
    return sum * SUN;
}

void Sky::initGL() { shader_.init("fullscreen.vert", "sky_lut.frag"); lut_.create(256, 128, GL_RGBA16F, false); lut_.color.bind(TU_A); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT); }

void Sky::update(const Params& p) {
    if (p.sunElevation == lastEl_ && p.sunAzimuth == lastAz_) return;
    lastEl_ = p.sunElevation; lastAz_ = p.sunAzimuth;
    SkyState& s = state; float el = p.sunElevation;
    s.sunDir = direction(el, p.sunAzimuth);
    s.night = 1 - sstep(-10, -3, el);
    // Cosine-weighted average of the sky dome = ambient light arriving on flat ground.
    vec3 sum(0); float w = 0;
    for (int i = 0; i < 6; i++) for (int j = 0; j < 12; j++) {
        float y = (i + 0.5f) / 6, r = std::sqrt(1 - y * y), a = (j + 0.5f) / 12 * 2 * PI; vec3 d(r * std::cos(a), y, r * std::sin(a));
        sum += glm::min(radiance(d, s.sunDir), vec3(8)) * y; w += y;
    }
    s.ambUp = sum / w + vec3(0.0045f, 0.0075f, 0.016f) * s.night;
    if (el > -3.5f) { s.lightDir = direction(std::max(el, 0.4f), p.sunAzimuth); s.lightCol = SUN * transmittance(s.lightDir) * sstep(-2.5f, 1.5f, el); }
    else { s.lightDir = direction(38, p.sunAzimuth + 150); s.lightCol = vec3(0.060f, 0.078f, 0.115f) * sstep(-3.5f, -9, el); }     // moonlight
    float sinL = s.lightDir.y;
    s.ambDown = (s.ambUp * 0.14f + s.lightCol * sinL / PI * 0.11f) * vec3(0.95f, 1.0f, 1.0f);
    // Automatic exposure from the scene illumination. The exponent below 1 keeps dusk and night darker than day.
    float lum = luma(s.lightCol) * std::max(sinL, 0.12f) / PI + luma(s.ambUp);
    s.exposure = 1.45f / std::pow(std::max(lum, 1e-4f), 0.80f) * glm::mix(0.50f, 1.0f, sstep(-4, 18, el)) * glm::mix(1.0f, 0.75f, s.night);

    glDisable(GL_DEPTH_TEST); glDisable(GL_BLEND);
    lut_.bind(); shader_.use().set("uSunDir", s.sunDir).set("uNight", s.night); glutil::drawFullscreen();
}
