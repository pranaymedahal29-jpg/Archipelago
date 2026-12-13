#include "ocean.h"
#include <cmath>
#include <cstring>
#include <random>
#include <sstream>
using glm::vec2; using glm::vec3; using glm::vec4;
static const float PI = 3.14159265f, G = 9.81f;

// Box-Muller on top of mt19937, so the same seed gives the same sea on every compiler.
static vec2 gauss2(std::mt19937& r) {
    float u = ((r() >> 8) + 1) * (1.0f / 16777217.0f), v = (r() >> 8) * (1.0f / 16777216.0f);
    float m = std::sqrt(-2 * std::log(u)); return {m * std::cos(2 * PI * v), m * std::sin(2 * PI * v)};
}

void Ocean::initGL() {
    sSpec_.init("fullscreen.vert", "ocean_spectrum.frag");
    sFft_.init("fullscreen.vert", "ocean_fft.frag");
    sFinal_.init("fullscreen.vert", "ocean_final.frag");
    sGerst_.init("fullscreen.vert", "ocean_gerstner.frag");
    sRip_.init("fullscreen.vert", "ripple.frag");
    const int W = OCEAN_N * OCEAN_C;
    h0Tex_.create2D(W, OCEAN_N, GL_RGBA32F, GL_RGBA, GL_FLOAT, nullptr, GL_NEAREST, GL_NEAREST, GL_CLAMP_TO_EDGE);
    glGenFramebuffers(2, fboPing_);
    GLenum two[2] = {GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1};
    for (int i = 0; i < 2; i++) {
        for (int k = 0; k < 2; k++) ping_[i][k].create2D(W, OCEAN_N, GL_RGBA32F, GL_RGBA, GL_FLOAT, nullptr, GL_NEAREST, GL_NEAREST, GL_CLAMP_TO_EDGE);
        glBindFramebuffer(GL_FRAMEBUFFER, fboPing_[i]);
        for (int k = 0; k < 2; k++) glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0 + k, GL_TEXTURE_2D, ping_[i][k].id, 0);
        glDrawBuffers(2, two); glutil::checkFbo("ocean fft");
    }
    deriv_.createArray(OCEAN_N, OCEAN_N, OCEAN_C, GL_RGBA16F, GL_RGBA, GL_FLOAT, GL_LINEAR_MIPMAP_LINEAR, GL_LINEAR, GL_REPEAT);
    glutil::enableAnisotropy(deriv_, 8);
    for (int i = 0; i < 2; i++) {
        disp_[i].createArray(OCEAN_N, OCEAN_N, OCEAN_C, GL_RGBA16F, GL_RGBA, GL_FLOAT, GL_LINEAR_MIPMAP_LINEAR, GL_LINEAR, GL_REPEAT);
        glGenFramebuffers(OCEAN_C, fboOut_[i]);
        for (int c = 0; c < OCEAN_C; c++) {
            glBindFramebuffer(GL_FRAMEBUFFER, fboOut_[i][c]);
            glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, disp_[i].id, 0, c);
            glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT1, deriv_.id, 0, c);
            glDrawBuffers(2, two); glutil::checkFbo("ocean output");
            glClearColor(0, 0, 0, 0); glClear(GL_COLOR_BUFFER_BIT);
        }
        rip_[i].create(RIPPLE_N, RIPPLE_N, GL_RGBA32F, false);
        rip_[i].bind(); glClear(GL_COLOR_BUFFER_BIT);
    }
    cpu_.assign((size_t)cpuRes_ * cpuRes_ * OCEAN_C, vec4(0));
    glGenBuffers(2, pbo_);
    for (GLuint b : pbo_) { glBindBuffer(GL_PIXEL_PACK_BUFFER, b); glBufferData(GL_PIXEL_PACK_BUFFER, cpu_.size() * sizeof(vec4), nullptr, GL_STREAM_READ); }
    glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);

    // Polar grid: (cos, sin, t). t < 0 marks the centre. Radii grow exponentially out to the horizon.
    const int SEC = 400, RING = 620; std::vector<vec3> v; std::vector<unsigned> id;
    for (int r = 0; r <= RING; r++) for (int s = 0; s < SEC; s++) {
        float a = 2 * PI * (s + 0.5f * (r & 1)) / SEC; v.push_back({std::cos(a), std::sin(a), r == 0 ? -1.0f : (r - 1) / float(RING - 1)});
    }
    for (int r = 0; r < RING; r++) for (int s = 0; s < SEC; s++) {
        unsigned a = r * SEC + s, b = r * SEC + (s + 1) % SEC, c = a + SEC, d = b + SEC;
        if (r & 1) id.insert(id.end(), {a, b, d, a, d, c}); else id.insert(id.end(), {a, b, c, b, d, c});
    }
    count_ = (GLsizei)id.size();
    glGenVertexArrays(1, &vao_); glGenBuffers(1, &vbo_); glGenBuffers(1, &ibo_);
    glBindVertexArray(vao_);
    glBindBuffer(GL_ARRAY_BUFFER, vbo_); glBufferData(GL_ARRAY_BUFFER, v.size() * sizeof(vec3), v.data(), GL_STATIC_DRAW);
    glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 0, nullptr);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ibo_); glBufferData(GL_ELEMENT_ARRAY_BUFFER, id.size() * 4, id.data(), GL_STATIC_DRAW);
    glBindVertexArray(0);
}

