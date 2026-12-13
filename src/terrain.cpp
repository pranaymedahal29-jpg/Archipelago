#include "terrain.h"
#include "noise.h"
#include "parallel.h"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <random>
#include <sstream>
using glm::vec2; using glm::vec3; using glm::vec4;

static float smooth01(float a, float b, float x) { float t = glm::clamp((x - a) / (b - a), 0.0f, 1.0f); return t * t * (3 - 2 * t); }
static float rnd01(std::mt19937& r) { return (r() >> 8) * (1.0f / 16777216.0f); }   // identical on every compiler

float TerrainData::sample(float x, float z) const {
    float u = glm::clamp((x / WORLD + 0.5f) * n - 0.5f, 0.0f, n - 1.001f), v = glm::clamp((z / WORLD + 0.5f) * n - 0.5f, 0.0f, n - 1.001f);
    int i = (int)u, j = (int)v; float fu = u - i, fv = v - j;
    const float* a = &h[(size_t)j * n + i]; const float* b = a + n;
    return (a[0] * (1 - fu) + a[1] * fu) * (1 - fv) + (b[0] * (1 - fu) + b[1] * fu) * fv;
}
vec3 TerrainData::normalAt(float x, float z) const {
    float e = WORLD / n;
    return glm::normalize(vec3(sample(x - e, z) - sample(x + e, z), 2 * e, sample(x, z - e) - sample(x, z + e)));
}

// ---------------------------------------------------------------- island mask
std::vector<Island> TerrainGenerator::placeIslands(const Params& p) {
    std::mt19937 r((unsigned)p.seed * 7919u + 13u);
    std::vector<Island> out;
    float spacing = p.spacing;
    // Rejection sampling with a minimum spacing. If the points do not fit, relax the spacing slightly.
    for (int tries = 0; (int)out.size() < p.islandCount; tries++) {
        if (tries > 400) { tries = 0; out.clear(); spacing *= 0.94f; }
        float rad = p.islandSize * (0.72f + 0.56f * rnd01(r));
        float lim = std::max(50.0f, WORLD * 0.5f - rad * 1.55f);
        vec2 c((rnd01(r) * 2 - 1) * lim, (rnd01(r) * 2 - 1) * lim);
        bool ok = true;
        for (auto& i : out) ok = ok && glm::distance(i.pos, c) >= spacing;
        if (ok) out.push_back({c, rad});
    }
    return out;
}

