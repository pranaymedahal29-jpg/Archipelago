#include "vegetation.h"
#include "noise.h"
#include <cmath>
#include <map>
using glm::vec2; using glm::vec3; using glm::vec4;
static const float PI = 3.14159265f;
struct PV { vec3 p, n, t; };
struct Builder {
    std::vector<PV> v; std::vector<unsigned> id;
    unsigned add(vec3 p, vec3 n, vec3 t) { v.push_back({p, n, t}); return (unsigned)v.size() - 1; }
    void quad(unsigned a, unsigned b, unsigned c, unsigned d) { id.insert(id.end(), {a, b, c, b, d, c}); }
};
static Mesh uploadMesh(const Builder& b, GLuint stream) {
    Mesh m; m.count = (GLsizei)b.id.size();
    glGenVertexArrays(1, &m.vao); glGenBuffers(1, &m.vbo); glGenBuffers(1, &m.ibo); glBindVertexArray(m.vao);
    glBindBuffer(GL_ARRAY_BUFFER, m.vbo); glBufferData(GL_ARRAY_BUFFER, b.v.size() * sizeof(PV), b.v.data(), GL_STATIC_DRAW);
    for (int i = 0; i < 3; i++) { glEnableVertexAttribArray(i); glVertexAttribPointer(i, 3, GL_FLOAT, GL_FALSE, sizeof(PV), (void*)(i * sizeof(vec3))); }
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m.ibo); glBufferData(GL_ELEMENT_ARRAY_BUFFER, b.id.size() * 4, b.id.data(), GL_STATIC_DRAW);
    glBindBuffer(GL_ARRAY_BUFFER, stream);
    for (int i = 3; i < 5; i++) { glEnableVertexAttribArray(i); glVertexAttribDivisor(i, 1); glVertexAttribPointer(i, 4, GL_FLOAT, GL_FALSE, sizeof(Instance), (void*)((i - 3) * sizeof(vec4))); }
    glBindVertexArray(0);
    return m;
}

static Builder buildPalm(int lod) {
    Builder b; const float H = 8.6f; const int sides = lod == 0 ? 8 : lod == 1 ? 5 : 3, rings = lod == 0 ? 9 : lod == 1 ? 4 : 1;
    auto trunk = [&](float t) { return vec3(1.15f * t * t, H * t, 0.35f * std::sin(t * 2.4f)); };   // slight natural lean
    for (int r = 0; r <= rings; r++) {
        float t = r / (float)rings, rad = glm::mix(0.21f, 0.11f, t) * (r == 0 ? 1.5f : 1.0f); vec3 c = trunk(t); if (r == 0) c.y = -0.7f;
        for (int s = 0; s <= sides; s++) { float a = 2 * PI * s / sides; vec3 n(std::cos(a), 0, std::sin(a)); b.add(c + n * rad, n, {s / (float)sides, t, 0}); }
        if (r) for (int s = 0; s < sides; s++) { unsigned q = (r - 1) * (sides + 1) + s; b.quad(q, q + 1, q + sides + 1, q + sides + 2); }
    }
    const vec3 top = trunk(1); const int fronds = lod == 0 ? 24 : lod == 1 ? 17 : 10, seg = lod == 0 ? 8 : lod == 1 ? 4 : 2;
    for (int f = 0; f < fronds; f++) {
        float r0 = hash01(f, 0, 5), r1 = hash01(f, 1, 5), r2 = hash01(f, 2, 5);
        float a = f * 2.39996f + r0 * 0.4f, lift = glm::mix(1.15f, -0.25f, (f + 0.5f) / fronds) + (r1 - 0.5f) * 0.3f, len = glm::mix(3.7f, 4.9f, r2);
        vec3 dir(std::cos(a), 0, std::sin(a)), side(-dir.z, 0, dir.x); vec3 p = top; float pitch = lift; unsigned prev = 0;
        for (int s = 0; s <= seg; s++) {
            float t = s / (float)seg; vec3 fw = dir * std::cos(pitch) + vec3(0, std::sin(pitch), 0), up = glm::normalize(glm::cross(side, fw)); if (up.y < 0 && pitch > -1.4f) up = -up;
            float w = (lod == 2 ? 0.55f : 0.78f) * std::pow(std::sin(PI * glm::clamp(t * 0.93f + 0.05f, 0.0f, 1.0f)), 0.6f) + 0.03f;
            vec3 droop = -up * w * 0.55f;                                     // leaflets hang in an inverted V
            vec3 nl = glm::normalize(up - side * 0.5f), nr = glm::normalize(up + side * 0.5f);
            unsigned q = b.add(p - side * w + droop, nl, {-1, t, 1}); b.add(p, up, {0, t, 1}); b.add(p + side * w + droop, nr, {1, t, 1});
            if (s) { b.quad(prev, prev + 1, q, q + 1); b.quad(prev + 1, prev + 2, q + 1, q + 2); }
            prev = q; p += fw * (len / seg); pitch -= (2.0f + 0.5f * r0) / seg * (0.5f + t);
        }
    }
    if (lod == 0) for (int c = 0; c < 5; c++) {                              // coconuts
        float a = c * 1.2566f; vec3 o = top + vec3(std::cos(a) * 0.23f, -0.22f, std::sin(a) * 0.23f); unsigned s = (unsigned)b.v.size();
        static const vec3 d[6] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
        for (auto& k : d) b.add(o + k * 0.15f, k, {0, 0, 2});
        static const int t[8][3] = {{0, 2, 4}, {4, 2, 1}, {1, 2, 5}, {5, 2, 0}, {0, 4, 3}, {4, 1, 3}, {1, 5, 3}, {5, 0, 3}};
        for (auto& k : t) for (int i : k) b.id.push_back(s + i);
    }
    return b;
}