void Ocean::drawGrid(float) const { glBindVertexArray(vao_); glDrawElements(GL_TRIANGLES, count_, GL_UNSIGNED_INT, nullptr); glBindVertexArray(0); }

void Ocean::buildSpectrum(const Params& p) {
    std::ostringstream k; k << p.spatialSize << ' ' << p.windSpeed << ' ' << p.windDir << ' ' << p.waveScale;
    if (k.str() == key_) return;
    key_ = k.str(); resetFoam_ = true;
    // Three bands of wavelengths. The middle one is the "spatial size" of the design document; the large
    // one hides its repetition from the air and the small one adds ripples seen close up.
    L_ = vec3(p.spatialSize * 4.1f, p.spatialSize, p.spatialSize * 0.19f);
    const float cut[4] = {0.0f, 2 * PI / L_.y * 4, 2 * PI / L_.z * 4, 1e9f};
    const float V = p.windSpeed, Lw = V * V / G, a = glm::radians(p.windDir); const vec2 w(std::cos(a), std::sin(a));
    const int N = OCEAN_N;
    h0_.assign((size_t)N * OCEAN_C * N, vec4(0));
    auto phillips = [&](vec2 kv) {
        float k2 = glm::dot(kv, kv); if (k2 < 1e-10f) return 0.0f;
        float c = glm::dot(kv, w) / std::sqrt(k2), dir = c * c * 0.9f + 0.1f; if (c < 0) dir *= 0.12f;
        return std::exp(-1 / (k2 * Lw * Lw)) / (k2 * k2) * dir * std::exp(-k2 * 0.04f * 0.04f);
    };
    std::vector<vec2> h((size_t)N * OCEAN_C * N, vec2(0)); double var = 0;
    auto sgn = [&](int n) { return n < N / 2 ? n : n - N; };
    std::mt19937 rng(20240u);
    for (int c = 0; c < OCEAN_C; c++) {
        float dk = 2 * PI / L_[c];
        for (int j = 0; j < N; j++) for (int i = 0; i < N; i++) {
            vec2 g = gauss2(rng), kv(sgn(i) * dk, sgn(j) * dk); float m = glm::length(kv);
            if (m < cut[c] || m >= cut[c + 1] || i == N / 2 || j == N / 2) continue;
            float P = phillips(kv) * dk * dk;
            h[(size_t)j * N * OCEAN_C + c * N + i] = g * std::sqrt(P * 0.5f);
            var += 2.0 * P;
        }
    }
    // Normalise to the significant wave height of a developed sea (Pierson-Moskowitz), times the user scale.
    float target = expectedHs(p) / 4, scale = var > 0 ? target / (float)std::sqrt(var) : 0;
    for (int c = 0; c < OCEAN_C; c++) for (int j = 0; j < N; j++) for (int i = 0; i < N; i++) {
        vec2 x = h[(size_t)j * N * OCEAN_C + c * N + i] * scale, y = h[(size_t)((N - j) % N) * N * OCEAN_C + c * N + (N - i) % N] * scale;
        h0_[(size_t)j * N * OCEAN_C + c * N + i] = vec4(x, y.x, -y.y);          // h0(k), conj(h0(-k))
    }
    h0Tex_.create2D(N * OCEAN_C, N, GL_RGBA32F, GL_RGBA, GL_FLOAT, h0_.data(), GL_NEAREST, GL_NEAREST, GL_CLAMP_TO_EDGE);

    // Gerstner alternative: 12 waves per band whose wave vectors fit the tile, with the same total energy.
    waves_.assign(36, vec4(0)); double e = 0; std::mt19937 r2(77u);
    for (int c = 0; c < OCEAN_C; c++) for (int i = 0; i < 12; i++) {
        float ang = a + ((r2() >> 8) / 16777216.0f - 0.5f) * 1.9f, n = c == 0 ? 5.0f + i * 0.9f : 5.0f + i * 1.3f;
        vec2 q(std::round(std::cos(ang) * n), std::round(std::sin(ang) * n));
        float amp = std::sqrt(phillips(q * 2.0f * PI / L_[c])) * 2 * PI / L_[c];
        waves_[c * 12 + i] = vec4(q, amp, (r2() >> 8) / 16777216.0f * 6.2831f); e += 0.5 * amp * amp;
    }
    for (auto& q : waves_) q.z *= e > 0 ? target / (float)std::sqrt(e) : 0;
}