void TerrainGenerator::procedural(const Params& p, int stage, int n, bool erode, const std::vector<Island>& isl, std::vector<float>& h) {
    h.assign((size_t)n * n, -60.0f);
    if (stage == ST_GRID) { std::fill(h.begin(), h.end(), 0.0f); return; }
    const uint32_t S = (uint32_t)p.seed * 2654435761u + 17u;
    const float beachTop = 4.5f;
    // Height = beach + mask * layered noise. Stored as [0..1] relief first, scaled to maxHeight below.
    std::vector<float> relief((size_t)n * n, 0.0f), base((size_t)n * n);
    parallelFor(n, [&](int j) {
        for (int i = 0; i < n; i++) {
            float x = ((i + 0.5f) / n - 0.5f) * WORLD, z = ((j + 0.5f) / n - 0.5f) * WORLD;
            // 1. distance to the nearest point, in island radii (1 = nominal coastline)
            float d = 1e9f, rad = 1;
            for (auto& is : isl) { float q = glm::distance(vec2(x, z), is.pos) / is.radius; if (q < d) { d = q; rad = is.radius; } }
            size_t id = (size_t)j * n + i;
            float edge = 0;
            if (stage >= ST_LARGE && d < 3.0f) {      // 2. roughen the edge with noise
                edge = p.coastNoise * (0.95f * fbm(x / 330, z / 330, 3, S + 1) + 0.20f * fbm(x / 60, z / 60, 4, S + 2));
                d += edge * smooth01(0.0f, 0.6f, d);
            }
            float t = glm::clamp(1 - d, 0.0f, 1.0f);
            float inland = (1 - d) * rad;             // rough distance inland, m
            if (d < 1) {
                float mask = std::pow(smooth01(0.0f, 0.85f, t), p.maskCurve);   // the "float curve"
                base[id] = beachTop * smooth01(0, 45, inland) * (0.35f + 0.65f * smooth01(0, 45, inland)) + 0.02f * inland * smooth01(0, 20, inland);
                float relf = mask;
                if (stage >= ST_LARGE) {
                    float wx = 70 * fbm(x / 330, z / 330, 2, S + 3), wz = 70 * fbm(x / 330, z / 330, 2, S + 4);
                    float large = 0.5f + 0.5f * fbm((x + wx) / 420, (z + wz) / 420, 3, S + 5);
                    float shape = 0.25f + 0.95f * large;
                    if (stage >= ST_RIDGED) {
                        float rg = ridged((x + wx) / 460, (z + wz) / 460, 6, S + 6);
                        shape = glm::mix(shape, shape * (0.16f + 1.75f * rg), p.ruggedness);
                        shape += 0.030f * fbm(x / 42, z / 42, 5, S + 7);          // fine detail
                    }
                    relf = mask * std::max(shape, 0.02f);
                }
                relief[id] = relf;
            } else {
                // 3. seabed: a gently flattened shelf, then a drop-off into deep water
                float out = -inland, shelf = rad * 0.42f;
                float depth = p.shelfDepth * (1 - std::exp(-out / (shelf * 0.55f)));
                depth += (58 - p.shelfDepth) * smooth01(shelf * 0.7f, shelf * 3.2f, out);
                if (stage >= ST_FULL && d < 4) depth *= 1 + 0.30f * fbm(x / 130, z / 130, 4, S + 8) * smooth01(0, 60, out);
                if (stage < ST_LARGE) depth = std::min(58.0f, out * 0.25f);
                base[id] = -depth;
            }
        }
    });
    // Scale the relief so that the highest summit is exactly maxHeight.
    auto compose = [&](const std::vector<float>& rel, const std::vector<float>& b, std::vector<float>& dst) {
        float lo = 0, hi = 4;                        // bisection: peak(scale) grows monotonically
        for (int it = 0; it < 24; it++) {
            float s = 0.5f * (lo + hi), mx = -1e9f;
            for (size_t k = 0; k < rel.size(); k++) mx = std::max(mx, b[k] + rel[k] * s * p.maxHeight);
            (mx < p.maxHeight ? lo : hi) = s;
        }
        for (size_t k = 0; k < rel.size(); k++) dst[k] = b[k] + rel[k] * lo * p.maxHeight;
    };
    compose(relief, base, h);
    if (!erode || stage < ST_FULL || p.erosion <= 0.001f) return;

    // ------------------------------------------------ 4. hydraulic erosion (droplets) on a 768 grid
    const int m = 768; const float cell = WORLD / m;
    std::vector<float> e((size_t)m * m), e0;
    auto bil = [](const std::vector<float>& a, int w, float u, float v) {
        u = glm::clamp(u, 0.0f, w - 1.001f); v = glm::clamp(v, 0.0f, w - 1.001f);
        int i = (int)u, j = (int)v; float fu = u - i, fv = v - j; const float* q = &a[(size_t)j * w + i];
        return (q[0] * (1 - fu) + q[1] * fu) * (1 - fv) + (q[w] * (1 - fu) + q[w + 1] * fu) * fv;
    };
    float ratio = (float)n / m;
    for (int j = 0; j < m; j++) for (int i = 0; i < m; i++) e[(size_t)j * m + i] = bil(h, n, (i + 0.5f) * ratio - 0.5f, (j + 0.5f) * ratio - 0.5f) / cell;
    e0 = e;
    std::vector<int> land;
    for (int k = 0; k < m * m; k++) if (e[k] * cell > 4) land.push_back(k);
    std::mt19937 r((unsigned)p.seed + 99u);
    int drops = land.empty() ? 0 : (int)(p.erosion * 260000);
    for (int q = 0; q < drops; q++) {
        int k = land[r() % land.size()];
        float px = (k % m) + rnd01(r), py = (float)(k / m) + rnd01(r), dx = 0, dy = 0, speed = 1, water = 1, sed = 0;
        for (int life = 0; life < 48; life++) {
            int i = (int)px, j = (int)py;
            if (i < 2 || j < 2 || i > m - 4 || j > m - 4) break;
            float fu = px - i, fv = py - j; float* a = &e[(size_t)j * m + i];
            float gx = (a[1] - a[0]) * (1 - fv) + (a[m + 1] - a[m]) * fv, gy = (a[m] - a[0]) * (1 - fu) + (a[m + 1] - a[1]) * fu;
            float hOld = (a[0] * (1 - fu) + a[1] * fu) * (1 - fv) + (a[m] * (1 - fu) + a[m + 1] * fu) * fv;
            if (hOld * cell < 2.0f) break;                        // reached the sea
            dx = dx * 0.08f - gx * 0.92f; dy = dy * 0.08f - gy * 0.92f;
            float len = std::sqrt(dx * dx + dy * dy); if (len < 1e-6f) break;
            dx /= len; dy /= len; px += dx; py += dy;
            float dh = bil(e, m, px, py) - hOld;
            float cap = std::max(-dh, 0.01f) * speed * water * 2.2f;
            if (sed > cap || dh > 0) {
                float dep = dh > 0 ? std::min(dh, sed) : (sed - cap) * 0.3f;
                sed -= dep;
                a[0] += dep * (1 - fu) * (1 - fv); a[1] += dep * fu * (1 - fv); a[m] += dep * (1 - fu) * fv; a[m + 1] += dep * fu * fv;
            } else {
                float er = std::min((cap - sed) * 0.18f, -dh);
                if (e0[(size_t)j * m + i] - a[0] > 9.0f / cell) er = 0;         // bedrock: valleys stay shallow enough to read
                static const float w3[3] = {0.25f, 0.5f, 0.25f};   // small brush avoids one-cell trenches
                int ci = (int)(px - dx + 0.5f), cj = (int)(py - dy + 0.5f);
                for (int v = -1; v <= 1; v++) for (int u = -1; u <= 1; u++) e[(size_t)(cj + v) * m + ci + u] -= er * w3[u + 1] * w3[v + 1];
                sed += er;
            }
            speed = std::sqrt(std::max(0.0f, speed * speed * 0.92f - dh * 2.5f)); water *= 0.985f;
        }
    }
    // Thermal erosion: slopes steeper than the angle of repose crumble, which removes needle-like peaks.
    for (int it = 0; it < 16; it++) for (int j = 1; j < m - 1; j++) for (int i = 1; i < m - 1; i++) {
        size_t k = (size_t)j * m + i; if (e[k] * cell < 3) continue;
        int low = 0; float most = 0; const int nb[4] = {1, -1, m, -m};
        for (int q : nb) if (e[k] - e[k + q] > most) { most = e[k] - e[k + q]; low = q; }
        const float talus = 0.98f; if (most > talus) { float mv = (most - talus) * 0.30f; e[k] -= mv; e[k + low] += mv; }
    }
    for (int k = 0; k < m * m; k++) { if (e0[k] * cell > 1.5f) e[k] = std::max(e[k], std::min(e0[k], 2.2f / cell)); e[k] = (e[k] - e0[k]) * cell; }
    parallelFor(n, [&](int j) {
        for (int i = 0; i < n; i++) {
            size_t k = (size_t)j * n + i;
            float d = bil(e, m, (i + 0.5f) / ratio - 0.5f, (j + 0.5f) / ratio - 0.5f);
            h[k] += d * smooth01(0.0f, 8.0f, h[k]);               // leave the beach intact
        }
    });
    float mx = *std::max_element(h.begin(), h.end());             // erosion lowers summits: restore maxHeight
    float k = mx > 10 ? (p.maxHeight - 5) / (mx - 5) : 1;
    for (auto& v : h) if (v > 5) v = 5 + (v - 5) * k;
}

