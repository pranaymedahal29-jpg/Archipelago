// Archipelago: an interactive C++ / OpenGL 3.3 rendering of a procedural island group.
#include "app.h"
#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <thread>
using glm::vec2; using glm::vec3;
namespace fs = std::filesystem;

#ifdef _WIN32   // ask laptops with two GPUs for the fast one
extern "C" { __declspec(dllexport) unsigned long NvOptimusEnablement = 1; __declspec(dllexport) int AmdPowerXpressRequestHighPerformance = 1; }
#endif

static const float PROJ_FAR = 60000.0f;
static glm::mat4 projection(const View& v, float ground, vec2 jitter, int w, int h) {
    float n = glm::clamp((v.pos.y - ground) * 0.12f, 0.25f, 6.0f);               // a far near-plane keeps distant shorelines steady
    glm::mat4 m = glm::perspective(v.fovY, v.aspect, n, PROJ_FAR); m[2][0] += jitter.x * 2 / w; m[2][1] += jitter.y * 2 / h; return m;
}
static float halton(int i, int b) { float f = 1, r = 0; while (i > 0) { f /= b; r += f * (i % b); i /= b; } return r; }

std::string App::outDir(const char* sub) const {
    std::error_code ec; fs::path d = fs::u8path(glutil::exeDir()) / sub; fs::create_directories(d, ec);
    if (ec) { d = fs::path(sub); fs::create_directories(d, ec); }
    return d.u8string();
}

bool App::init(int w, int h, bool visible) {
    glfwSetErrorCallback([](int c, const char* d) { fprintf(stderr, "GLFW error %d: %s\n", c, d); });
    if (!glfwInit()) return false;
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3); glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE); glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GLFW_TRUE);
    glfwWindowHint(GLFW_VISIBLE, visible); glfwWindowHint(GLFW_DEPTH_BITS, 0); glfwWindowHint(GLFW_SCALE_TO_MONITOR, GLFW_TRUE);
    win = glfwCreateWindow(w, h, "Archipelago - C++ / OpenGL", nullptr, nullptr);
    if (!win) { fprintf(stderr, "Could not create an OpenGL 3.3 window. Please update the graphics driver.\n"); return false; }
    glfwMakeContextCurrent(win);
    if (!gladLoadGL((GLADloadfunc)glfwGetProcAddress)) { fprintf(stderr, "Could not load OpenGL.\n"); return false; }
    glfwSwapInterval(visible ? 1 : 0);
    printf("OpenGL %s\nGPU: %s\n", glGetString(GL_VERSION), glGetString(GL_RENDERER));
    if (glutil::findFile("shaders/common.glsl").empty()) { fprintf(stderr, "The shaders folder is missing. Keep it next to the executable.\n"); return false; }

    glfwSetWindowUserPointer(win, this);
    glfwSetKeyCallback(win, [](GLFWwindow* g, int k, int, int act, int mods) { auto a = (App*)glfwGetWindowUserPointer(g); if (act == GLFW_PRESS && !ImGui::GetIO().WantTextInput) a->key(k, mods); });
    glfwSetScrollCallback(win, [](GLFWwindow* g, double, double y) { if (!ImGui::GetIO().WantCaptureMouse) ((App*)glfwGetWindowUserPointer(g))->scroll_ += (float)y; });
    glfwSetMouseButtonCallback(win, [](GLFWwindow* g, int b, int act, int) {
        auto a = (App*)glfwGetWindowUserPointer(g);
        if (b == GLFW_MOUSE_BUTTON_RIGHT || (b == GLFW_MOUSE_BUTTON_LEFT && a->cam.mode == CAM_ORBIT && !a->sculptMode)) {
            bool on = act == GLFW_PRESS && !ImGui::GetIO().WantCaptureMouse;
            if (on == a->looking_) return;
            a->looking_ = on; glfwSetInputMode(g, GLFW_CURSOR, on ? GLFW_CURSOR_DISABLED : GLFW_CURSOR_NORMAL); glfwGetCursorPos(g, &a->mx_, &a->my_);
        } else if (b == GLFW_MOUSE_BUTTON_LEFT && act == GLFW_PRESS && !a->sculptMode && !ImGui::GetIO().WantCaptureMouse && a->stage >= ST_OCEAN) {
            vec3 o, d, hit; if (!a->mouseRay(o, d) || std::fabs(d.y) < 1e-4f) return;
            float t = (a->p.seaLevel - o.y) / d.y; if (t < 0 || t > 1500) return; vec3 q = o + d * t;
            if (a->r.terrain.raycast(o, d, t, hit)) return;                             // an island is in front
            if (a->cam.mode != CAM_BOAT && glm::distance(vec2(q.x, q.z), a->rippleFocus_) > 85) a->rippleFocus_ = vec2(q.x, q.z);
            a->clicks_.push_back({{q.x, q.z}, glm::clamp(t * 0.012f, 1.2f, 4.0f), 0.55f, 0.7f});   // throw a stone
        }
    });
    glfwSetWindowFocusCallback(win, [](GLFWwindow* g, int f) { auto a = (App*)glfwGetWindowUserPointer(g); if (!f && a->looking_) { a->looking_ = false; glfwSetInputMode(g, GLFW_CURSOR, GLFW_CURSOR_NORMAL); } });

    IMGUI_CHECKVERSION(); ImGui::CreateContext(); ImGuiIO& io = ImGui::GetIO(); io.IniFilename = nullptr; io.ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;
    float sx = 1, sy = 1; glfwGetWindowContentScale(win, &sx, &sy); uiScale_ = glm::clamp(sx, 1.0f, 3.0f);