void Ocean::update(const Params& p, float time, float dt, bool readback) {
    buildSpectrum(p);
    glDisable(GL_DEPTH_TEST); glDisable(GL_BLEND); glDisable(GL_CULL_FACE);
    int src = 0; const int W = OCEAN_N * OCEAN_C;
    if (p.oceanTechnique != 1) {
        glViewport(0, 0, W, OCEAN_N);
        glBindFramebuffer(GL_FRAMEBUFFER, fboPing_[0]);
        h0Tex_.bind(TU_A);
        sSpec_.use().set("uL", L_).set("uTime", time); glutil::drawFullscreen();
        sFft_.use();
        for (int axis = 0; axis < 2; axis++) for (int ns = 1; ns < OCEAN_N; ns *= 2) {   // 8 + 8 radix-2 Stockham passes
            glBindFramebuffer(GL_FRAMEBUFFER, fboPing_[src ^ 1]);
            ping_[src][0].bind(TU_A); ping_[src][1].bind(TU_B);
            sFft_.set("uNs", ns).set("uAxis", axis); glutil::drawFullscreen(); src ^= 1;
        }
    }
    cur_ ^= 1;
    glViewport(0, 0, OCEAN_N, OCEAN_N);
    Shader& s = p.oceanTechnique == 1 ? sGerst_ : sFinal_;
    s.use().set("uChop", p.choppiness).set("uDecay", resetFoam_ ? 0.0f : std::exp(-dt * 0.55f)).set("uDt", dt).set("uFoam", p.oceanTechnique == 2 ? 0.0f : p.foam);
    if (p.oceanTechnique == 1) s.setArray("uWaves", waves_.data(), 36).set("uL", L_).set("uTime", time);
    else { ping_[src][0].bind(TU_A); ping_[src][1].bind(TU_B); }
    disp_[cur_ ^ 1].bind(TU_OCEAN_DISP);                        // previous foam
    for (int c = 0; c < OCEAN_C; c++) {
        glBindFramebuffer(GL_FRAMEBUFFER, fboOut_[cur_][c]);
        s.set("uCascade", c); glutil::drawFullscreen();
    }
    resetFoam_ = false;
    disp_[cur_].bind(TU_OCEAN_DISP); glActiveTexture(GL_TEXTURE0 + TU_OCEAN_DISP); glGenerateMipmap(GL_TEXTURE_2D_ARRAY);
    deriv_.bind(TU_OCEAN_DERIV); glActiveTexture(GL_TEXTURE0 + TU_OCEAN_DERIV); glGenerateMipmap(GL_TEXTURE_2D_ARRAY);

    if (!readback) return;
    // Asynchronous readback of mip level 2 (64 x 64 x 3) for buoyancy. Reading last frame's buffer avoids a stall.
    disp_[cur_].bind(TU_OCEAN_DISP);
    glBindBuffer(GL_PIXEL_PACK_BUFFER, pbo_[pboIdx_]);
    glGetTexImage(GL_TEXTURE_2D_ARRAY, 2, GL_RGBA, GL_FLOAT, nullptr); pboReady_[pboIdx_] = true;
    pboIdx_ ^= 1;
    if (pboReady_[pboIdx_]) {
        glBindBuffer(GL_PIXEL_PACK_BUFFER, pbo_[pboIdx_]);
        if (void* m = glMapBuffer(GL_PIXEL_PACK_BUFFER, GL_READ_ONLY)) { std::memcpy(cpu_.data(), m, cpu_.size() * sizeof(vec4)); glUnmapBuffer(GL_PIXEL_PACK_BUFFER); }
    }
    glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
}

