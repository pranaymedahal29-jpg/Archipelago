#include "renderer.h"
#include <glm/gtx/component_wise.hpp>
#include "noise.h"
#include "parallel.h"
#include <cmath>
#include <cstdio>
#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STBIW_WINDOWS_UTF8
#include <stb_image_write.h>
using glm::mat4; using glm::vec2; using glm::vec3; using glm::vec4;

void Renderer::initGL() {
    glutil::initFullscreen();
    glGenBuffers(1, &ubo_);
    sTerrain_.init("terrain.vert", "terrain.frag"); sTerrainDepth_.init("terrain.vert", "depth.frag");
    sOcean_.init("ocean.vert", "ocean.frag"); sSky_.init("fullscreen.vert", "sky.frag");
    sBoat_.init("boat.vert", "boat.frag"); sBoatDepth_.init("boat.vert", "depth.frag");
    sDown_.init("fullscreen.vert", "bloom_down.frag"); sUp_.init("fullscreen.vert", "bloom_up.frag");
    sTone_.init("fullscreen.vert", "tonemap.frag"); sFxaa_.init("fullscreen.vert", "fxaa.frag"); sUnder_.init("fullscreen.vert", "underwater.frag");
    sAcc_.init("fullscreen.vert", "accumulate.frag"); sResolve_.init("fullscreen.vert", "resolve.frag"); sMap_.init("fullscreen.vert", "minimap.frag");
    terrain.initGL(); veg.initGL(); ocean.initGL(); sky.initGL(); boat.initGL();
    createNoise(); map_.create(256, 256, GL_RGBA8, false);
    for (auto& q : query_) glGenQueries(T_COUNT, q);
    glEnable(GL_DEPTH_CLAMP);                                     // shadow casters in front of the light volume still count
    glutil::drainErrors("init");
}

// All surface detail comes from this one tiling texture computed at start-up: no image files are used.
void Renderer::createNoise() {
    const int N = 512; std::vector<unsigned short> px((size_t)N * N * 4);
    auto worley = [](float x, float y, int per, uint32_t s, float& f2) {
        int ix = (int)std::floor(x), iy = (int)std::floor(y); float f1 = 9; f2 = 9;
        for (int j = -1; j <= 1; j++) for (int i = -1; i <= 1; i++) {
            int a = ((ix + i) % per + per) % per, b = ((iy + j) % per + per) % per;
            float dx = ix + i + hash01(a, b, s) - x, dy = iy + j + hash01(a, b, s + 1) - y, d = std::sqrt(dx * dx + dy * dy);
            if (d < f1) { f2 = f1; f1 = d; } else if (d < f2) f2 = d;
        }
        return f1;
    };
    parallelFor(N, [&](int j) {
        for (int i = 0; i < N; i++) {
            float u = i / (float)N, v = j / (float)N, f2, g2, h2;
            float r = 0.5f + 0.62f * fbm(u * 6, v * 6, 6, 101, 6);                                          // R: broad fBm
            float g = worley(u * 16, v * 16, 16, 303, f2);                                                  // G: cells, for caustics
            float b = 0.5f + 0.62f * fbm(u * 16, v * 16, 5, 202, 16);                                        // B: fine fBm
            float w1 = worley(u * 12, v * 12, 12, 404, g2), w2 = worley(u * 29, v * 29, 29, 505, h2);        // A: foam lace
            float a = 1 - glm::clamp((g2 - w1) * 1.5f, 0.0f, 1.0f) * 0.62f - glm::clamp((h2 - w2) * 1.5f, 0.0f, 1.0f) * 0.38f;
            float c[4] = {r, g, b, a};
            for (int k = 0; k < 4; k++) px[((size_t)j * N + i) * 4 + k] = (unsigned short)(glm::clamp(c[k], 0.0f, 1.0f) * 65535.0f);
        }
    });
    noise_.create2D(N, N, GL_RGBA16, GL_RGBA, GL_UNSIGNED_SHORT, px.data(), GL_LINEAR_MIPMAP_LINEAR, GL_LINEAR, GL_REPEAT);
    glutil::enableAnisotropy(noise_, 4);
}