// ---------------------------------------------------------------- derived data
void TerrainGenerator::computeNormals(TerrainData& d, int x0, int z0, int x1, int z1) {
    const int n = d.n; const float inv = n / (2 * WORLD);
    x0 = std::max(x0, 0); z0 = std::max(z0, 0); x1 = std::min(x1, n - 1); z1 = std::min(z1, n - 1);
    for (int j = z0; j <= z1; j++) for (int i = x0; i <= x1; i++) {
        auto H = [&](int a, int b) { return d.h[(size_t)glm::clamp(b, 0, n - 1) * n + glm::clamp(a, 0, n - 1)]; };
        vec3 nn = glm::normalize(vec3((H(i - 1, j) - H(i + 1, j)) * inv, 1, (H(i, j - 1) - H(i, j + 1)) * inv));
        vec4& o = d.nrm[(size_t)j * n + i]; o.x = nn.x; o.y = nn.z;
    }
}

// Exact Euclidean distance transform (Felzenszwalb & Huttenlocher), run on land and on water.
static void edt1d(const float* f, float* d, int n, int* v, float* z) {
    int k = 0; v[0] = 0; z[0] = -1e20f; z[1] = 1e20f;
    for (int q = 1; q < n; q++) {
        float s;
        do { int r = v[k]; s = ((f[q] + (float)q * q) - (f[r] + (float)r * r)) / (2.0f * q - 2.0f * r); } while (s <= z[k] && --k >= 0);
        k++; v[k] = q; z[k] = s; z[k + 1] = 1e20f;
    }
    k = 0;
    for (int q = 0; q < n; q++) { while (z[k + 1] < q) k++; float a = (float)(q - v[k]); d[q] = a * a + f[v[k]]; }
}
void TerrainGenerator::distanceToShore(const TerrainData& t, float sea, std::vector<float>& out, int& res) {
    const int m = res = 768; const float cell = WORLD / m;
    std::vector<float> g[2]; g[0].resize((size_t)m * m); g[1].resize((size_t)m * m); out.resize((size_t)m * m);
    for (int j = 0; j < m; j++) for (int i = 0; i < m; i++) {
        bool land = t.sample((i + 0.5f) * cell - WORLD / 2, (j + 0.5f) * cell - WORLD / 2) > sea;
        g[0][(size_t)j * m + i] = land ? 0 : 1e8f; g[1][(size_t)j * m + i] = land ? 1e8f : 0;
    }
    for (auto& a : g) {
        parallelFor(m, [&](int i) {
            std::vector<float> f(m), d(m), z(m + 1); std::vector<int> v(m);
            for (int j = 0; j < m; j++) f[j] = a[(size_t)j * m + i];
            edt1d(f.data(), d.data(), m, v.data(), z.data());
            for (int j = 0; j < m; j++) a[(size_t)j * m + i] = d[j];
        });
        parallelFor(m, [&](int j) {
            std::vector<float> d(m), z(m + 1); std::vector<int> v(m);
            edt1d(&a[(size_t)j * m], d.data(), m, v.data(), z.data());
            std::memcpy(&a[(size_t)j * m], d.data(), m * sizeof(float));
        });
    }
    for (size_t k = 0; k < out.size(); k++) out[k] = glm::clamp((std::sqrt(g[0][k]) - std::sqrt(g[1][k])) * cell, -1500.0f, 1500.0f);
}

