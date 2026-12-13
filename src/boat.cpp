#include "boat.h"
#include <cmath>
using glm::vec2; using glm::vec3; using glm::vec4;
struct BV { vec3 p, n; vec4 c; };

void Boat::initGL() {
    std::vector<BV> v;
    auto tri = [&](vec3 a, vec3 b, vec3 c, vec4 col) { vec3 n = glm::cross(b - a, c - a); float l = glm::length(n); if (l < 1e-7f) return; n /= l; for (vec3 p : {a, b, c}) v.push_back({p, n, col}); };
    auto quad = [&](vec3 a, vec3 b, vec3 c, vec3 d, vec4 col) { tri(a, b, c, col); tri(a, c, d, col); };
    auto box = [&](vec3 lo, vec3 hi, vec4 c, float taper = 0) {
        vec3 p[8]; for (int i = 0; i < 8; i++) { p[i] = {i & 1 ? hi.x : lo.x, i & 2 ? hi.y : lo.y, i & 4 ? hi.z : lo.z}; if (i & 2) { p[i].x -= (i & 1 ? taper : -taper * 0.4f); p[i].z *= 1 - taper * 0.35f; } }
        quad(p[0], p[1], p[3], p[2], c); quad(p[4], p[6], p[7], p[5], c); quad(p[0], p[2], p[6], p[4], c); quad(p[1], p[5], p[7], p[3], c); quad(p[2], p[3], p[7], p[6], c); quad(p[0], p[4], p[5], p[1], c);
    };
    //Boat colors
    const vec4 white(0.80f, 0.80f, 0.76f, 0.8f), teal(0.02f, 0.20f, 0.24f, 1), red(0.50f, 0.06f, 0.03f, 0.4f), wood(0.36f, 0.20f, 0.09f, 0.4f), glass(0.02f, 0.035f, 0.045f, 1.2f), dark(0.05f, 0.05f, 0.055f, 0.5f);
    // Hull: cross-sections lofted from stern (x = -4) to bow (x = 4.6).
    const int N = 22; auto ring = [&](int i, vec3* r) {
        float t = i / (float)N, x = -4 + 8.6f * t, w = 1.38f * std::pow(std::max(0.0f, 1 - std::pow(t, 3.2f)), 0.62f) * (0.88f + 0.12f * std::min(1.0f, t * 4)), sheer = 0.82f + 0.62f * t * t, keel = -0.62f + 0.95f * std::pow(t, 5.0f);
        r[0] = {x, keel, 0}; r[1] = {x - 0.05f, glm::mix(keel, sheer, 0.28f), w * 0.66f}; r[2] = {x, glm::mix(keel, sheer, 0.56f), w * 0.90f}; r[3] = {x + 0.1f * t, sheer - 0.13f, w}; r[4] = {x + 0.12f * t, sheer, w + 0.035f};
    };
    for (int i = 0; i < N; i++) {
        vec3 a[5], b[5]; ring(i, a); ring(i + 1, b);
        for (int s = -1; s <= 1; s += 2) {
            auto m = [&](vec3 p) { p.z *= s; return p; };
            const vec4 cols[4] = {red, red, white, teal};
            for (int k = 0; k < 4; k++) quad(m(a[k]), m(b[k]), m(b[k + 1]), m(a[k + 1]), cols[k]);
            auto in = [&](vec3 p) { p.z = std::max(0.0f, p.z - 0.12f) * s; p.y -= 0.16f; return p; };
            quad(m(a[4]), m(b[4]), {b[4].x, b[4].y, in(b[4]).z}, {a[4].x, a[4].y, in(a[4]).z}, wood);
            quad({a[4].x, a[4].y, in(a[4]).z}, {b[4].x, b[4].y, in(b[4]).z}, in(b[4]), in(a[4]), white);
            quad(in(a[4]), in(b[4]), {b[4].x, b[4].y - 0.16f, 0}, {a[4].x, a[4].y - 0.16f, 0}, vec4(0.48f, 0.33f, 0.18f, 0.2f));   // deck
        }
    }
    vec3 r[5]; ring(0, r);
    for (int s = -1; s <= 1; s += 2) for (int k = 0; k < 4; k++) tri({r[0].x, r[4].y, 0}, vec3(r[k].x, r[k].y, r[k].z * s), vec3(r[k + 1].x, r[k + 1].y, r[k + 1].z * s), white);
    box({-0.9f, 0.7f, -0.82f}, {1.35f, 2.15f, 0.82f}, white, 0.28f); box({-0.95f, 2.12f, -0.80f}, {1.28f, 2.24f, 0.80f}, teal);      // wheelhouse and roof
    for (int s = -1; s <= 1; s += 2) { box({-0.45f, 1.5f, s * 0.765f - 0.03f}, {0.25f, 1.95f, s * 0.765f + 0.03f}, glass); box({0.35f, 1.5f, s * 0.765f - 0.03f}, {0.92f, 1.95f, s * 0.765f + 0.03f}, glass); }
    quad({1.235f, 1.5f, -0.62f}, {1.235f, 1.5f, 0.62f}, {1.14f, 1.97f, 0.58f}, {1.14f, 1.97f, -0.58f}, glass);
    box({-0.12f, 2.24f, -0.035f}, {-0.05f, 3.7f, 0.035f}, dark); box({-0.125f, 3.7f, -0.07f}, {-0.015f, 3.84f, 0.07f}, vec4(1.0f, 0.75f, 0.35f, 2));
    box({0.9f, 2.24f, 0.55f}, {1.0f, 2.34f, 0.65f}, vec4(0.1f, 1, 0.2f, 2)); box({0.9f, 2.24f, -0.65f}, {1.0f, 2.34f, -0.55f}, vec4(1, 0.08f, 0.05f, 2));
    box({-2.7f, 0.66f, -0.5f}, {-1.9f, 1.10f, 0.5f}, wood); box({-4.45f, -0.25f, -0.2f}, {-4.0f, 1.25f, 0.2f}, dark); box({3.3f, 1.2f, -0.06f}, {3.42f, 1.62f, 0.06f}, dark);
    mesh_.count = (GLsizei)v.size();
    glGenVertexArrays(1, &mesh_.vao); glGenBuffers(1, &mesh_.vbo); glBindVertexArray(mesh_.vao); glBindBuffer(GL_ARRAY_BUFFER, mesh_.vbo);
    glBufferData(GL_ARRAY_BUFFER, v.size() * sizeof(BV), v.data(), GL_STATIC_DRAW);
    glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(BV), (void*)0);
    glEnableVertexAttribArray(1); glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(BV), (void*)12);
    glEnableVertexAttribArray(2); glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, sizeof(BV), (void*)24);
    glBindVertexArray(0);
}