void Renderer::createShadow(int res) {
    shadowRes_ = res;
    shadowTex_.createArray(res, res, 4, GL_DEPTH_COMPONENT32F, GL_DEPTH_COMPONENT, GL_FLOAT, GL_LINEAR, GL_LINEAR, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
    if (!shadowFbo_) glGenFramebuffers(1, &shadowFbo_);
    glBindFramebuffer(GL_FRAMEBUFFER, shadowFbo_); glDrawBuffer(GL_NONE); glReadBuffer(GL_NONE);
    glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, shadowTex_.id, 0, 0); glutil::checkFbo("shadow");
}

void Renderer::resize(int w, int h) {
    w = std::max(w, 16); h = std::max(h, 16);
    if (scene_.w == w && scene_.h == h) return;
    scene_.create(w, h, GL_RGBA16F, true); copy_.create(w, h, GL_RGBA16F, true);
    reflect_.create(std::max(8, w / 2), std::max(8, h / 2), GL_RGBA16F, true);
    for (int i = 0; i < 6; i++) { int a = std::max(1, w >> (i + 1)), b = std::max(1, h >> (i + 1)); bloom_[i].create(a, b, GL_RGBA16F, false); bloomUp_[i].create(a, b, GL_RGBA16F, false); }
    accum_.destroy(); resolved_.destroy();
}

void Renderer::setFrame(const FrameUniforms& f) {
    glBindBuffer(GL_UNIFORM_BUFFER, ubo_); glBufferData(GL_UNIFORM_BUFFER, sizeof f, &f, GL_STREAM_DRAW); glBindBufferBase(GL_UNIFORM_BUFFER, 0, ubo_);
}

void Renderer::beginTimer(int i) { if (timers) { glBeginQuery(GL_TIME_ELAPSED, query_[qFrame_ & 1][i]); qUsed_[qFrame_ & 1][i] = true; } }
void Renderer::endTimer() { if (timers) glEndQuery(GL_TIME_ELAPSED); }