// ---------------------------------------------------------------- scattering (7.4)
static void scatter(TerrainData& d, const Params& p) {
    const int T = 30; const float cell = 5.0f; const int N = (int)(WORLD / cell), per = N / T;
    const float treeCos = std::cos(glm::radians(p.treeMaxSlope));
    const uint32_t S = (uint32_t)p.seed * 31337u + 5u;
    std::vector<std::vector<Instance>> tr(T * T), rk(T * T);
    parallelFor(T * T, [&](int t) {
        int tx = t % T, tz = t / T;
        for (int j = tz * per; j < (tz + 1) * per; j++) for (int i = tx * per; i < (tx + 1) * per; i++) {
            float x = (i + hash01(i, j, S)) * cell - WORLD / 2, z = (j + hash01(i, j, S + 1)) * cell - WORLD / 2;
            float y = d.sample(x, z), a = y - p.seaLevel;
            if (a < -2.5f) continue;
            vec3 nn = d.normalAt(x, z);
            float u = hash01(i, j, S + 2);
            Instance in{{x, y, z}, glm::mix(p.scaleMin, std::max(p.scaleMin, p.scaleMax), hash01(i, j, S + 3)), hash01(i, j, S + 4) * 6.28318f, hash01(i, j, S + 5), nn.x, nn.z};
            // Trees: above treeMinHeight and on slopes below treeMaxSlope, with natural clearings.
            if (a > p.treeMinHeight && nn.y > treeCos) {
                float grove = 0.5f + 0.5f * fbm(x / 90, z / 90, 3, S + 6);
                float prob = p.treeDensity * 1.25f * smooth01(0.30f, 0.62f, grove + 0.1f * p.treeDensity) * (1 - 0.45f * smooth01(0.55f, 1.0f, a / p.maxHeight));
                if (u < prob) { tr[t].push_back(in); continue; }
            }
            // Rocks: on steep slopes and along the shoreline.
            float steep = smooth01(0.84f, 0.70f, nn.y), shore = smooth01(-2.5f, -0.8f, a) * smooth01(2.2f, 0.8f, a);
            float cluster = smooth01(0.50f, 0.72f, 0.5f + 0.5f * fbm(x / 45, z / 45, 2, S + 7));
            if (hash01(i, j, S + 8) < p.rockDensity * (0.30f * steep + 0.34f * shore * cluster)) rk[t].push_back(in);
        }
    });
    d.trees.clear(); d.rocks.clear(); d.tiles.clear();
    const int F = 512; std::vector<float> cover((size_t)F * F, 0.0f);
    for (int t = 0; t < T * T; t++) {
        if (tr[t].empty() && rk[t].empty()) continue;
        ScatterTile s; s.lo = vec3(1e9f); s.hi = vec3(-1e9f);
        s.first[0] = (int)d.trees.size(); s.count[0] = (int)tr[t].size(); s.first[1] = (int)d.rocks.size(); s.count[1] = (int)rk[t].size();
        for (auto& i : tr[t]) { s.lo = glm::min(s.lo, i.pos); s.hi = glm::max(s.hi, i.pos); d.trees.push_back(i); }
        for (auto& i : rk[t]) { s.lo = glm::min(s.lo, i.pos); s.hi = glm::max(s.hi, i.pos); d.rocks.push_back(i); }
        s.lo -= vec3(6, 3, 6); s.hi += vec3(6, 15, 6);
        d.tiles.push_back(s);
    }
    for (auto& i : d.trees) {
        int x = (int)((i.pos.x / WORLD + 0.5f) * F), z = (int)((i.pos.z / WORLD + 0.5f) * F);
        for (int v = -1; v <= 1; v++) for (int u = -1; u <= 1; u++)
            cover[(size_t)glm::clamp(z + v, 0, F - 1) * F + glm::clamp(x + u, 0, F - 1)] += (u ? 0.5f : 1.0f) * (v ? 0.5f : 1.0f) * 0.26f;
    }
    for (size_t k = 0; k < cover.size(); k++) d.forest[k] = (unsigned char)(255 * glm::clamp(cover[k], 0.0f, 1.0f));
}

