// Camera modes: fly, orbit, walk, boat, guided tour, and the composition search for the fixed shots.
#include "app.h"
#include <imgui.h>
#include <algorithm>
#include <cmath>
using glm::vec2; using glm::vec3; using glm::mat4;

static float damp(float k, float dt) { return 1 - std::exp(-k * dt); }
static float wrapDeg(float a) { return a - 360 * std::floor((a + 180) / 360); }

vec3 Camera::forward() const { float y = glm::radians(yaw), q = glm::radians(pitch); return {std::cos(q) * std::cos(y), std::sin(q), std::cos(q) * std::sin(y)}; }
View Camera::view(float aspect) const {
    View v; v.pos = pos; v.fovY = glm::radians(fov); v.aspect = aspect; v.view = glm::lookAt(pos, pos + forward(), vec3(0, 1, 0)); return v;
}

// Looks for the viewpoint that best shows "one island in the foreground and others receding" (7.5).
// 40 mm on a 36 mm wide sensor = 48.5 degrees horizontally, 28.4 degrees vertically at 16:9.
void App::presetCamera(bool exact) {
    auto isl = TerrainGenerator::placeIslands(p); if (isl.empty()) return;
    const float pitch = exact ? -20.0f : -8.5f, half = 24.2f, reach = exact ? 1500.0f : 3600.0f;
    float best = -1e9f, bestYaw = 0; vec3 bestPos(0);
    for (size_t f = 0; f < isl.size(); f++) for (int k = 0; k < 144; k++) for (int side = -1; side <= 1; side++) {
        float yaw = k * 2.5f, D = exact ? std::max(470.0f, isl[f].radius * 1.15f + 190.0f) : isl[f].radius * 1.1f + 420.0f, a = glm::radians(yaw + side * 7.0f);
        vec2 c = isl[f].pos - vec2(std::cos(a), std::sin(a)) * D, fw(std::cos(glm::radians(yaw)), std::sin(glm::radians(yaw)));
        float score = side ? 0.15f : 0.0f; float ground = r.terrain.height(c.x, c.y);
        if (ground > p.seaLevel + 60) score -= 3; else if (ground > p.seaLevel) score -= 0.5f;
        std::vector<std::pair<float, float>> spans;
        for (size_t i = 0; i < isl.size(); i++) {
            vec2 d = isl[i].pos - c; float l = glm::length(d), ang = glm::degrees(std::atan2(fw.x * d.y - fw.y * d.x, glm::dot(fw, d)));
            if (i == f) { spans.push_back({ang - glm::degrees(std::atan(isl[i].radius * 0.9f / l)), ang + glm::degrees(std::atan(isl[i].radius * 0.9f / l))}); continue; }
            if (l < isl[i].radius * 1.2f) { score -= 4; continue; }                                    // camera inside another island
            float w = glm::degrees(std::atan(isl[i].radius * 0.8f / l));
            if (std::fabs(ang) + w * 0.3f < half && l < reach && l > D) { score += 1.0f; for (auto& s : spans) if (ang > s.first && ang < s.second) score -= 0.45f; spans.push_back({ang - w, ang + w}); }
            else if (l < D && std::fabs(ang) < half + w) score -= 1.5f;                                 // something blocks the foreground
        }
        float sunSide = std::fabs(wrapDeg(p.sunAzimuth - yaw)); score += 0.35f * (1 - std::fabs(sunSide - 75) / 105);   // side light models the relief
        if (score > best) { best = score; bestYaw = yaw; bestPos = vec3(c.x, p.seaLevel + 150, c.y); }
    }
    cam.mode = CAM_FLY; cam.vel = vec3(0); float fov = glm::degrees(2 * std::atan(36.0f * 9 / 16 / 2 / 40.0f));
    bestPos.y = std::max(bestPos.y, r.terrain.height(bestPos.x, bestPos.z) + 8);
    cam.pos = bestPos; cam.yaw = bestYaw; cam.pitch = pitch; cam.fov = fov; flyT_ = 1;
}

void App::animateTo(const vec3& pos, float yaw, float pitch, float fov) {
    fromP_ = cam.pos; toP_ = pos; fromY_ = cam.yaw; toY_ = cam.yaw + wrapDeg(yaw - cam.yaw); fromPi_ = cam.pitch; toPi_ = pitch; fromF_ = cam.fov; toF_ = fov; flyT_ = 0;
}