void Renderer::renderScene(const Params& p, const View& v, float time, int stage, bool underwater, const Brush& br, vec2 sj) {
    if (timers) {                                                  // collect the results of two frames ago
        qFrame_++; int q = qFrame_ & 1;
        for (int i = 0; i < T_COUNT; i++) if (i != T_SIM) { float ms = 0; if (qUsed_[q][i]) { GLint ok = 0; glGetQueryObjectiv(query_[q][i], GL_QUERY_RESULT_AVAILABLE, &ok); if (!ok) continue; GLuint64 ns = 0; glGetQueryObjectui64v(query_[q][i], GL_QUERY_RESULT, &ns); ms = ns * 1e-6f; } gpuMs[i] += (ms - gpuMs[i]) * 0.1f; qUsed_[q][i] = false; }
    }
    const SkyState& s = sky.state; const bool dbg = p.debugView > 0 && stage >= ST_MATERIAL;
    const bool water = p.showWater && stage >= ST_OCEAN && !dbg, plants = p.showVegetation && stage >= ST_SCATTER && terrain.data && (!dbg || p.debugView == 7);
    const bool shadows = p.shadows && glm::compMax(s.lightCol) > 1e-4f; const float ground = std::max(terrain.height(v.pos.x, v.pos.z), p.seaLevel), alt = std::max(v.pos.y - ground, 1.0f);
    if (shadowRes_ != p.shadowRes) createShadow(p.shadowRes);

    FrameUniforms f{};
    vec3 L = s.lightDir;
    if (sj != vec2(0)) { vec3 a = glm::normalize(glm::cross(L, vec3(0.01f, 1, 0.02f))), b = glm::cross(L, a); L = glm::normalize(L + (a * sj.x + b * sj.y) * 0.0075f); }   // soft shadow edges in stills
    f.view = v.view; f.viewProj = v.proj * v.view; f.invViewProj = glm::inverse(f.viewProj);
    f.cam = vec4(v.pos, time); f.light = vec4(L, 0.60f); f.lightCol = vec4(s.lightCol, 1 - s.night); f.sun = vec4(s.sunDir, s.night);
    f.ambUp = vec4(s.ambUp, 0); f.ambDown = vec4(s.ambDown, 0);
    float tanH = std::tan(v.fovY / 2), diag = std::atan(tanH * std::sqrt(1 + v.aspect * v.aspect)), cd = std::cos(diag);
    float kc = diag < 0.785f ? 1 / (2 * cd) : cd, kr = (diag < 0.785f ? 1 / (2 * cd) : std::sin(diag)) * 1.02f;       // smallest sphere around a view cone
    f.fog = vec4(p.haze * p.haze * 0.00135f, 260.0f, kr, stage >= ST_FINAL ? p.clouds : 0.0f);
    f.sea = vec4(p.seaLevel, WORLD, 0, stage >= ST_OCEAN ? glm::clamp(p.waveScale * 1.9f, 0.0f, 1.3f) : 0.0f);
    float near0 = glm::clamp(alt * 0.5f, 12.0f, 250.0f), far0 = 2800;
    for (int i = 0; i < 4; i++) { float t = (i + 1) / 4.0f; f.splits[i] = glm::mix(near0 + (far0 - near0) * t, near0 * std::pow(far0 / near0, t), 0.88f); }
    f.screen = vec4(scene_.w, scene_.h, 1.0f / scene_.w, 1.0f / scene_.h);
    f.shallow = vec4(p.shallowColor, p.clarity); f.deep = vec4(p.deepColor, p.shoreFoam);
    f.oceanL = vec4(ocean.lengths(), p.oceanTechnique); f.ripple = vec4(ocean.rippleCenter(), RIPPLE_SIZE, 0);
    f.misc = vec4(terrain.blend, dbg ? p.debugView : 0, shadows ? 1 : 0, glm::clamp(std::fabs(v.pos.y - p.seaLevel) * 0.12f, 0.4f, 40.0f));
    float wa = glm::radians(p.windDir); f.wind = vec4(std::cos(wa), std::sin(wa), p.windSpeed, p.treeSway);
    f.stage = vec4(stage >= ST_MATERIAL, water, stage >= ST_FINAL && !dbg, underwater);
    f.brush = vec4(br.pos, br.radius, br.visible);

    terrain.bind(); ocean.bind(); sky.bind(); noise_.bind(TU_NOISE);
    glDisable(GL_BLEND); glDisable(GL_CULL_FACE); glEnable(GL_DEPTH_TEST); glDepthFunc(GL_LEQUAL); glDepthMask(GL_TRUE);

    // ---------------------------------------------------------------- 1. cascaded shadow maps
    beginTimer(T_SHADOW);
    if (shadows) {
        glBindFramebuffer(GL_FRAMEBUFFER, shadowFbo_); glViewport(0, 0, shadowRes_, shadowRes_);
        glEnable(GL_POLYGON_OFFSET_FILL); glPolygonOffset(1.5f, 2.0f);
        vec3 fw = -vec3(v.view[0][2], v.view[1][2], v.view[2][2]); mat4 lv = glm::lookAt(vec3(0), -L, std::fabs(L.y) > 0.99f ? vec3(1, 0, 0) : vec3(0, 1, 0));
        for (int c = 0; c < 4; c++) {
            float R = f.splits[c] * kr, texel = 2 * R / shadowRes_; vec3 ce = vec3(lv * vec4(v.pos + fw * (f.splits[c] * kc), 1));
            ce.x = std::floor(ce.x / texel) * texel; ce.y = std::floor(ce.y / texel) * texel;                             // whole-texel steps stop shimmering
            f.shadow[c] = glm::ortho(ce.x - R, ce.x + R, ce.y - R, ce.y + R, -ce.z - R - 900, -ce.z + R) * lv;
        }
        for (int c = 0; c < 4; c++) {
            glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, shadowTex_.id, 0, c); glClear(GL_DEPTH_BUFFER_BIT);
            FrameUniforms g = f; g.viewProj = f.shadow[c]; setFrame(g);
            terrain.draw(g.viewProj, v.pos, c * 0.5f, false, sTerrainDepth_.use());
            if (plants) veg.draw(*terrain.data, p, g.viewProj, v.pos, true, c == 0 ? 0 : c == 1 ? 1 : 2, f.splits[c] * 1.6f);
            if (boatVisible && water && c < 3) boat.draw(sBoatDepth_.use());
        }
        glDisable(GL_POLYGON_OFFSET_FILL);
    }
    endTimer();
    shadowTex_.bind(TU_SHADOW);

    // ---------------------------------------------------------------- 2. planar reflection (mirrored camera, clipped at the sea)
    beginTimer(T_REFLECT);
    const bool refl = p.reflections && water && !underwater;
    if (refl) {
        mat4 mir = glm::translate(mat4(1), vec3(0, 2 * p.seaLevel, 0)) * glm::scale(mat4(1), vec3(1, -1, 1));
        FrameUniforms g = f; g.view = v.view * mir; g.viewProj = v.proj * g.view; g.invViewProj = glm::inverse(g.viewProj); g.cam.y = 2 * p.seaLevel - v.pos.y; g.sea.z = 1; g.stage.y = 1; g.brush.w = 0;
        setFrame(g); reflect_.bind(); glClearColor(0, 0, 0, 0); glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT); glEnable(GL_CLIP_DISTANCE0);
        terrain.draw(g.viewProj, v.pos, 1, false, sTerrain_.use());
        if (plants) veg.draw(*terrain.data, p, g.viewProj, v.pos, false, 1, 1500);
        if (boatVisible) boat.draw(sBoat_.use());
        glDisable(GL_CLIP_DISTANCE0);
    }
    endTimer();

    // ---------------------------------------------------------------- 3. opaque scene and sky
    beginTimer(T_SCENE);
    setFrame(f); scene_.bind(); glClearColor(0, 0, 0, 1); glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    const bool wire = p.wireframe || stage == ST_GRID;
    if (wire) glPolygonMode(GL_FRONT_AND_BACK, GL_LINE);
    terrain.draw(f.viewProj, v.pos, stage == ST_GRID ? 2.5f : wire ? 1.5f : 0, dbg && p.debugView == 8, sTerrain_.use());      // the bare grid is shown at every 4th to 16th line so it stays legible
    if (plants && !dbg) veg.draw(*terrain.data, p, f.viewProj, v.pos, false, 0, 1e9f); else veg.drawnTrees = veg.drawnRocks = veg.drawnTris = 0;
    if (boatVisible && water) boat.draw(sBoat_.use());
    if (wire) glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
    sSky_.use(); glutil::drawFullscreen();
    endTimer();

    // ---------------------------------------------------------------- 4. water, which refracts a copy of the scene
    beginTimer(T_WATER);
    if (water) {
        glBindFramebuffer(GL_READ_FRAMEBUFFER, scene_.fbo); glBindFramebuffer(GL_DRAW_FRAMEBUFFER, copy_.fbo);
        glBlitFramebuffer(0, 0, scene_.w, scene_.h, 0, 0, scene_.w, scene_.h, GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT, GL_NEAREST);
        copy_.color.bind(TU_SCENE_COLOR); copy_.depth.bind(TU_SCENE_DEPTH); reflect_.color.bind(TU_REFLECT);
        scene_.bind(); sOcean_.use().set("uUseReflect", refl ? 1.0f : 0.0f);
        if (wire) glPolygonMode(GL_FRONT_AND_BACK, GL_LINE);
        ocean.drawGrid(0);
        if (wire) glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
        if (underwater) {
            glDisable(GL_DEPTH_TEST);
            glBindFramebuffer(GL_READ_FRAMEBUFFER, scene_.fbo); glBindFramebuffer(GL_DRAW_FRAMEBUFFER, copy_.fbo);
            glBlitFramebuffer(0, 0, scene_.w, scene_.h, 0, 0, scene_.w, scene_.h, GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT, GL_NEAREST);
            scene_.bind(); glDepthMask(GL_FALSE); copy_.color.bind(TU_A); sUnder_.use(); glutil::drawFullscreen(); glDepthMask(GL_TRUE);
        }
    }
    endTimer();
    glDisable(GL_DEPTH_TEST);
}