std::shared_ptr<TerrainData> TerrainGenerator::generate(const Params& p, int stage, const Sculpt& sculpt, int n, bool preview) {
    auto t0 = std::chrono::steady_clock::now();
    auto d = std::make_shared<TerrainData>();
    d->n = n; d->preview = preview; d->islands = placeIslands(p);
    // The noise and erosion only depend on these values; sea level, scattering and sculpting reuse the cached result.
    std::ostringstream key;
    key << n << ' ' << preview << ' ' << std::min(stage, (int)ST_FULL) << ' ' << p.seed << ' ' << p.islandCount << ' ' << p.spacing << ' ' << p.islandSize << ' '
        << p.maxHeight << ' ' << p.ruggedness << ' ' << p.coastNoise << ' ' << p.maskCurve << ' ' << p.shelfDepth << ' ' << p.erosion;
    if (key.str() != cacheKey_) { procedural(p, stage, n, !preview, d->islands, cache_); cacheKey_ = key.str(); }
    d->h = cache_;
    if (stage >= ST_FULL && !sculpt.empty()) {
        float r = (float)TERRAIN_RES / n;
        for (int j = 0; j < n; j++) for (int i = 0; i < n; i++)
            d->h[(size_t)j * n + i] += sculpt[(size_t)std::min(int((j + 0.5f) * r), TERRAIN_RES - 1) * TERRAIN_RES + std::min(int((i + 0.5f) * r), TERRAIN_RES - 1)];
    }
    d->nrm.assign((size_t)n * n, vec4(0, 0, 1, 1500));
    int bands = 32;
    parallelFor(bands, [&](int b) { computeNormals(*d, 0, b * n / bands, n - 1, (b + 1) * n / bands - 1); });

    // Ambient occlusion: how far a point lies below its blurred surroundings.
    const int m = 384; std::vector<float> blur((size_t)m * m), tmp((size_t)m * m);
    for (int j = 0; j < m; j++) for (int i = 0; i < m; i++) blur[(size_t)j * m + i] = std::max(d->sample((i + 0.5f) * WORLD / m - WORLD / 2, (j + 0.5f) * WORLD / m - WORLD / 2), p.seaLevel - 2);
    for (int pass = 0; pass < 4; pass++) {
        const int R = 3;
        for (int j = 0; j < m; j++) for (int i = 0; i < m; i++) {
            float s = 0; for (int k = -R; k <= R; k++) s += pass & 1 ? blur[(size_t)glm::clamp(j + k, 0, m - 1) * m + i] : blur[(size_t)j * m + glm::clamp(i + k, 0, m - 1)];
            tmp[(size_t)j * m + i] = s / (2 * R + 1);
        }
        std::swap(blur, tmp);
    }
    std::vector<float> dist; int dr = 1;
    distanceToShore(*d, p.seaLevel, dist, dr);
    auto bil = [](const std::vector<float>& a, int w, float u, float v) {
        u = glm::clamp(u * w - 0.5f, 0.0f, w - 1.001f); v = glm::clamp(v * w - 0.5f, 0.0f, w - 1.001f);
        int i = (int)u, j = (int)v; float fu = u - i, fv = v - j; const float* q = &a[(size_t)j * w + i];
        return (q[0] * (1 - fu) + q[1] * fu) * (1 - fv) + (q[w] * (1 - fu) + q[w + 1] * fu) * fv;
    };
    parallelFor(n, [&](int j) {
        for (int i = 0; i < n; i++) {
            size_t k = (size_t)j * n + i; float u = (i + 0.5f) / n, v = (j + 0.5f) / n;
            d->nrm[k].z = glm::clamp(1 - 0.045f * std::max(0.0f, bil(blur, m, u, v) - d->h[k]), 0.35f, 1.0f);
            d->nrm[k].w = bil(dist, dr, u, v);
        }
    });
    d->forest.assign(512 * 512, 0);
    if (!preview && stage >= ST_FULL) scatter(*d, p);
    d->genMs = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - t0).count();
    return d;
}

// ---------------------------------------------------------------- GPU side
static constexpr int CH = 24, QUADS = 64;       // 24 x 24 chunks of 64 x 64 quads = 1536 x 1536 quads

Terrain::Terrain() : sculpt_((size_t)TERRAIN_RES * TERRAIN_RES, 0.0f) { th_ = std::thread([this] { worker(); }); }
Terrain::~Terrain() {
    { std::lock_guard<std::mutex> l(m_); quit_ = true; } cv_.notify_all(); th_.join();
}