#ifdef __APPLE__
    uiScale_ = 1;                                                                    // macOS scales the framebuffer itself
#endif
    std::string font = glutil::findFile("assets/Roboto-Medium.ttf");
    if (!font.empty()) io.Fonts->AddFontFromFileTTF(font.c_str(), std::floor(15.5f * uiScale_));
    ImGui_ImplGlfw_InitForOpenGL(win, true); ImGui_ImplOpenGL3_Init("#version 330 core");

    r.initGL();
    return true;
}

void App::shutdown() {
    ImGui_ImplOpenGL3_Shutdown(); ImGui_ImplGlfw_Shutdown(); ImGui::DestroyContext(); glfwDestroyWindow(win); glfwTerminate(); win = nullptr;
}

void App::toast(const std::string& s) { toast_ = s; toastUntil_ = glfwGetTime() + 3.2; }

void App::setStage(int s) { s = glm::clamp(s, 0, (int)ST_FINAL); if (s == stage) return; int a = std::min(stage, (int)ST_FULL), b = std::min(s, (int)ST_FULL); stage = s; stageT_ = 0; if (a != b) regen_ = true; }

void App::applyQuality(int q) {
    static const struct { float rs; int sh; bool refl; float sc; } Q[4] = {{0.6f, 1024, false, 1300}, {0.8f, 2048, true, 2000}, {1, 2048, true, 2600}, {1, 4096, true, 4500}};
    quality_ = q; p.renderScale = Q[q].rs; p.shadowRes = Q[q].sh; p.reflections = Q[q].refl; p.scatterDistance = Q[q].sc;
}

// Measures the first seconds and lowers the preset on slow GPUs, until the user picks one.
void App::autoQuality(float dt) {
    if (!autoQ_ || !r.terrain.data || r.terrain.busy() || still.active) { aqTime_ = 0; aqFrames_ = 0; return; }
    aqTime_ += dt; aqFrames_++;
    if (aqTime_ < 2.5f || aqFrames_ < 4) return;
    float ms = 1000 * aqTime_ / aqFrames_; aqTime_ = 0; aqFrames_ = 0;
    if (ms > 38 && quality_ > Q_LOW) { applyQuality(quality_ - 1); static const char* n[] = {"Low", "Medium", "High", "Ultra"}; toast(std::string("Quality set to ") + n[quality_] + " for a smooth frame rate"); }
    else autoQ_ = false;
}