void Renderer::post(const Params& p, const Texture& hdr, GLuint fbo, int w, int h, bool fxaa) {
    beginTimer(T_POST);
    glDisable(GL_DEPTH_TEST); glDisable(GL_BLEND);
    const Texture* src = &hdr; const bool bloom = p.bloom > 0.001f && !p.debugView;
    if (bloom) {
        sDown_.use();
        for (int i = 0; i < 6; i++) { bloom_[i].bind(); src->bind(TU_A); sDown_.set("uTexel", vec2(1.0f / src->w, 1.0f / src->h)).set("uFirst", i == 0 ? 1.0f : 0.0f); glutil::drawFullscreen(); src = &bloom_[i].color; }
        sUp_.use(); glEnable(GL_BLEND); glBlendFunc(GL_ONE, GL_ONE);
        for (int i = 4; i >= 0; i--) { bloom_[i].bind(); bloom_[i + 1].color.bind(TU_A); sUp_.set("uTexel", vec2(1.0f / bloom_[i + 1].w, 1.0f / bloom_[i + 1].h)); glutil::drawFullscreen(); }
        glDisable(GL_BLEND);
    }
    if (ldr_.w != hdr.w || ldr_.h != hdr.h) ldr_.create(hdr.w, hdr.h, GL_RGBA8, false);
    ldr_.bind(); hdr.bind(TU_A); bloom_[0].color.bind(TU_B);
    sTone_.use().set("uExposure", p.debugView ? 1.0f : sky.state.exposure * std::exp2(p.exposure)).set("uBloom", bloom ? p.bloom : 0.0f).set("uMode", p.debugView ? 3 : p.tonemap).set("uVignette", 0.35f); glutil::drawFullscreen();
    glBindFramebuffer(GL_FRAMEBUFFER, fbo); glViewport(0, 0, w, h); ldr_.color.bind(TU_A);
    sFxaa_.use().set("uTexel", vec2(1.0f / ldr_.w, 1.0f / ldr_.h)).set("uOn", fxaa ? 1.0f : 0.0f); glutil::drawFullscreen();
    endTimer();
}