void Terrain::initGL() {
    float deep = -60; vec4 up(0, 0, 1, 1500); unsigned char zero = 0;
    for (int i = 0; i < 2; i++) {
        tH_[i].create2D(1, 1, GL_R32F, GL_RED, GL_FLOAT, &deep, GL_LINEAR, GL_LINEAR, GL_CLAMP_TO_EDGE);
        tN_[i].create2D(1, 1, GL_RGBA16F, GL_RGBA, GL_FLOAT, &up, GL_LINEAR_MIPMAP_LINEAR, GL_LINEAR, GL_CLAMP_TO_EDGE);
    }
    tForest_.create2D(1, 1, GL_R8, GL_RED, GL_UNSIGNED_BYTE, &zero, GL_LINEAR, GL_LINEAR, GL_CLAMP_TO_EDGE);
    // One shared chunk: grid vertices plus a skirt that hides cracks between levels of detail.
    std::vector<vec3> v;
    for (int j = 0; j <= QUADS; j++) for (int i = 0; i <= QUADS; i++) v.push_back({i, j, 0});
    int skirt = (int)v.size();
    for (int s = 0; s < 4; s++) for (int i = 0; i <= QUADS; i++)
        v.push_back(s == 0 ? vec3(i, 0, 1) : s == 1 ? vec3(i, QUADS, 1) : s == 2 ? vec3(0, i, 1) : vec3(QUADS, i, 1));
    glGenBuffers(1, &vbo_); glGenBuffers(1, &inst_); glGenVertexArrays(5, vao_); glGenBuffers(5, ibo_);
    glBindBuffer(GL_ARRAY_BUFFER, vbo_); glBufferData(GL_ARRAY_BUFFER, v.size() * sizeof(vec3), v.data(), GL_STATIC_DRAW);
    auto at = [](int i, int j) { return j * (QUADS + 1) + i; };
    for (int L = 0; L < 5; L++) {
        int st = 1 << L; std::vector<unsigned> id;
        for (int j = 0; j < QUADS; j += st) for (int i = 0; i < QUADS; i += st) {
            unsigned a = at(i, j), b = at(i + st, j), c = at(i, j + st), d = at(i + st, j + st);
            id.insert(id.end(), {a, c, b, b, c, d});
        }
        for (int s = 0; s < 4; s++) for (int i = 0; i < QUADS; i += st) {
            unsigned a = s == 0 ? at(i, 0) : s == 1 ? at(i, QUADS) : s == 2 ? at(0, i) : at(QUADS, i);
            unsigned b = s == 0 ? at(i + st, 0) : s == 1 ? at(i + st, QUADS) : s == 2 ? at(0, i + st) : at(QUADS, i + st);
            unsigned c = skirt + s * (QUADS + 1) + i, d = c + st;
            if (s == 0 || s == 3) id.insert(id.end(), {a, b, c, b, d, c}); else id.insert(id.end(), {a, c, b, b, c, d});
        }
        idx_[L] = (int)id.size();
        glBindVertexArray(vao_[L]);
        glBindBuffer(GL_ARRAY_BUFFER, vbo_); glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(vec3), nullptr);
        glEnableVertexAttribArray(1); glVertexAttribDivisor(1, 1);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ibo_[L]); glBufferData(GL_ELEMENT_ARRAY_BUFFER, id.size() * 4, id.data(), GL_STATIC_DRAW);
    }
    glBindVertexArray(0);
    bounds_.assign(CH * CH, vec2(-60, -60));
}

void Terrain::updateChunkBounds(int x0, int z0, int x1, int z1) {
    int n = data->n, q = n / CH;
    for (int cz = std::max(0, z0 / q - 1); cz <= std::min(CH - 1, z1 / q + 1); cz++) for (int cx = std::max(0, x0 / q - 1); cx <= std::min(CH - 1, x1 / q + 1); cx++) {
        vec2 b(1e9f, -1e9f);
        for (int j = std::max(0, cz * q - 1); j <= std::min(n - 1, (cz + 1) * q); j++) for (int i = std::max(0, cx * q - 1); i <= std::min(n - 1, (cx + 1) * q); i++) {
            float h = data->h[(size_t)j * n + i]; b.x = std::min(b.x, h); b.y = std::max(b.y, h);
        }
        bounds_[cz * CH + cx] = b;
    }
}