void App::key(int k, int mods) {
    const bool ctrl = mods & GLFW_MOD_CONTROL;
    if (still.active) { if (k == GLFW_KEY_ESCAPE) { still.active = false; toast("Still render cancelled"); } return; }
    switch (k) {
    case GLFW_KEY_ESCAPE: if (help_) help_ = false; else if (sculptMode) sculptMode = false; else if (presenting) { presenting = false; setStage(ST_FINAL); } break;
    case GLFW_KEY_1: setCamMode(CAM_FLY); break; case GLFW_KEY_2: setCamMode(CAM_ORBIT); break; case GLFW_KEY_3: setCamMode(CAM_WALK); break;
    case GLFW_KEY_4: setCamMode(CAM_BOAT); break; case GLFW_KEY_5: setCamMode(CAM_TOUR); break;
    case GLFW_KEY_C: case GLFW_KEY_X: { Camera o = cam; presetCamera(k == GLFW_KEY_C); Camera n = cam; cam = o; cam.mode = CAM_FLY; cam.vel = vec3(0); animateTo(n.pos, n.yaw, n.pitch, n.fov); toast(k == GLFW_KEY_C ? "Design document camera: 150 m, 20 degrees down, 40 mm" : "Horizon camera: 150 m, 8.5 degrees down, 40 mm"); break; }
    case GLFW_KEY_N: if (!presenting) { presenting = true; setStage(ST_GRID); } else if (stage == ST_FINAL) presenting = false; else setStage(stage + 1); break;
    case GLFW_KEY_B: if (presenting) setStage(stage - 1); break;
    case GLFW_KEY_R: p.seed = (int)(((unsigned)p.seed * 1103515245u + 12345u) >> 8) % 100000; r.terrain.clearSculpt(); regen_ = true; boatPlaced_ = cam.mode == CAM_BOAT; wantPreset_ = cam.mode == CAM_FLY || cam.mode == CAM_ORBIT; toast("New archipelago, seed " + std::to_string(p.seed)); break;
    case GLFW_KEY_G: sculptMode = !sculptMode; if (sculptMode && stage < ST_FULL) sculptMode = false; toast(sculptMode ? "Sculpting on: left-drag raises, Shift lowers, Ctrl smooths" : "Sculpting off"); break;
    case GLFW_KEY_V: p.debugView = (p.debugView + (mods & GLFW_MOD_SHIFT ? 8 : 1)) % 9; break;
    case GLFW_KEY_T: p.dayCycle = !p.dayCycle; toast(p.dayCycle ? "Day cycle running" : "Day cycle stopped"); break;
    case GLFW_KEY_P: paused = !paused; toast(paused ? "Time paused" : "Time running"); break;
    case GLFW_KEY_H: uiVisible_ = !uiVisible_; break; case GLFW_KEY_M: map_ = !map_; break; case GLFW_KEY_F1: help_ = !help_; break; case GLFW_KEY_F3: stats_ = !stats_; break;
    case GLFW_KEY_F2: { char n[64]; std::time_t t = std::time(nullptr); std::strftime(n, sizeof n, "/shot_%Y%m%d_%H%M%S.png", std::localtime(&t)); std::string f = outDir("renders") + n; toast(r.savePng(f, p, r.scene().color, r.scene().w, r.scene().h, p.fxaa) ? "Saved " + f : "Could not write " + f); break; }
    case GLFW_KEY_F5: { int bad = Shader::reloadAll(); if (bad) fprintf(stderr, "%s\n", Shader::lastError.c_str()); toast(bad ? "Shader error: " + Shader::lastError.substr(0, 200) : "Shaders reloaded"); break; }
    case GLFW_KEY_F11: {
        fullscreen_ = !fullscreen_; GLFWmonitor* m = glfwGetPrimaryMonitor(); const GLFWvidmode* v = m ? glfwGetVideoMode(m) : nullptr; if (!v) break;
        if (fullscreen_) { glfwGetWindowPos(win, &winX_, &winY_); glfwGetWindowSize(win, &winW_, &winH_); glfwSetWindowMonitor(win, m, 0, 0, v->width, v->height, v->refreshRate); } else glfwSetWindowMonitor(win, nullptr, winX_, winY_, winW_, winH_, 0);
        glfwSwapInterval(1); break; }
    case GLFW_KEY_F12: {
        if (!r.terrain.data) break;
        StillJob j; j.active = true; const bool fin = stillPreset_ > 0; j.w = fin ? 1920 : 960; j.h = fin ? 1080 : 540; j.samples = stillPreset_ == 0 ? 64 : stillPreset_ == 1 ? 256 : 512;
        char n[64]; std::time_t t = std::time(nullptr); std::strftime(n, sizeof n, "/final_%Y%m%d_%H%M%S.png", std::localtime(&t)); j.path = outDir("renders") + n; j.t0 = glfwGetTime(); j.time = time; still = j; break; }
    case GLFW_KEY_LEFT_BRACKET: brushRadius = std::max(10.0f, brushRadius / 1.2f); break; case GLFW_KEY_RIGHT_BRACKET: brushRadius = std::min(250.0f, brushRadius * 1.2f); break;
    case GLFW_KEY_S: if (ctrl) toast(saveScene(sceneName_) ? std::string("Scene saved: ") + sceneName_ : "Could not save the scene"); break;
    default: break;
    }
}