void Renderer::drawMinimap(float sea) {
    glDisable(GL_DEPTH_TEST); glDisable(GL_BLEND);
    terrain.bind(); map_.bind(); sMap_.use().set("uSeaLevel", sea); glutil::drawFullscreen();
}

void Renderer::accumBegin() {
    if (!accum_.fbo) { accum_.create(scene_.w, scene_.h, GL_RGBA32F, false, GL_NEAREST); resolved_.create(scene_.w, scene_.h, GL_RGBA16F, false); }
    accum_.bind(); glClearColor(0, 0, 0, 0); glClear(GL_COLOR_BUFFER_BIT);
}
void Renderer::accumAdd() {
    glDisable(GL_DEPTH_TEST); glEnable(GL_BLEND); glBlendFunc(GL_ONE, GL_ONE);
    accum_.bind(); scene_.color.bind(TU_A); sAcc_.use(); glutil::drawFullscreen(); glDisable(GL_BLEND);
}
void Renderer::accumResolve(int n) { resolved_.bind(); accum_.color.bind(TU_A); sResolve_.use().set("uScale", 1.0f / std::max(n, 1)); glutil::drawFullscreen(); }

bool Renderer::savePng(const std::string& path, const Params& p, const Texture& hdr, int w, int h, bool fxaa) {
    Target t; t.create(w, h, GL_RGBA8, false);
    post(p, hdr, t.fbo, w, h, fxaa);
    std::vector<unsigned char> px((size_t)w * h * 3);
    glPixelStorei(GL_PACK_ALIGNMENT, 1); glBindFramebuffer(GL_FRAMEBUFFER, t.fbo); glReadPixels(0, 0, w, h, GL_RGB, GL_UNSIGNED_BYTE, px.data());
    t.destroy(); glBindFramebuffer(GL_FRAMEBUFFER, 0);
    stbi_flip_vertically_on_write(1);
    return stbi_write_png(path.c_str(), w, h, 3, px.data(), w * 3) != 0;
}