void Boat::reset(vec3 c, const Terrain& t, float sea) {
    float best = 1e9f; vec2 b(c.x, c.z);
    for (int i = 0; i < 4000; i++) {                          // spiral outwards until there is deep, clear water
        float a = i * 2.39996f, r = 4.0f * std::sqrt((float)i); vec2 q(c.x + r * std::cos(a), c.z + r * std::sin(a));
        if (std::fabs(q.x) > 1400 || std::fabs(q.y) > 1400) continue;
        float m = 1e9f; for (int k = 0; k < 8; k++) m = std::min(m, sea - t.height(q.x + 14 * std::cos(k * 0.785f), q.y + 14 * std::sin(k * 0.785f)));
        if (m > 4 && r < best) { best = r; b = q; break; }
    }
    pos = vec3(b.x, sea, b.y); speed = pitch = roll = vy_ = vp_ = vr_ = turn_ = 0; aground = false;
}

float Boat::waveAt(vec2 p, const Ocean& o, const Terrain& t, float sea) {
    float depth = sea - t.height(p.x, p.y), a = glm::clamp(depth / 14, 0.0f, 1.0f); a = a * a * (3 - 2 * a);   // same shoaling as ocean.vert
    return sea + o.heightAt(p) * (0.10f + 0.90f * a);
}