void App::setCamMode(CamMode m) {
    if (m == cam.mode) return;
    CamMode old = cam.mode; cam.mode = m; cam.vel = vec3(0); flyT_ = 1;
    if (old == CAM_BOAT || old == CAM_WALK) cam.fov = 50;
    if (m == CAM_ORBIT && r.terrain.data) {                       // orbit the island nearest to the centre of the view
        vec3 hit; vec2 q(cam.pos.x, cam.pos.z); if (r.terrain.raycast(cam.pos, cam.forward(), 4000, hit)) q = vec2(hit.x, hit.z);
        const Island* b = nullptr; for (auto& i : r.terrain.data->islands) if (!b || glm::distance(i.pos, q) < glm::distance(b->pos, q)) b = &i;
        cam.target = vec3(b->pos.x, p.seaLevel + 25, b->pos.y); cam.dist = glm::clamp(glm::distance(cam.pos, cam.target), b->radius * 1.2f, 1600.0f);
        vec3 d = glm::normalize(cam.target - cam.pos); cam.yaw = glm::degrees(std::atan2(d.z, d.x)); cam.pitch = glm::clamp(glm::degrees(std::asin(d.y)), -75.0f, -8.0f);
    } else if (m == CAM_WALK && r.terrain.data) {                 // drop onto a beach of the nearest island
        const Island* b = nullptr; vec2 q(cam.pos.x, cam.pos.z); for (auto& i : r.terrain.data->islands) if (!b || glm::distance(i.pos, q) < glm::distance(b->pos, q)) b = &i;
        if (r.terrain.height(q.x, q.y) < p.seaLevel + 1.5f) {
            vec2 dir = q - b->pos; dir = glm::length(dir) > 1 ? glm::normalize(dir) : vec2(1, 0); float l = b->radius * 2.2f;
            while (l > 0 && r.terrain.height(b->pos.x + dir.x * l, b->pos.y + dir.y * l) < p.seaLevel + 2.0f) l -= 1.5f;
            q = b->pos + dir * l; cam.yaw = glm::degrees(std::atan2(dir.y, dir.x)) + 55; cam.pitch = -2;
        }
        cam.pos = vec3(q.x, r.terrain.height(q.x, q.y) + 1.75f, q.y); cam.vy = 0; cam.fov = 62;
    } else if (m == CAM_BOAT) {
        if (!boatPlaced_) { r.boat.reset(cam.pos, r.terrain, p.seaLevel); boatPlaced_ = true; }
        cam.boatYaw = 0; cam.boatPitch = 14; cam.fov = 55;
    } else if (m == CAM_TOUR) { buildTour(); cam.tourT = 0; cam.fov = 50; }
}

void App::buildTour() {
    tourPos_.clear(); tourLook_.clear(); if (!r.terrain.data) return;
    auto isl = r.terrain.data->islands; vec2 c(0); for (auto& i : isl) c += i.pos; c /= (float)isl.size();
    std::sort(isl.begin(), isl.end(), [&](const Island& a, const Island& b) { return std::atan2(a.pos.y - c.y, a.pos.x - c.x) < std::atan2(b.pos.y - c.y, b.pos.x - c.x); });
    for (size_t i = 0; i < isl.size(); i++) {
        auto& a = isl[i]; auto& n = isl[(i + 1) % isl.size()]; vec2 o = a.pos - c; o = glm::length(o) > 1 ? glm::normalize(o) : vec2(1, 0); vec2 s(-o.y, o.x);
        auto add = [&](vec2 q, float h, vec2 l, float lh) { q = glm::clamp(q, vec2(-1650), vec2(1650)); tourPos_.push_back({q.x, p.seaLevel + h, q.y}); tourLook_.push_back({l.x, p.seaLevel + lh, l.y}); };
        add(a.pos - s * a.radius * 1.5f + o * a.radius * 0.5f, 130, a.pos, 20);
        add(a.pos + o * a.radius * 1.55f, 26, a.pos, 35);                                 // low pass along the beach
        add(a.pos + s * a.radius * 1.4f + o * a.radius * 0.3f, 75, glm::mix(a.pos, n.pos, 0.45f), 15);
    }
}
static vec3 catmull(const std::vector<vec3>& v, float t) {
    int n = (int)v.size(), i = (int)std::floor(t); float f = t - i; auto P = [&](int k) { return v[((i + k) % n + n) % n]; };
    vec3 a = P(-1), b = P(0), c = P(1), d = P(2); return 0.5f * (2.0f * b + (c - a) * f + (2.0f * a - 5.0f * b + 4.0f * c - d) * f * f + (3.0f * b - a - 3.0f * c + d) * f * f * f);
}
void App::sampleTour(float t, vec3& pos, vec3& look) const { pos = catmull(tourPos_, t); look = catmull(tourLook_, t); }