static Builder buildRock(int subdiv) {
    const float X = 0.525731f, Z = 0.850651f;
    std::vector<vec3> v = {{-X, 0, Z}, {X, 0, Z}, {-X, 0, -Z}, {X, 0, -Z}, {0, Z, X}, {0, Z, -X}, {0, -Z, X}, {0, -Z, -X}, {Z, X, 0}, {-Z, X, 0}, {Z, -X, 0}, {-Z, -X, 0}};
    std::vector<unsigned> id = {0, 4, 1, 0, 9, 4, 9, 5, 4, 4, 5, 8, 4, 8, 1, 8, 10, 1, 8, 3, 10, 5, 3, 8, 5, 2, 3, 2, 7, 3, 7, 10, 3, 7, 6, 10, 7, 11, 6, 11, 0, 6, 0, 1, 6, 6, 1, 10, 9, 0, 11, 9, 11, 2, 9, 2, 5, 7, 2, 11};
    for (int s = 0; s < subdiv; s++) {
        std::vector<unsigned> o; std::map<std::pair<unsigned, unsigned>, unsigned> mid;
        auto m = [&](unsigned a, unsigned b) { auto k = std::make_pair(std::min(a, b), std::max(a, b)); auto it = mid.find(k); if (it != mid.end()) return it->second; v.push_back(glm::normalize(v[a] + v[b])); return mid[k] = (unsigned)v.size() - 1; };
        for (size_t i = 0; i < id.size(); i += 3) { unsigned a = id[i], b = id[i + 1], c = id[i + 2], d = m(a, b), e = m(b, c), f = m(c, a); o.insert(o.end(), {a, d, f, b, e, d, c, f, e, d, e, f}); }
        id = o;
    }
    // Chisel the sphere with a few random planes, then add noise: reads as a broken boulder rather than a blob.
    for (auto& p : v) {
        vec3 d = p; float r = 1;
        for (int k = 0; k < 11; k++) { vec3 n = glm::normalize(vec3(hash01(k, 1, 9) - 0.5f, hash01(k, 2, 9) - 0.5f, hash01(k, 3, 9) - 0.5f)); float c = glm::dot(d, n), lim = 0.70f + 0.18f * hash01(k, 4, 9); if (c > 0.01f) r = std::min(r, lim / c); }
        r *= 1 + 0.10f * fbm(d.x * 2.1f + 5, d.y * 2.1f + d.z * 1.7f, 3, 21); p = d * r * vec3(1.65f, 1.15f, 1.65f);
    }
    std::vector<vec3> n(v.size(), vec3(0));
    for (size_t i = 0; i < id.size(); i += 3) { vec3 c = glm::cross(v[id[i + 1]] - v[id[i]], v[id[i + 2]] - v[id[i]]); for (int k = 0; k < 3; k++) n[id[i + k]] += c; }
    Builder b; for (size_t i = 0; i < v.size(); i++) { vec3 q = glm::normalize(n[i]); if (glm::dot(q, v[i]) < 0) q = -q; b.add(v[i], q, {0, 0, 3}); } b.id = id;
    return b;
}