void Boat::update(float dt, float throttle, float steer, const Ocean& o, const Terrain& t, float sea) {
    dt = std::min(dt, 0.05f);
    float target = throttle > 0 ? throttle * 13.0f : throttle * 4.0f;
    speed += (target - speed) * (1 - std::exp(-dt * (std::fabs(target) > std::fabs(speed) ? 0.65f : 0.5f)));
    turn_ += (steer * glm::clamp(speed / 5.0f, -1.0f, 1.0f) * 0.75f - turn_) * (1 - std::exp(-dt * 2.5f));
    heading += turn_ * dt;
    vec3 f = forward(), s(-f.z, 0, f.x); vec3 next = pos + f * speed * dt;
    // Grounding: if the keel would touch, stop and slide back towards deeper water.
    aground = false;
    for (float k : {4.2f, 0.0f, -3.8f}) {
        vec3 q = next + f * k; float d = sea - t.height(q.x, q.z);
        if (d < 1.1f) { vec3 g = t.data ? t.data->normalAt(q.x, q.z) : vec3(0, 1, 0); vec2 down(g.x, g.z); float l = glm::length(down); if (l > 1e-4f) { down /= l; next += vec3(down.x, 0, down.y) * (1.1f - d + 0.3f) * std::min(1.0f, dt * 6); } speed *= std::exp(-dt * 7); aground = true; }
    }
    float lim = WORLD / 2 - 40; next.x = glm::clamp(next.x, -lim, lim); next.z = glm::clamp(next.z, -lim, lim);
    pos.x = next.x; pos.z = next.z;
    auto W = [&](vec3 q) { return waveAt({q.x, q.z}, o, t, sea); };
    float b = W(pos + f * 3.6f), a = W(pos - f * 3.4f), p = W(pos + s * 1.2f), q = W(pos - s * 1.2f);
    float wantY = (b + a + p + q) * 0.25f, wantP = std::atan2(b - a, 7.0f) + glm::clamp(speed, 0.0f, 13.0f) * 0.0075f, wantR = std::atan2(p - q, 2.4f) * 0.7f + turn_ * speed * 0.022f;
    int n = std::max(1, (int)std::ceil(dt / 0.01f)); float h = dt / n;               // stiff springs: small fixed steps
    for (int i = 0; i < n; i++) {
        vy_ += ((wantY - pos.y) * 38 - vy_ * 7.5f) * h; pos.y += vy_ * h;
        vp_ += ((wantP - pitch) * 26 - vp_ * 6.5f) * h; pitch += vp_ * h;
        vr_ += ((wantR - roll) * 22 - vr_ * 5.0f) * h; roll += vr_ * h;
    }
}

glm::mat4 Boat::model() const {
    vec3 f = forward(), s(-f.z, 0, f.x), up(0, 1, 0);
    vec3 fw = glm::normalize(f * std::cos(pitch) + up * std::sin(pitch)), sd = glm::normalize(s * std::cos(roll) + up * std::sin(roll)), u = glm::normalize(glm::cross(sd, fw)); sd = glm::cross(fw, u);
    return glm::mat4(vec4(fw, 0), vec4(u, 0), vec4(sd, 0), vec4(pos + up * 0.12f, 1));
}
void Boat::draw(const Shader& s) const { s.set("uModel", model()); glBindVertexArray(mesh_.vao); glDrawArrays(GL_TRIANGLES, 0, mesh_.count); glBindVertexArray(0); }
void Boat::wake(std::vector<RippleSource>& out) const {
    float k = glm::clamp(std::fabs(speed) / 11, 0.0f, 1.0f); if (k < 0.04f) return;
    vec3 f = forward(), s(-f.z, 0, f.x); float g = speed < 0 ? -1.0f : 1.0f;
    vec3 st = pos - f * 4.4f * g, bo = pos + f * 2.6f * g;
    out.push_back({{st.x, st.z}, 1.15f, -0.016f * k, k * 1.1f});
    for (float m : {-1.0f, 1.0f}) { vec3 q = bo + s * 1.25f * m; out.push_back({{q.x, q.z}, 0.8f, 0.012f * k, k * k * 0.75f}); }
}