static std::string cleanName(const std::string& n) { std::string o; for (char c : n) if (isalnum((unsigned char)c) || c == '_' || c == '-' || c == ' ') o += c; return o.empty() ? "scene" : o; }
bool App::saveScene(const std::string& name) {
    std::string b = outDir("scenes") + "/" + cleanName(name); std::error_code ec; fs::remove(fs::u8path(b + ".sculpt"), ec);
    return saveParams(p, b + ".scene") && (!r.terrain.hasSculpt() || r.terrain.saveSculpt(b + ".sculpt"));
}
bool App::loadScene(const std::string& name) {
    std::string b = outDir("scenes") + "/" + cleanName(name); if (!loadParams(p, b + ".scene")) return false;
    r.terrain.clearSculpt(); if (fs::exists(fs::u8path(b + ".sculpt"))) r.terrain.loadSculpt(b + ".sculpt");
    autoQ_ = false; regen_ = true; boatPlaced_ = cam.mode == CAM_BOAT; return true;
}

bool App::mouseRay(vec3& o, vec3& d) const {
    int w, h; glfwGetWindowSize(win, &w, &h); if (w < 1 || h < 1) return false; double x, y; glfwGetCursorPos(win, &x, &y);
    glm::mat4 inv = glm::inverse(curView_.proj * curView_.view); glm::vec4 a = inv * glm::vec4(2 * x / w - 1, 1 - 2 * y / h, 0.5f, 1); o = curView_.pos; d = glm::normalize(vec3(a) / a.w - o); return true;
}

void App::updateSculpt(float dt) {
    brush.visible = false; auto& io = ImGui::GetIO();
    if (!sculptMode || stage < ST_FULL || looking_ || io.WantCaptureMouse) { if (stroke_) strokeDone_ = true; stroke_ = false; }
    else {
        vec3 o, d, hit; bool down = glfwGetMouseButton(win, GLFW_MOUSE_BUTTON_LEFT) == GLFW_PRESS;
        if (mouseRay(o, d) && r.terrain.raycast(o, d, 5000, hit)) {
            brush.visible = true; brush.pos = {hit.x, hit.z}; brush.radius = brushRadius;
            if (down) {
                int m = glfwGetKey(win, GLFW_KEY_LEFT_SHIFT) == GLFW_PRESS ? 1 : glfwGetKey(win, GLFW_KEY_LEFT_CONTROL) == GLFW_PRESS ? 2 : brushMode;
                if (!stroke_) flattenTo_ = hit.y;
                r.terrain.sculptAt(brush.pos, brushRadius, brushStrength * std::min(dt, 0.05f) * (m >= 2 ? 4.0f : 1.0f), m, flattenTo_); stroke_ = true;
            }
        }
        if (!down && stroke_) { stroke_ = false; strokeDone_ = true; }
    }
    if (strokeDone_) { strokeDone_ = false; regen_ = true; }        // rebuild shore distance and scattering for the new shape
}

