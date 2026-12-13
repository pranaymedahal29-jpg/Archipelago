// Automated checks: every claim the README makes about the algorithms is verified here.
//   Archipelago --selftest
#include "app.h"
#include "noise.h"
#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdio>
#include <cstring>
#include <filesystem>
using glm::vec2; using glm::vec3; using glm::vec4;

static int fails, total;
static void check(bool ok, const char* name, const std::string& info = "") { total++; if (!ok) fails++; printf("[%s] %s%s%s\n", ok ? "PASS" : "FAIL", name, info.empty() ? "" : ": ", info.c_str()); fflush(stdout); }
static std::string fmt(const char* f, double a = 0, double b = 0, double c = 0) { char t[200]; std::snprintf(t, sizeof t, f, a, b, c); return t; }

static bool invalidFloat(float v) { uint32_t u; std::memcpy(&u, &v, 4); return (u & 0x7F800000u) == 0x7F800000u || v < -1e-3f || v > 1e5f; }   // bit test: works with fast math

static int landMasses(const TerrainData& d, float sea, int minCells) {
    const int m = 300; std::vector<int> s((size_t)m * m); for (int j = 0; j < m; j++) for (int i = 0; i < m; i++) s[(size_t)j * m + i] = d.sample((i + 0.5f) * WORLD / m - WORLD / 2, (j + 0.5f) * WORLD / m - WORLD / 2) > sea;
    int n = 0; std::vector<int> st; for (int k = 0; k < m * m; k++) if (s[k] == 1) { int c = 0; st.push_back(k); s[k] = 2; while (!st.empty()) { int q = st.back(); st.pop_back(); c++; int x = q % m, y = q / m; auto go = [&](int a, int b) { if (a >= 0 && b >= 0 && a < m && b < m && s[(size_t)b * m + a] == 1) { s[(size_t)b * m + a] = 2; st.push_back(b * m + a); } }; go(x - 1, y); go(x + 1, y); go(x, y - 1); go(x, y + 1); } if (c >= minCells) n++; }
    return n;
}