void Terrain::upload(std::shared_ptr<TerrainData> d, bool morph) {
    auto old = bounds_; bool had = (bool)data;
    data = d; cur_ ^= 1;
    tH_[cur_].create2D(d->n, d->n, GL_R32F, GL_RED, GL_FLOAT, d->h.data(), GL_LINEAR, GL_LINEAR, GL_CLAMP_TO_EDGE);
    tN_[cur_].create2D(d->n, d->n, GL_RGBA16F, GL_RGBA, GL_FLOAT, d->nrm.data(), GL_LINEAR_MIPMAP_LINEAR, GL_LINEAR, GL_CLAMP_TO_EDGE);
    glutil::enableAnisotropy(tN_[cur_], 4);
    tForest_.create2D(512, 512, GL_R8, GL_RED, GL_UNSIGNED_BYTE, d->forest.data(), GL_LINEAR, GL_LINEAR, GL_CLAMP_TO_EDGE);
    updateChunkBounds(0, 0, d->n - 1, d->n - 1);
    blend = morph && had ? 0.0f : 1.0f;
    if (blend < 1) for (size_t i = 0; i < bounds_.size(); i++) bounds_[i] = vec2(std::min(old[i].x, bounds_[i].x), std::max(old[i].y, bounds_[i].y));
}

void Terrain::bind() const {
    tH_[cur_].bind(TU_HEIGHT); tN_[cur_].bind(TU_NORMAL); tH_[cur_ ^ 1].bind(TU_HEIGHT_PREV); tN_[cur_ ^ 1].bind(TU_NORMAL_PREV); tForest_.bind(TU_FOREST);
}

void Terrain::request(const Params& p, int stage, bool preview) {
    { std::lock_guard<std::mutex> l(m_); job_ = {p, stage, preview, sculpt_, sculptVersion}; hasJob_ = true; busy_ = true; result_.reset(); }
    cv_.notify_all();
}
std::shared_ptr<TerrainData> Terrain::generateNow(const Params& p, int stage) {
    request(p, stage, false);
    while (true) {
        { std::lock_guard<std::mutex> l(m_); if (result_) { upload(result_, false); result_.reset(); return data; } }
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
}
void Terrain::worker() {
    while (true) {
        Job j;
        { std::unique_lock<std::mutex> l(m_); cv_.wait(l, [&] { return quit_ || hasJob_; }); if (quit_) return; j = std::move(job_); hasJob_ = false; }
        auto r = gen_.generate(j.p, j.stage, j.sculpt, j.preview ? 384 : TERRAIN_RES, j.preview);
        r->version = j.version;
        std::lock_guard<std::mutex> l(m_);
        if (!hasJob_) { result_ = r; busy_ = false; }              // otherwise a newer request supersedes this one
    }
}
bool Terrain::poll(bool morph) {
    std::shared_ptr<TerrainData> r;
    { std::lock_guard<std::mutex> l(m_); r = std::move(result_); result_.reset(); }
    if (!r || r->version != sculptVersion) return false;           // stale: the user sculpted meanwhile
    upload(r, morph && !r->preview);
    return true;
}

void Terrain::draw(const glm::mat4& vp, vec3 eye, float lodBias, bool lodColors, const Shader& s) {
    vec4 pl[6]; glm::mat4 t = glm::transpose(vp);
    pl[0] = t[3] + t[0]; pl[1] = t[3] - t[0]; pl[2] = t[3] + t[1]; pl[3] = t[3] - t[1]; pl[4] = t[3] + t[2]; pl[5] = t[3] - t[2];
    std::vector<vec2> lists[5]; const float size = WORLD / CH;
    for (int z = 0; z < CH; z++) for (int x = 0; x < CH; x++) {
        vec2 b = bounds_[z * CH + x];
        vec3 lo(x * size - WORLD / 2, b.x - 3, z * size - WORLD / 2), hi(lo.x + size, b.y + 1, lo.z + size);
        bool vis = true;
        for (auto& q : pl) if (q.x * (q.x > 0 ? hi.x : lo.x) + q.y * (q.y > 0 ? hi.y : lo.y) + q.z * (q.z > 0 ? hi.z : lo.z) + q.w < 0) { vis = false; break; }
        if (!vis) continue;
        float dist = glm::length(glm::max(glm::max(lo - eye, eye - hi), vec3(0)));
        int L = glm::clamp((int)std::floor(std::log2(std::max(dist, 1.0f) / 420.0f) + 1 + lodBias), 0, 4);
        lists[L].push_back({x, z});
    }
    drawnChunks = drawnTris = 0;
    for (int L = 0; L < 5; L++) {
        if (lists[L].empty()) continue;
        if (lodColors) s.set("uLod", (float)L);
        glBindVertexArray(vao_[L]); glBindBuffer(GL_ARRAY_BUFFER, inst_);
        glBufferData(GL_ARRAY_BUFFER, lists[L].size() * sizeof(vec2), lists[L].data(), GL_STREAM_DRAW);
        glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(vec2), nullptr);
        glDrawElementsInstanced(GL_TRIANGLES, idx_[L], GL_UNSIGNED_INT, nullptr, (GLsizei)lists[L].size());
        drawnChunks += (int)lists[L].size(); drawnTris += idx_[L] / 3 * (int)lists[L].size();
    }
    glBindVertexArray(0);
}