void App::update(float dt) {
    if (p.dayCycle && !paused) {                                     // sun path: rises at azimuth 90, highest 62 degrees
        static float phase = -1; float el = p.sunElevation; if (phase < 0) phase = std::asin(glm::clamp((el - 16) / 46.0f, -1.0f, 1.0f)); phase += dt * 6.28318f / p.dayLength;
        p.sunElevation = glm::clamp(16 + 46 * std::sin(phase), -30.0f, 90.0f); p.sunAzimuth = std::fmod(p.sunAzimuth + dt * 360 / p.dayLength, 360.0f); if (phase > 6.28318f) phase -= 6.28318f;
    }
    if (!paused) time += dt;
    stageT_ += dt;
    updateCamera(dt); updateSculpt(dt);
    // Terrain requests: sliders ask for a quick preview while dragging and the full version afterwards.
    if (regen_) { requestTerrain(regenPreview_); regen_ = false; regenPreview_ = false; }
    if (r.terrain.poll(!stroke_ && !strokeDone_ && !r.terrain.hasSculpt())) {
        if (firstTerrain_) { firstTerrain_ = false; presetCamera(false); }
        if (!boatPlaced_ && !r.terrain.data->preview && stage >= ST_FULL) { vec3 f = cam.forward(); r.boat.reset(vec3(cam.pos.x + f.x * 210, 0, cam.pos.z + f.z * 210), r.terrain, p.seaLevel); boatPlaced_ = true; }
        if (boatPlaced_ && !r.terrain.data->preview && p.seaLevel - r.terrain.height(r.boat.pos.x, r.boat.pos.z) < 2) r.boat.reset(r.boat.pos, r.terrain, p.seaLevel);   // new land rose under the boat
        if (wantPreset_ && !r.terrain.data->preview) { wantPreset_ = false; presetCamera(false); }
        if (cam.mode == CAM_TOUR) buildTour();
    }
    r.terrain.tick(dt);

    auto t0 = std::chrono::steady_clock::now();
    r.sky.update(p);
    r.ocean.update(p, time, paused ? 0 : dt);
    if (!paused) {
        bool drive = cam.mode == CAM_BOAT && !ImGui::GetIO().WantTextInput; auto K = [&](int a, int b) { return drive && (glfwGetKey(win, a) == GLFW_PRESS || glfwGetKey(win, b) == GLFW_PRESS) ? 1.0f : 0.0f; };
        float th = K(GLFW_KEY_W, GLFW_KEY_UP) - K(GLFW_KEY_S, GLFW_KEY_DOWN); if (th > 0 && glfwGetKey(win, GLFW_KEY_LEFT_SHIFT) != GLFW_PRESS) th *= 0.72f;
        r.boat.update(dt, th, K(GLFW_KEY_D, GLFW_KEY_RIGHT) - K(GLFW_KEY_A, GLFW_KEY_LEFT), r.ocean, r.terrain, p.seaLevel);
        if (cam.mode == CAM_BOAT || std::fabs(r.boat.speed) > 1) rippleFocus_ = {r.boat.pos.x, r.boat.pos.z};
        std::vector<RippleSource> src = clicks_; clicks_.clear(); if (glm::distance(rippleFocus_, vec2(r.boat.pos.x, r.boat.pos.z)) < 120) r.boat.wake(src);
        r.terrain.bind(); r.ocean.updateRipples(rippleFocus_, dt, src, p.seaLevel);
    }
    float ms = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - t0).count(); r.gpuMs[Renderer::T_SIM] += (ms - r.gpuMs[Renderer::T_SIM]) * 0.1f;
}

void App::frame(int w, int h) {
    r.resize((int)std::lround(w * p.renderScale), (int)std::lround(h * p.renderScale));
    View v = cam.view(w / (float)h); float g = std::max(r.terrain.height(v.pos.x, v.pos.z), std::min(p.seaLevel, v.pos.y)); v.proj = projection(v, g, vec2(0), 1, 1); curView_ = v;
    r.renderScene(p, v, time, stage, underwater(v.pos), brush); r.post(p, r.scene().color, 0, w, h, p.fxaa);
    if (map_ && uiVisible_) r.drawMinimap(p.seaLevel);
}