void Vegetation::initGL() {
    lit_.init("plant.vert", "plant.frag");
    depth_.init("plant.vert", "depth.frag", "#define DEPTH_ONLY\n#define LEAF");
    glGenBuffers(1, &stream_);
    for (int i = 0; i < 3; i++) palm_[i] = uploadMesh(buildPalm(i), stream_);
    for (int i = 0; i < 2; i++) rock_[i] = uploadMesh(buildRock(i ? 1 : 3), stream_);
}

void Vegetation::draw(const TerrainData& d, const Params& p, const glm::mat4& vp, vec3 eye, bool depthOnly, int minLod, float maxDist, bool wire) {
    for (auto& l : lists_) l.clear();
    vec4 pl[6]; glm::mat4 t = glm::transpose(vp);
    pl[0] = t[3] + t[0]; pl[1] = t[3] - t[0]; pl[2] = t[3] + t[1]; pl[3] = t[3] - t[1]; pl[4] = t[3] + t[2]; pl[5] = t[3] - t[2];
    const float far = std::min(p.scatterDistance, maxDist);
    for (auto& s : d.tiles) {
        if (glm::length(glm::max(glm::max(s.lo - eye, eye - s.hi), vec3(0))) > far) continue;       // far islands: no scattering
        bool vis = true;
        for (int k = 0; k < (depthOnly ? 4 : 6) && vis; k++) { auto& q = pl[k]; vis = q.x * (q.x > 0 ? s.hi.x : s.lo.x) + q.y * (q.y > 0 ? s.hi.y : s.lo.y) + q.z * (q.z > 0 ? s.hi.z : s.lo.z) + q.w >= 0; }
        if (!vis) continue;
        for (int kind = 0; kind < 2; kind++) {
            const Instance* a = (kind ? d.rocks : d.trees).data() + s.first[kind];
            for (int i = 0; i < s.count[kind]; i++) {
                float dist = glm::distance(a[i].pos, eye);
                // Density falls with distance; the survivors grow slightly so that the canopy keeps its volume.
                float keep = glm::mix(1.0f, 0.45f, glm::smoothstep(350.0f, 2200.0f, dist)) * (1 - glm::smoothstep(far * 0.9f, far, dist));
                float h = a[i].rnd * 7.31f; h -= std::floor(h);
                if (h > keep) continue;
                int lod = kind ? (dist < 160 ? 0 : 1) : (dist < 90 ? 0 : dist < 300 ? 1 : 2);
                lod = kind ? std::max(lod, std::min(minLod, 1)) : std::max(lod, minLod);
                auto& l = lists_[kind ? 3 + lod : lod]; l.push_back(a[i]); l.back().scale *= 1 + 0.35f * (1 - keep);
            }
        }
    }
    Shader& s = depthOnly ? depth_ : lit_; s.use();
    int tr = 0, rk = 0, tri = 0;
    for (int k = 0; k < 5; k++) {
        if (lists_[k].empty()) continue;
        const Mesh& m = k < 3 ? palm_[k] : rock_[k - 3];
        if (!depthOnly) s.set("uCut", k < 2 ? 1.0f : 0.0f);
        glBindVertexArray(m.vao); glBindBuffer(GL_ARRAY_BUFFER, stream_);
        glBufferData(GL_ARRAY_BUFFER, lists_[k].size() * sizeof(Instance), lists_[k].data(), GL_STREAM_DRAW);
        glDrawElementsInstanced(GL_TRIANGLES, m.count, GL_UNSIGNED_INT, nullptr, (GLsizei)lists_[k].size());
        (k < 3 ? tr : rk) += (int)lists_[k].size(); tri += m.count / 3 * (int)lists_[k].size();
    }
    glBindVertexArray(0);
    if (!depthOnly) { drawnTrees = tr; drawnRocks = rk; drawnTris = tri; }
}