// ---------------------------------------------------------------- interaction
bool Terrain::raycast(vec3 o, vec3 d, float maxT, vec3& hit) const {
    if (!data) return false;
    float t = 0, prev = 0;
    while (t < maxT) {
        vec3 p = o + d * t; float g = p.y - height(p.x, p.z);
        if (std::fabs(p.x) > WORLD / 2 || std::fabs(p.z) > WORLD / 2) { if (p.y < -60) return false; prev = t; t += 10; continue; }
        if (g < 0) {
            for (int i = 0; i < 20; i++) { float m = 0.5f * (prev + t); vec3 q = o + d * m; (q.y < height(q.x, q.z) ? t : prev) = m; }
            hit = o + d * t; return true;
        }
        prev = t; t += glm::clamp(g * 0.4f, 0.3f, 25.0f);
    }
    return false;
}

void Terrain::sculptAt(vec2 c, float radius, float strength, int mode, float flattenTo) {
    if (!data || data->preview) return;
    const int n = data->n; const float cell = WORLD / n;
    int x0 = std::max(1, int((c.x - radius + WORLD / 2) / cell)), x1 = std::min(n - 2, int((c.x + radius + WORLD / 2) / cell) + 1);
    int z0 = std::max(1, int((c.y - radius + WORLD / 2) / cell)), z1 = std::min(n - 2, int((c.y + radius + WORLD / 2) / cell) + 1);
    if (x0 > x1 || z0 > z1) return;
    std::vector<float> old;
    if (mode == 2) old = data->h;
    for (int j = z0; j <= z1; j++) for (int i = x0; i <= x1; i++) {
        vec2 p((i + 0.5f) * cell - WORLD / 2, (j + 0.5f) * cell - WORLD / 2);
        float w = glm::clamp(1 - glm::distance(p, c) / radius, 0.0f, 1.0f); w = w * w * (3 - 2 * w);
        size_t k = (size_t)j * n + i; float& h = data->h[k]; float dh = 0;
        if (mode == 0) dh = strength * w;
        else if (mode == 1) dh = -strength * w;
        else if (mode == 2) {
            float a = 0; int cnt = 0;
            for (int v = -3; v <= 3; v++) for (int u = -3; u <= 3; u++) { a += old[(size_t)glm::clamp(j + v, 0, n - 1) * n + glm::clamp(i + u, 0, n - 1)]; cnt++; }
            dh = (a / cnt - h) * glm::clamp(strength * 0.25f, 0.0f, 1.0f) * w;
        } else dh = (flattenTo - h) * glm::clamp(strength * 0.08f, 0.0f, 1.0f) * w;
        dh = glm::clamp(h + dh, -58.0f, 300.0f) - h;
        h += dh; sculpt_[k] += dh;
    }
    sculptVersion++;
    TerrainGenerator::computeNormals(*data, x0 - 1, z0 - 1, x1 + 1, z1 + 1);
    for (auto* v : {&data->trees, &data->rocks}) for (auto& t : *v)          // scattered objects follow the ground
        if (glm::distance(vec2(t.pos.x, t.pos.z), c) < radius + 2) t.pos.y = data->sample(t.pos.x, t.pos.z);
    int w = x1 - x0 + 1, hh = z1 - z0 + 1;
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1); glPixelStorei(GL_UNPACK_ROW_LENGTH, n);
    tH_[cur_].bind(TU_A); glTexSubImage2D(GL_TEXTURE_2D, 0, x0, z0, w, hh, GL_RED, GL_FLOAT, &data->h[(size_t)z0 * n + x0]);
    tN_[cur_].bind(TU_A); glTexSubImage2D(GL_TEXTURE_2D, 0, x0, z0, w, hh, GL_RGBA, GL_FLOAT, &data->nrm[(size_t)z0 * n + x0]);
    glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
    glGenerateMipmap(GL_TEXTURE_2D);
    updateChunkBounds(x0, z0, x1, z1);
    blend = 1;
}
void Terrain::clearSculpt() { std::fill(sculpt_.begin(), sculpt_.end(), 0.0f); sculptVersion++; }
bool Terrain::hasSculpt() const { return std::any_of(sculpt_.begin(), sculpt_.end(), [](float f) { return f != 0.0f; }); }
bool Terrain::saveSculpt(const std::string& path) const {
    std::ofstream f(std::filesystem::u8path(path), std::ios::binary);
    f.write((const char*)sculpt_.data(), sculpt_.size() * sizeof(float)); return (bool)f;
}
bool Terrain::loadSculpt(const std::string& path) {
    std::ifstream f(std::filesystem::u8path(path), std::ios::binary); std::vector<float> t(sculpt_.size());
    if (!f.read((char*)t.data(), t.size() * sizeof(float))) return false;
    for (float v : t) if (!(v > -1000 && v < 1000)) return false;             // reject damaged files
    sculpt_ = t; sculptVersion++; return true;
}