int App::selfTest() {
    fails = total = 0; auto& T = r.terrain; float sea = 0;
    int bad = Shader::reloadAll(); check(bad == 0, "All shaders compile", std::to_string(Shader::all.size()) + " programs " + Shader::lastError);

    // ---- terrain
    auto d = T.generateNow(p, ST_FINAL); check(d->n == 1536 && (int)d->islands.size() == p.islandCount, "Terrain has 1536 x 1536 samples and the requested island count");
    float mx = *std::max_element(d->h.begin(), d->h.end()); check(std::fabs(mx - p.maxHeight) < 0.5f, "Highest summit equals the max height slider", fmt("%.2f m, wanted %.0f m", mx, p.maxHeight));
    { float m = 1e9f; for (size_t i = 0; i < d->islands.size(); i++) for (size_t k = 0; k < i; k++) m = std::min(m, glm::distance(d->islands[i].pos, d->islands[k].pos)); check(m >= p.spacing * 0.8f, "Islands keep their minimum spacing", fmt("%.0f m", m)); }
    { TerrainGenerator g; auto e = g.generate(p, ST_FINAL, {}, 1536, false); check(e->h == d->h && e->trees.size() == d->trees.size(), "The same seed gives the same world"); }
    { TerrainGenerator g; int okN = 0, n = 0; std::string info; for (int seed = 1; seed <= 24; seed++) for (int c = 3; c <= 5; c++) { Params q = p; q.seed = seed * 37; q.islandCount = c; auto e = g.generate(q, ST_FINAL, {}, 384, true); int l = landMasses(*e, 0, 250); n++; if (l >= 3) okN++; else info += " " + std::to_string(q.seed) + "/" + std::to_string(c) + "=" + std::to_string(l); } check(okN == n, "Every seed reads as an archipelago (3 or more separate islands)", std::to_string(okN) + " of " + std::to_string(n) + info); }
    { std::vector<float> dist; int m; TerrainGenerator::distanceToShore(*d, sea, dist, m); const float cell = WORLD / m; std::vector<char> land((size_t)m * m); for (int j = 0; j < m; j++) for (int i = 0; i < m; i++) land[(size_t)j * m + i] = d->sample((i + 0.5f) * cell - WORLD / 2, (j + 0.5f) * cell - WORLD / 2) > sea;
      float err = 0; for (int t = 0; t < 60; t++) { int x = hash2(t, 1, 3) % m, y = hash2(t, 2, 3) % m; bool me = land[(size_t)y * m + x]; float b = 1e18f; for (int j = 0; j < m; j++) for (int i = 0; i < m; i++) if ((bool)land[(size_t)j * m + i] != me) b = std::min(b, float((i - x) * (i - x) + (j - y) * (j - y))); float e = std::min(std::sqrt(b) * cell, 1500.0f) * (me ? -1.0f : 1.0f); err = std::max(err, std::fabs(e - dist[(size_t)y * m + x])); } check(err < 0.1f, "Shore distance field matches a brute-force search", fmt("largest error %.4f m", err)); }

    // ---- scattering rules of 7.4
    { float lo = 1e9f, st = 0, s0 = 9, s1 = 0; for (auto& t : d->trees) { lo = std::min(lo, t.pos.y - sea); st = std::max(st, glm::degrees(std::acos(d->normalAt(t.pos.x, t.pos.z).y))); s0 = std::min(s0, t.scale); s1 = std::max(s1, t.scale); }
      check(!d->trees.empty() && lo > p.treeMinHeight - 1e-3f && st < p.treeMaxSlope + 0.01f, "Trees stand above 3 m and on slopes under 35 degrees", fmt("%.0f trees, lowest %.2f m, steepest %.1f deg", (double)d->trees.size(), lo, st)); check(s0 >= 0.8f && s1 <= 1.2f, "Instance scale stays within 0.8 to 1.2", fmt("%.3f to %.3f", s0, s1));
      size_t okR = 0; for (auto& t : d->rocks) { float a = t.pos.y - sea; if ((a > -2.6f && a < 2.3f) || d->normalAt(t.pos.x, t.pos.z).y < 0.842f) okR++; } check(!d->rocks.empty() && okR == d->rocks.size(), "Rocks lie on steep slopes or the shoreline", fmt("%.0f rocks", (double)d->rocks.size())); }

    // ---- FFT against a direct evaluation of the Fourier sum
    p.foam = 0.5f; r.ocean.update(p, 12.5f, 0.03f, false);
    { const int N = OCEAN_N; std::vector<float> px((size_t)N * N * 3 * 4); r.ocean.disp().bind(TU_A); glPixelStorei(GL_PACK_ALIGNMENT, 1); glGetTexImage(GL_TEXTURE_2D_ARRAY, 0, GL_RGBA, GL_FLOAT, px.data()); float worst = 0, peak = 0; vec3 L = r.ocean.lengths();
      for (int c = 0; c < 3; c++) for (int s = 0; s < 5; s++) { int X = hash2(s, c, 1) % N, Y = hash2(s, c, 2) % N; double h = 0, dx = 0;
          for (int j = 0; j < N; j++) for (int i = 0; i < N; i++) { vec4 q = r.ocean.h0()[(size_t)j * N * 3 + c * N + i]; if (q == vec4(0)) continue; double kx = (i < N / 2 ? i : i - N) * 6.283185307 / L[c], kz = (j < N / 2 ? j : j - N) * 6.283185307 / L[c], k = std::sqrt(kx * kx + kz * kz), w = std::sqrt(9.81 * k) * 12.5; std::complex<double> H = std::complex<double>(q.x, q.y) * std::polar(1.0, w) + std::complex<double>(q.z, q.w) * std::polar(1.0, -w), e = std::polar(1.0, 6.283185307 * (double(i) * X + double(j) * Y) / N); h += (H * e).real(); dx += (std::complex<double>(0, kx / k) * H * e).real(); }
          float* q = &px[(((size_t)c * N + Y) * N + X) * 4]; worst = std::max({worst, (float)std::fabs(q[1] - h), (float)std::fabs(q[0] - dx * p.choppiness)}); peak = std::max(peak, std::fabs(q[1])); }
      check(worst < 0.01f && peak > 0.01f, "GPU FFT matches the direct Fourier sum", fmt("largest error %.5f m on waves up to %.2f m", worst, peak));
      double var = 0; float lo = 9, hi = -9; for (int c = 0; c < 3; c++) { double v = 0; for (int k = 0; k < N * N; k++) { float y = px[((size_t)c * N * N + k) * 4 + 1]; v += y * y; lo = std::min(lo, y); hi = std::max(hi, y); } var += v / (N * N); }
      float hs = 4 * (float)std::sqrt(var), want = r.ocean.expectedHs(p); check(std::fabs(hs - want) < want * 0.45f, "Significant wave height follows the wind", fmt("measured %.2f m, theory %.2f m", hs, want)); }
    { p.oceanTechnique = 1; r.ocean.update(p, 3, 0.03f, false); r.ocean.finishReadback(); float m = 0; for (int i = 0; i < 400; i++) m = std::max(m, std::fabs(r.ocean.heightAt({i * 7.3f, i * 3.1f}))); check(m > 0.1f && m < 6, "Gerstner alternative produces waves", fmt("highest %.2f m", m)); p.oceanTechnique = 0; }

    // ---- sky: shader against the C++ version
    { r.sky.update(p); std::vector<float> px(256 * 128 * 4); r.sky.lut().bind(); glReadPixels(0, 0, 256, 128, GL_RGBA, GL_FLOAT, px.data()); float worst = 0; for (int t = 0; t < 40; t++) { int X = hash2(t, 5, 1) % 256, Y = hash2(t, 6, 1) % 128; float az = (X + 0.5f) / 256 * 6.2831853f, y = (float)Y / 127; y *= y; vec3 c = Sky::radiance({std::cos(az) * std::sqrt(1 - y * y), y, std::sin(az) * std::sqrt(1 - y * y)}, r.sky.state.sunDir); for (int k = 0; k < 3; k++) worst = std::max(worst, std::fabs(c[k] - px[((size_t)Y * 256 + X) * 4 + k]) / std::max(c[k], 0.02f)); } check(worst < 0.03f, "Nishita sky shader matches the C++ reference", fmt("largest difference %.2f %%", worst * 100)); }
    { vec3 hi = Sky::transmittance(Sky::direction(60, 0)), lo = Sky::transmittance(Sky::direction(3, 0)); check(lo.b / lo.r < 0.4f * hi.b / hi.r, "Low sun is redder than high sun", fmt("blue/red %.2f against %.2f", lo.b / lo.r, hi.b / hi.r)); }

    // ---- boat
    presetCamera(false); warmup(1.5f); r.boat.reset(cam.pos + cam.forward() * 300.0f, T, sea); { float depth = sea - T.height(r.boat.pos.x, r.boat.pos.z); check(depth > 3.5f, "Boat starts in deep water", fmt("%.1f m", depth)); }
    { float worst = 0, land = 9; vec3 s0 = r.boat.pos; for (int i = 0; i < 1500; i++) { time += 1 / 30.0f; r.ocean.update(p, time, 1 / 30.0f, false); r.ocean.finishReadback(); r.boat.update(1 / 30.0f, 1, i % 400 > 330 ? 0.6f : 0, r.ocean, T, sea); if (i > 60) worst = std::max(worst, std::fabs(r.boat.pos.y - Boat::waveAt({r.boat.pos.x, r.boat.pos.z}, r.ocean, T, sea))); land = std::min(land, sea - T.height(r.boat.pos.x, r.boat.pos.z)); if (i == 200) check(glm::distance(s0, r.boat.pos) > 25, "Boat accelerates", fmt("%.0f m after 6.7 s", glm::distance(s0, r.boat.pos))); }
      check(worst < 0.9f, "Boat floats on the waves", fmt("largest gap %.2f m", worst)); 
      vec2 c = d->islands[0].pos; for (auto& q : d->islands) if (glm::distance(q.pos, vec2(r.boat.pos.x, r.boat.pos.z)) < glm::distance(c, vec2(r.boat.pos.x, r.boat.pos.z))) c = q.pos;
      r.boat.heading = std::atan2(c.y - r.boat.pos.z, c.x - r.boat.pos.x); bool hit = false; land = 99;
      for (int i = 0; i < 4000; i++) { r.boat.update(1 / 30.0f, 1, 0, r.ocean, T, sea); hit |= r.boat.aground; land = std::min(land, sea - T.height(r.boat.pos.x, r.boat.pos.z)); }
      check(hit && land > 0.2f, "Boat driven at full speed into an island runs aground and stays in the water", fmt("least depth %.2f m", land)); }

    // ---- interaction
    { vec3 hit; auto& is = d->islands[0]; vec3 o(is.pos.x, 500, is.pos.y); bool ok = T.raycast(o, vec3(0, -1, 0), 2000, hit); check(ok && std::fabs(hit.y - T.height(hit.x, hit.z)) < 0.05f, "Mouse ray finds the ground", fmt("error %.4f m", std::fabs(hit.y - T.height(hit.x, hit.z))));
      float b = T.height(is.pos.x, is.pos.y); for (int i = 0; i < 10; i++) T.sculptAt(is.pos, 60, 1, 0, 0); float up = T.height(is.pos.x, is.pos.y); check(std::fabs(up - b - 10) < 0.2f, "Sculpting raises the ground", fmt("+%.2f m", up - b)); auto e = T.generateNow(p, ST_FINAL); check(std::fabs(e->sample(is.pos.x, is.pos.y) - up) < 0.01f, "Sculpting survives regeneration");
      p.windSpeed = 9.25f; p.shallowColor = {0.1f, 0.2f, 0.3f}; bool sv = saveScene("selftest tmp"); T.clearSculpt(); p = Params(); bool ld = loadScene("selftest tmp"); auto g = T.generateNow(p, ST_FINAL); check(sv && ld && p.windSpeed == 9.25f && std::fabs(p.shallowColor.y - 0.2f) < 1e-5f && std::fabs(g->sample(is.pos.x, is.pos.y) - up) < 0.01f, "Scene files restore settings and sculpting"); std::error_code ec; for (auto x : {".scene", ".sculpt"}) std::filesystem::remove(outDir("scenes") + "/selftest tmp" + x, ec);
      T.clearSculpt(); p = Params(); T.generateNow(p, ST_FINAL); }

    // ---- full frames in every mode: no OpenGL errors, no invalid pixels, not blank
    glutil::drainErrors("before frames"); glutil::errorCount = 0; p.shadowRes = 1024; presetCamera(false); warmup(0.3f);
    auto shot = [&](const std::string& name) { r.sky.update(p); frame(320, 180); std::vector<float> px(320 * 180 * 4); int W = r.scene().w, H = r.scene().h; px.resize((size_t)W * H * 4); r.scene().bind(); glReadPixels(0, 0, W, H, GL_RGBA, GL_FLOAT, px.data()); size_t invalid = 0; double s = 0, s2 = 0; for (size_t i = 0; i < px.size(); i += 4) for (int k = 0; k < 3; k++) { float v = px[i + k]; if (invalidFloat(v)) { if (invalid++ < 4) printf("       pixel %d,%d channel %d = %g\n", int(i / 4 % W), int(i / 4 / W), k, v); } else { s += v; s2 += (double)v * v; } } double n = px.size() / 4 * 3, sd = std::sqrt(std::max(0.0, s2 / n - s / n * s / n)); int e = glutil::drainErrors(name.c_str()); check(!invalid && !e && s > 0 && sd > 1e-5, ("Frame: " + name).c_str(), fmt("%.0f invalid values, %.0f GL errors", (double)invalid, e)); };
    shot("finished scene"); for (int v = 1; v <= 8; v++) { p.debugView = v; shot("analysis view " + std::to_string(v)); } p.debugView = 0;
    for (int s = 0; s < ST_FINAL; s++) { stage = s; if (s <= ST_FULL) T.generateNow(p, s); shot(std::string("build-up, ") + kStages[s].title); } stage = ST_FINAL; T.generateNow(p, stage);
    for (float el : {90.0f, 7.0f, 0.0f, -1.5f, -5.0f, -18.0f, -30.0f}) { p.sunElevation = el; shot(fmt("sun at %.1f degrees", el)); } p = Params(); p.shadowRes = 1024;
    for (int t = 1; t <= 2; t++) { p.oceanTechnique = t; r.ocean.update(p, time, 0.03f, false); shot(t == 1 ? "Gerstner ocean" : "bump-only ocean"); } p.oceanTechnique = 0; r.ocean.update(p, time, 0.03f, false); p.wireframe = true; shot("wireframe"); p.wireframe = false; p.shadows = p.reflections = p.fxaa = false; p.clouds = p.haze = p.bloom = 0; shot("effects off"); p = Params(); p.shadowRes = 1024;
    p.seaLevel = 8; T.generateNow(p, stage); shot("raised sea level"); p.seaLevel = 0; T.generateNow(p, stage);
    presetCamera(true); check(std::fabs(cam.pos.y - 150) < 0.5f && cam.pitch == -20 && std::fabs(cam.fov - 28.4f) < 0.1f, "Document camera: 150 m, 20 degrees down, 40 mm"); shot("document camera"); setCamMode(CAM_WALK); shot("walking"); check(cam.pos.y > T.height(cam.pos.x, cam.pos.z) + 1, "Walker stands on the ground");
    setCamMode(CAM_ORBIT); for (int i = 0; i < 5; i++) updateCamera(0.03f); shot("orbit"); setCamMode(CAM_TOUR); for (int i = 0; i < 900; i++) { updateCamera(0.05f); if (cam.pos.y < T.height(cam.pos.x, cam.pos.z) + 1) { check(false, "Tour stays above the ground"); break; } } shot("guided tour");
    cam.mode = CAM_FLY; { vec3 q = r.boat.pos; r.boat.reset(q, T, 0); q = r.boat.pos; cam.pos = vec3(q.x, T.height(q.x, q.z) + 1.5f, q.z); cam.pitch = 25; check(underwater(cam.pos), "Underwater camera is detected"); shot("under water"); }
    { StillJob j; j.w = 160; j.h = 90; j.samples = 8; j.path = outDir("renders") + "/selftest.png"; renderStillNow(j); std::error_code ec; auto sz = std::filesystem::file_size(j.path, ec); check(!ec && sz > 1000, "Still renderer writes a PNG", fmt("%.0f bytes", (double)sz)); std::filesystem::remove(j.path, ec); }
    printf("\n%d of %d checks passed\n", total - fails, total); return fails ? 1 : 0;
}