// Progressive still (7.6): each sample moves the image by a sub-pixel amount and the sun within its disc.
void App::stepStill() {
    StillJob& j = still; r.resize(j.w, j.h);
    Params q = p; q.shadowRes = 4096; q.reflections = q.shadows = true; q.scatterDistance = std::max(p.scatterDistance, 4500.0f);   // stills always use full detail
    if (j.done == 0) r.accumBegin();
    double t = glfwGetTime();
    do {
        int i = j.done + 1; View v = cam.view(j.w / (float)j.h); float g = std::max(r.terrain.height(v.pos.x, v.pos.z), std::min(p.seaLevel, v.pos.y));
        v.proj = projection(v, g, vec2(halton(i, 2) - 0.5f, halton(i, 3) - 0.5f), j.w, j.h);
        float a = halton(i, 5) * 6.28318f, rad = std::sqrt(halton(i, 7));
        r.renderScene(q, v, j.time, stage, underwater(v.pos), Brush{}, j.samples > 1 ? vec2(std::cos(a), std::sin(a)) * rad + vec2(1e-5f) : vec2(0));
        r.accumAdd(); j.done++; glFlush();
    } while (j.done < j.samples && glfwGetTime() - t < 0.05);
    r.accumResolve(j.done);
}
void App::finishStill() {
    bool ok = r.savePng(still.path, p, r.resolved(), still.w, still.h, false); char b[64]; std::snprintf(b, sizeof b, " (%.1f s)", glfwGetTime() - still.t0);
    toast(ok ? "Saved " + still.path + b : "Could not write " + still.path); lastStill_ = ok ? still.path : ""; still.active = false;
}
void App::renderStillNow(StillJob j) { still = j; still.t0 = glfwGetTime(); still.time = time; while (still.done < still.samples) stepStill(); finishStill(); }

void App::warmup(float s) {
    r.sky.update(p);
    for (float t = 0; t < s; t += 1 / 30.0f) {
        time += 1 / 30.0f; r.ocean.update(p, time, 1 / 30.0f, false); r.ocean.finishReadback();
        std::vector<RippleSource> src = clicks_; clicks_.clear(); r.boat.wake(src); r.terrain.bind(); r.ocean.updateRipples(rippleFocus_, 1 / 30.0f, src, p.seaLevel);
    }
}

void App::run() {
    requestTerrain(false);
    double last = glfwGetTime();
    while (!glfwWindowShouldClose(win)) {
        glfwPollEvents();
        int w, h; glfwGetFramebufferSize(win, &w, &h);
        if (w < 1 || h < 1) { glfwWaitEventsTimeout(0.1); last = glfwGetTime(); continue; }   // minimised
        double now = glfwGetTime(); float dt = (float)(now - last); last = now; frameMs_ += (dt * 1000 - frameMs_) * 0.08f; fps_ = 1000 / std::max(frameMs_, 0.01f);
        r.timers = stats_;
        if (still.active) {
            stepStill(); r.post(p, r.resolved(), 0, w, h, false);
            if (still.done >= still.samples) finishStill();
        } else { autoQuality(dt); update(std::min(dt, 0.1f)); frame(w, h); }
        glBindFramebuffer(GL_FRAMEBUFFER, 0); glViewport(0, 0, w, h);
        ImGui_ImplOpenGL3_NewFrame(); ImGui_ImplGlfw_NewFrame(); ImGui::NewFrame(); drawUi(*this); ImGui::Render(); ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        glfwSwapBuffers(win); glutil::drainErrors("frame");
    }
}

static void usage() {
    puts("Archipelago [options]\n  (no options)            interactive program\n  --selftest              check every subsystem and exit\n  --render FILE.png       render one still and exit\n"
         "    --size WxH --samples N --camera horizon|doc|boat|walk|orbit --pos x,y,z --look yaw,pitch --fov deg --stage 0..8 --warmup s\n  --set name=value        change any scene parameter (repeatable)\n  --scene FILE            load a .scene file");
}