void Ocean::finishReadback() {
    glBindBuffer(GL_PIXEL_PACK_BUFFER, 0); disp_[cur_].bind(TU_OCEAN_DISP);
    glGetTexImage(GL_TEXTURE_2D_ARRAY, 2, GL_RGBA, GL_FLOAT, cpu_.data());
}

float Ocean::heightAt(vec2 p) const {
    const int n = cpuRes_;
    auto disp = [&](vec2 q) {
        vec3 r(0);
        for (int c = 0; c < OCEAN_C; c++) {
            vec2 u = q / L_[c]; u = (u - glm::floor(u)) * (float)n - 0.5f;
            int i = (int)std::floor(u.x), j = (int)std::floor(u.y); float fu = u.x - i, fv = u.y - j;
            auto T = [&](int a, int b) { return vec3(cpu_[(size_t)c * n * n + ((b + n) % n) * n + (a + n) % n]); };
            r += glm::mix(glm::mix(T(i, j), T(i + 1, j), fu), glm::mix(T(i, j + 1), T(i + 1, j + 1), fu), fv);
        }
        return r;
    };
    // The surface is displaced sideways too: iterate to find which grid point ended up above p.
    vec2 q = p; vec3 d(0);
    for (int i = 0; i < 4; i++) { d = disp(q); q = p - vec2(d.x, d.z); }
    return disp(q).y;
}

void Ocean::updateRipples(vec2 center, float dt, const std::vector<RippleSource>& src, float sea) {
    const float cell = RIPPLE_SIZE / RIPPLE_N;
    center = glm::round(center / cell) * cell;                     // whole cells, so scrolling never blurs
    vec2 shift = (center - ripCenter_) / cell;
    if (!ripInit_) { shift = vec2(0); ripInit_ = true; }
    ripCenter_ = center; ripAcc_ = std::min(ripAcc_ + dt, 0.1f);
    glDisable(GL_DEPTH_TEST); glDisable(GL_BLEND);
    const float h = 1 / 60.0f; bool first = true;
    vec4 s[8]{}, f[8]{}; int n = (int)std::min<size_t>(8, src.size());
    for (int i = 0; i < n; i++) { s[i] = vec4(src[i].pos, src[i].radius, src[i].push); f[i] = vec4(src[i].foam); }
    sRip_.use().set("uCenter", center).set("uSize", RIPPLE_SIZE).set("uSea", sea).set("uCount", n).setArray("uSrc", s, 8).setArray("uSrcFoam", f, 8);
    while (ripAcc_ >= h || (first && shift != vec2(0))) {
        bool step = ripAcc_ >= h; if (step) ripAcc_ -= h;
        rip_[ripCur_ ^ 1].bind(); rip_[ripCur_].color.bind(TU_A);
        sRip_.set("uShift", first ? shift : vec2(0)).set("uStep", step ? 1.0f : 0.0f); glutil::drawFullscreen();
        ripCur_ ^= 1; first = false;
    }
}