void App::updateCamera(float dt) {
    ImGuiIO& io = ImGui::GetIO();
    const bool keys = !io.WantTextInput; auto K = [&](int k) { return keys && glfwGetKey(win, k) == GLFW_PRESS; };
    vec2 drag(0);
    if (looking_) { double x, y; glfwGetCursorPos(win, &x, &y); drag = vec2(x - mx_, y - my_); mx_ = x; my_ = y; }
    float mvF = float(K(GLFW_KEY_W) || K(GLFW_KEY_UP)) - float(K(GLFW_KEY_S) || K(GLFW_KEY_DOWN)), mvR = float(K(GLFW_KEY_D) || K(GLFW_KEY_RIGHT)) - float(K(GLFW_KEY_A) || K(GLFW_KEY_LEFT)), mvU = float(K(GLFW_KEY_E)) - float(K(GLFW_KEY_Q));
    const float boost = K(GLFW_KEY_LEFT_SHIFT) ? 4.0f : K(GLFW_KEY_LEFT_ALT) ? 0.2f : 1.0f, sens = 0.14f * cam.fov / 50;
    if (flyT_ < 1) {                                               // eased jump between viewpoints
        if (mvF != 0 || mvR != 0 || drag != vec2(0)) flyT_ = 1;
        else { flyT_ = std::min(1.0f, flyT_ + dt / 1.8f); float e = flyT_ * flyT_ * (3 - 2 * flyT_); cam.pos = glm::mix(fromP_, toP_, e); cam.yaw = glm::mix(fromY_, toY_, e); cam.pitch = glm::mix(fromPi_, toPi_, e); cam.fov = glm::mix(fromF_, toF_, e); }
    }
    vec3 f = cam.forward(), right = glm::normalize(glm::cross(f, vec3(0, 1, 0)));
    float wave = p.seaLevel;
    switch (cam.mode) {
    case CAM_FLY: {
        cam.yaw += drag.x * sens; cam.pitch = glm::clamp(cam.pitch - drag.y * sens, -89.0f, 89.0f);
        if (scroll_ != 0) cam.speed = glm::clamp(cam.speed * std::pow(1.2f, scroll_), 5.0f, 600.0f);
        vec3 want = (f * mvF + right * mvR + vec3(0, 1, 0) * mvU); if (glm::length(want) > 1) want = glm::normalize(want);
        cam.vel += (want * cam.speed * boost - cam.vel) * damp(7, dt); cam.pos += cam.vel * dt; break; }
    case CAM_ORBIT: {
        cam.yaw += drag.x * sens * 1.6f - mvR * 35 * dt; cam.pitch = glm::clamp(cam.pitch - drag.y * sens * 1.6f - mvF * 20 * dt, -88.0f, -1.5f);
        if (!looking_ && mvR == 0) cam.yaw += 2.2f * dt;           // slow turntable
        cam.dist = glm::clamp(cam.dist * std::pow(0.88f, scroll_), 60.0f, 2600.0f); cam.pos = cam.target - cam.forward() * cam.dist; break; }
    case CAM_WALK: {
        cam.yaw += drag.x * sens; cam.pitch = glm::clamp(cam.pitch - drag.y * sens, -89.0f, 89.0f);
        vec3 h = glm::normalize(vec3(f.x, 0, f.z)), want = h * mvF + right * mvR; if (glm::length(want) > 1) want = glm::normalize(want);
        float spd = boost > 1 ? 11.0f : 4.2f; vec3 flat(cam.vel.x, 0, cam.vel.z); flat += (want * spd - flat) * damp(9, dt); cam.vel = flat;
        vec3 np = cam.pos + flat * dt; float lim = WORLD / 2 - 5; np.x = glm::clamp(np.x, -lim, lim); np.z = glm::clamp(np.z, -lim, lim);
        float g0 = r.terrain.height(cam.pos.x, cam.pos.z), g1 = r.terrain.height(np.x, np.z); float run = glm::length(vec2(np.x - cam.pos.x, np.z - cam.pos.z));
        if (cam.grounded && run > 1e-4f && (g1 - g0) / run > 1.35f) np = cam.pos;      // too steep to climb
        float ground = r.terrain.height(np.x, np.z) + 1.75f, swim = p.seaLevel + 0.55f; bool swimming = ground < swim; if (swimming) ground = swim;
        if (K(GLFW_KEY_SPACE) && cam.grounded && !swimming) { cam.vy = 5.2f; cam.grounded = false; }
        cam.vy -= 12 * dt; np.y = cam.pos.y + cam.vy * dt;
        if (np.y <= ground || (cam.grounded && np.y - ground < 0.5f)) { np.y = cam.grounded ? cam.pos.y + (ground - cam.pos.y) * damp(18, dt) : ground; cam.vy = 0; cam.grounded = true; } else cam.grounded = false;
        cam.pos = np; break; }
    case CAM_BOAT: {
        cam.boatYaw += drag.x * sens * 1.4f; cam.boatPitch = glm::clamp(cam.boatPitch + drag.y * sens * 1.4f, 2.0f, 80.0f);
        if (!looking_) cam.boatYaw = wrapDeg(cam.boatYaw) * std::exp(-dt * 0.5f * (std::fabs(r.boat.speed) > 2 ? 1.0f : 0.0f));
        cam.boatDist = glm::clamp(cam.boatDist * std::pow(0.88f, scroll_), 8.0f, 90.0f);
        float want = glm::degrees(r.boat.heading) + cam.boatYaw; cam.yaw += wrapDeg(want - cam.yaw) * damp(looking_ ? 20.0f : 3.0f, dt); cam.pitch += (-cam.boatPitch - cam.pitch) * damp(8, dt);
        vec3 look = r.boat.pos + vec3(0, 2.2f, 0); cam.pos = look - cam.forward() * cam.boatDist; break; }
    case CAM_TOUR: {
        if (mvF != 0 || mvR != 0 || drag != vec2(0)) { setCamMode(CAM_FLY); toast("Tour stopped: you have the controls"); break; }
        if (tourPos_.empty()) break;
        cam.tourT += dt / 11.0f; vec3 ps, lk; sampleTour(cam.tourT, ps, lk); float floor_ = r.terrain.height(ps.x, ps.z) + 18; ps.y = std::max(ps.y, floor_);
        if (cam.tourT < 0.25f) ps = glm::mix(cam.pos, ps, glm::smoothstep(0.0f, 0.25f, cam.tourT)); else cam.pos = ps;
        vec3 d = glm::normalize(lk - ps); float k = damp(2.2f, dt); cam.pos = glm::mix(cam.pos, ps, damp(4, dt)); cam.yaw += wrapDeg(glm::degrees(std::atan2(d.z, d.x)) - cam.yaw) * k; cam.pitch += (glm::degrees(std::asin(d.y)) - cam.pitch) * k; break; }
    }
    scroll_ = 0;
    // Never enter the ground. Keep a hand's width away from the moving water surface, so the lens is always clearly above or below it.
    if (cam.mode != CAM_WALK) {
        cam.pos = glm::clamp(cam.pos, vec3(-6000, -200, -6000), vec3(6000, 2500, 6000));
        float g = r.terrain.height(cam.pos.x, cam.pos.z); bool in = std::fabs(cam.pos.x) < WORLD / 2 && std::fabs(cam.pos.z) < WORLD / 2;
        cam.pos.y = std::max(cam.pos.y, in ? g + 1.4f : p.seaLevel + 1.0f);
        if (cam.mode == CAM_BOAT || cam.mode == CAM_ORBIT || cam.mode == CAM_TOUR) cam.pos.y = std::max(cam.pos.y, Boat::waveAt({cam.pos.x, cam.pos.z}, r.ocean, r.terrain, p.seaLevel) + 0.9f);
    } else cam.pos.y = std::max(cam.pos.y, Boat::waveAt({cam.pos.x, cam.pos.z}, r.ocean, r.terrain, p.seaLevel) + 0.45f);
    (void)wave;
}

bool App::underwater(const vec3& q) const {
    if (!p.showWater || stage < ST_OCEAN || p.debugView) return false;
    bool in = std::fabs(q.x) < WORLD / 2 && std::fabs(q.z) < WORLD / 2;
    return in && q.y < (p.oceanTechnique == 2 ? p.seaLevel : Boat::waveAt({q.x, q.z}, r.ocean, r.terrain, p.seaLevel));
}