int main(int argc, char** argv) {
    App* app = new App(); App& a = *app; std::string out, camName = "horizon"; StillJob j; bool test = false, hasPos = false, hasLook = false; vec3 pos(0); vec2 look(0); float fov = 0, warm = 4, time = -1;
    for (int i = 1; i < argc; i++) {
        std::string s = argv[i]; const char* n = i + 1 < argc ? argv[i + 1] : ""; bool ok = true;
        if (s == "--selftest") test = true; else if (s == "--render") { out = n; i++; } else if (s == "--size") { ok = std::sscanf(n, "%dx%d", &j.w, &j.h) == 2 && j.w > 15 && j.h > 15 && j.w <= 8192 && j.h <= 8192; i++; }
        else if (s == "--samples") { j.samples = glm::clamp(std::atoi(n), 1, 4096); i++; } else if (s == "--camera") { camName = n; i++; }
        else if (s == "--pos") { hasPos = ok = std::sscanf(n, "%f,%f,%f", &pos.x, &pos.y, &pos.z) == 3; i++; } else if (s == "--look") { hasLook = ok = std::sscanf(n, "%f,%f", &look.x, &look.y) == 2; i++; }
        else if (s == "--fov") { fov = (float)std::atof(n); i++; } else if (s == "--stage") { a.stage = glm::clamp(std::atoi(n), 0, (int)ST_FINAL); i++; } else if (s == "--warmup") { warm = (float)std::atof(n); i++; }
        else if (s == "--time") { time = (float)std::atof(n); i++; }
        else if (s == "--scene") { ok = loadParams(a.p, n); i++; }
        else if (s == "--set") { std::string v = n; size_t e = v.find('='); ok = e != std::string::npos && setParam(a.p, v.substr(0, e), v.substr(e + 1)); i++; }
        else { usage(); return s == "--help" || s == "-h" ? 0 : 1; }
        if (!ok) { fprintf(stderr, "Invalid value: %s %s\n", s.c_str(), n); return 1; }
    }
    const bool batch = test || !out.empty();
    if (!a.init(batch ? 320 : 1440, batch ? 180 : 860, !batch)) { if (!batch) { puts("Press Enter to close."); std::getchar(); } return 1; }
    int code = 0;
    if (test) code = a.selfTest();
    else if (!out.empty()) {
        if (time >= 0) a.time = time;
        a.r.terrain.generateNow(a.p, a.stage); a.presetCamera(camName == "doc"); vec3 f = a.cam.forward(); a.r.boat.reset(vec3(a.cam.pos.x + f.x * 210, 0, a.cam.pos.z + f.z * 210), a.r.terrain, a.p.seaLevel);
        if (hasPos) a.cam.pos = pos;
        if (camName == "walk") a.setCamMode(CAM_WALK); else if (camName == "orbit") a.setCamMode(CAM_ORBIT);
        a.warmup(warm);
        if (camName == "boat") {
            for (int k = 0; k < 240; k++) { a.time += 1 / 30.0f; a.r.ocean.update(a.p, a.time, 1 / 30.0f, false); a.r.ocean.finishReadback(); a.r.boat.update(1 / 30.0f, 0.8f, k > 120 ? 0.35f : 0, a.r.ocean, a.r.terrain, a.p.seaLevel); std::vector<RippleSource> s; a.r.boat.wake(s); a.r.terrain.bind(); a.r.ocean.updateRipples({a.r.boat.pos.x, a.r.boat.pos.z}, 1 / 30.0f, s, a.p.seaLevel); }
            a.cam.yaw = glm::degrees(a.r.boat.heading) + 28; a.cam.pitch = -13; a.cam.fov = 50; a.cam.pos = a.r.boat.pos + vec3(0, 2, 0) - a.cam.forward() * 19.0f;
        }
        if (hasLook) { a.cam.yaw = look.x; a.cam.pitch = look.y; } if (fov > 1) a.cam.fov = fov;
        if (hasPos && hasLook) a.cam.pos = pos;
        j.path = out; a.renderStillNow(j); printf("Camera %.1f,%.1f,%.1f yaw %.1f pitch %.1f  terrain %.0f ms\n", a.cam.pos.x, a.cam.pos.y, a.cam.pos.z, a.cam.yaw, a.cam.pitch, a.r.terrain.data->genMs);
        code = std::filesystem::exists(fs::u8path(out)) ? 0 : 1;
    } else a.run();
    glutil::drainErrors("exit");
    a.shutdown(); delete app;
    return code;
}
