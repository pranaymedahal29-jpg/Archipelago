// Control panel, presentation captions, chart, help and statistics (Dear ImGui).
#include "app.h"
#include <imgui.h>
#include <cmath>
#include <cstdio>
#include <filesystem>
using glm::vec2; using glm::vec3;

const StageInfo kStages[ST_FINAL + 1] = {
    {"Base grid", "7.1, step 2", "A flat 3 x 3 km grid with 1536 x 1536 height samples, split into 576 chunks. Nearby chunks use every sample, distant ones down to every 16th."},
    {"Island mask", "7.2", "3 to 5 points are placed with a minimum spacing. The distance to the nearest point, divided by that island's radius and shaped by a curve, gives a 0 to 1 mask."},
    {"Large-scale noise", "7.2", "Broad fractal noise is multiplied by the mask. A second noise shifts the distance itself, so the coastline becomes irregular."},
    {"Ridged and fine noise", "7.2", "Ridged noise adds sharp crests and fine noise adds roughness. The result is scaled so the highest summit equals the chosen maximum height."},
    {"Erosion and shallows", "7.2, extended", "Simulated raindrops carve valleys and drop sediment. The seabed around each island is flattened into a shelf before it falls away to deep water."},
    {"Terrain materials", "7.3", "Sand near sea level, grass on gentle slopes, rock on steep ones. Height and slope decide the blend, and noise breaks up the borders."},
    {"Ocean", "7.3", "An inverse FFT of the Phillips spectrum gives the waves. Water colour comes from absorption over the seabed depth, and foam appears on crests and along the shore."},
    {"Scattering", "7.4", "One palm and one rock asset are instanced. Trees need enough height and a gentle slope; rocks take steep slopes and the shoreline."},
    {"Sky, sun and haze", "7.5 and 7.6", "Nishita scattering lights the scene, with long shadows, distance haze and the AgX view transform. This is the finished scene."}};

static void style(float k) {
    static bool done = false; if (done) return; done = true;
    ImGuiStyle& s = ImGui::GetStyle(); ImGui::StyleColorsDark();
    s.WindowRounding = 8; s.FrameRounding = 4; s.GrabRounding = 4; s.TabRounding = 4; s.PopupRounding = 6; s.ScrollbarRounding = 6; s.WindowBorderSize = 0; s.FrameBorderSize = 0;
    s.WindowPadding = {14, 12}; s.FramePadding = {8, 5}; s.ItemSpacing = {8, 7}; s.ScrollbarSize = 11; s.GrabMinSize = 11;
    ImVec4* c = s.Colors; const ImVec4 ac(0.16f, 0.60f, 0.62f, 1), acH(0.22f, 0.72f, 0.73f, 1);
    c[ImGuiCol_WindowBg] = {0.045f, 0.075f, 0.095f, 0.88f}; c[ImGuiCol_PopupBg] = {0.05f, 0.08f, 0.10f, 0.97f}; c[ImGuiCol_TitleBg] = c[ImGuiCol_TitleBgActive] = {0.04f, 0.10f, 0.125f, 0.95f}; c[ImGuiCol_TitleBgCollapsed] = {0.04f, 0.10f, 0.125f, 0.8f};
    c[ImGuiCol_FrameBg] = {1, 1, 1, 0.075f}; c[ImGuiCol_FrameBgHovered] = {1, 1, 1, 0.13f}; c[ImGuiCol_FrameBgActive] = {1, 1, 1, 0.18f}; c[ImGuiCol_SliderGrab] = ac; c[ImGuiCol_SliderGrabActive] = acH; c[ImGuiCol_CheckMark] = acH;
    c[ImGuiCol_Button] = {0.12f, 0.36f, 0.40f, 1}; c[ImGuiCol_ButtonHovered] = {0.15f, 0.47f, 0.51f, 1}; c[ImGuiCol_ButtonActive] = ac; c[ImGuiCol_Header] = {0.14f, 0.40f, 0.44f, 0.6f}; c[ImGuiCol_HeaderHovered] = {0.16f, 0.48f, 0.52f, 0.8f}; c[ImGuiCol_HeaderActive] = ac;
    c[ImGuiCol_Tab] = {0.08f, 0.17f, 0.20f, 1}; c[ImGuiCol_TabHovered] = {0.16f, 0.48f, 0.52f, 1}; c[ImGuiCol_TabSelected] = {0.13f, 0.40f, 0.44f, 1}; c[ImGuiCol_TabSelectedOverline] = acH; c[ImGuiCol_PlotHistogram] = ac; c[ImGuiCol_Separator] = {1, 1, 1, 0.10f};
    c[ImGuiCol_Text] = {0.92f, 0.95f, 0.95f, 1}; c[ImGuiCol_TextDisabled] = {0.60f, 0.68f, 0.70f, 1};
    s.ScaleAllSizes(k);
}

static bool tip(const char* t) { if (t && ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal)) ImGui::SetTooltip("%s", t); return false; }
static void heading(const char* t) { ImGui::Spacing(); ImGui::TextDisabled("%s", t); ImGui::Separator(); }

void drawUi(App& a) {
    style(a.uiScale_); Params& p = a.p; const float k = a.uiScale_; ImGuiIO& io = ImGui::GetIO(); const ImVec2 D = io.DisplaySize; ImDrawList* bg = ImGui::GetForegroundDrawList();
    auto centered = [&](const char* t, float y, float alpha = 1) { ImVec2 s = ImGui::CalcTextSize(t); float x = (D.x - s.x) / 2; bg->AddRectFilled({x - 16 * k, y - 9 * k}, {x + s.x + 16 * k, y + s.y + 9 * k}, IM_COL32(10, 22, 28, int(225 * alpha)), 8 * k); bg->AddText({x, y}, IM_COL32(235, 243, 243, int(255 * alpha)), t); };

    if (a.still.active) {                                          // still render: progress only
        ImGui::SetNextWindowPos({D.x / 2, D.y - 92 * k}, 0, {0.5f, 0}); ImGui::SetNextWindowSize({430 * k, 0});
        ImGui::Begin("##still", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoSavedSettings);
        char b[96]; float f = a.still.done / (float)a.still.samples; double el = glfwGetTime() - a.still.t0; std::snprintf(b, sizeof b, "Sample %d of %d, about %.0f s left", a.still.done, a.still.samples, a.still.done ? el / a.still.done * (a.still.samples - a.still.done) : 0.0);
        ImGui::Text("Rendering %d x %d still", a.still.w, a.still.h); ImGui::SameLine(ImGui::GetWindowWidth() - 92 * k); if (ImGui::SmallButton("Cancel")) a.still.active = false; ImGui::ProgressBar(f, {-1, 0}, b); ImGui::End(); return;
    }
    if (a.toastUntil_ > glfwGetTime()) centered(a.toast_.c_str(), 24 * k, (float)std::min(1.0, (a.toastUntil_ - glfwGetTime()) * 2));
    if (!a.r.terrain.data) centered("Generating the archipelago...", D.y / 2);
    else if (a.r.terrain.busy()) centered("Updating terrain...", D.y - 34 * k, 0.8f);

    static const char* legend[] = {"", "Height: one contour line every 10 m", "Slope: blue flat, yellow 30 degrees, red 60 degrees", "Surface normals as colours", "Distance to shore: one band every 25 m, orange on land, blue in water", "Material rules: sand, grass, rock", "Tree cover produced by the scattering rules", "Shadow cascades: red, green, blue, yellow from near to far", "Level of detail: red full, then every 2nd, 4th, 8th, 16th sample"};
    if (p.debugView && !a.r.terrain.busy()) { std::string t = std::string(legend[p.debugView]) + "    (V for the next view)"; centered(t.c_str(), D.y - 34 * k); }

    // ------------------------------------------------------------ guided build-up, for presenting the method
    if (a.presenting) {
        const StageInfo& s = kStages[a.stage]; ImGui::SetNextWindowPos({D.x / 2, D.y - 22 * k}, 0, {0.5f, 1}); ImGui::SetNextWindowSize({std::min(720 * k, D.x - 40 * k), 0});
        ImGui::Begin("##stage", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoSavedSettings);
        ImGui::TextDisabled("Step %d of %d    Design document %s", a.stage + 1, ST_FINAL + 1, s.section); ImGui::SetWindowFontScale(1.35f); ImGui::TextUnformatted(s.title); ImGui::SetWindowFontScale(1);
        ImGui::PushTextWrapPos(0); ImGui::TextUnformatted(s.text); ImGui::PopTextWrapPos(); ImGui::Spacing();
        ImGui::BeginDisabled(a.stage == 0); if (ImGui::Button("Back (B)")) a.setStage(a.stage - 1); ImGui::EndDisabled(); ImGui::SameLine();
        if (a.stage < ST_FINAL) { if (ImGui::Button("Next (N)")) a.setStage(a.stage + 1); } else if (ImGui::Button("Finish (N)")) a.presenting = false;
        ImGui::SameLine(); if (a.stage < ST_FINAL && ImGui::Button("Skip to the end")) { a.setStage(ST_FINAL); a.presenting = false; } ImGui::End();
    }

    // ------------------------------------------------------------ help
    if (a.help_) {
        ImGui::SetNextWindowPos({D.x / 2, D.y / 2}, ImGuiCond_Always, {0.5f, 0.5f}); ImGui::Begin("Controls", &a.help_, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings);
        static const char* R[][2] = {{"Right mouse drag", "Look around"}, {"W A S D, Q E", "Move, down and up (Shift fast, Alt slow)"}, {"Mouse wheel", "Fly speed, or zoom in orbit and boat"}, {"Left click on water", "Throw a stone: ripples and foam"}, {"1 2 3 4 5", "Fly, orbit, walk, boat, guided tour"},
            {"C / X", "Design document camera / horizon camera"}, {"N / B", "Build the scene step by step: next / back"}, {"R", "New random archipelago"}, {"G", "Sculpt: drag raises, Shift lowers, Ctrl smooths, [ ] size"}, {"V", "Cycle analysis views"}, {"T / P", "Day cycle / pause time"},
            {"F2 / F12", "Screenshot / final still render"}, {"H, M, F3", "Hide panel, chart, statistics"}, {"F5, F11, Ctrl+S", "Reload shaders, full screen, save scene"}};
        if (ImGui::BeginTable("keys", 2)) { ImGui::TableSetupColumn("k", ImGuiTableColumnFlags_WidthFixed, 165 * k); ImGui::TableSetupColumn("t", ImGuiTableColumnFlags_WidthFixed, 400 * k); for (auto& r : R) { ImGui::TableNextRow(); ImGui::TableNextColumn(); ImGui::TextColored({0.45f, 0.85f, 0.85f, 1}, "%s", r[0]); ImGui::TableNextColumn(); ImGui::TextUnformatted(r[1]); } ImGui::EndTable(); }
        ImGui::End();
    }
    if (!a.uiVisible_ || a.presenting) return;                     // a clean picture while presenting

    // ------------------------------------------------------------ chart: click to fly there
    if (a.map_ && a.r.terrain.data) {
        const float S = 196 * k; ImGui::SetNextWindowPos({D.x - 14 * k, 14 * k}, 0, {1, 0}); ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {7 * k, 7 * k});
        ImGui::Begin("##map", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings); ImVec2 o = ImGui::GetCursorScreenPos();
        ImGui::Image((ImTextureID)(intptr_t)a.r.minimap().id, {S, S}); ImDrawList* dl = ImGui::GetWindowDrawList(); dl->PushClipRect(o, {o.x + S, o.y + S}, true);
        auto M = [&](float x, float z) { return ImVec2(o.x + (x / WORLD + 0.5f) * S, o.y + (z / WORLD + 0.5f) * S); };
        if (a.boatPlaced_) { ImVec2 b = M(a.r.boat.pos.x, a.r.boat.pos.z); dl->AddCircleFilled(b, 3.5f * k, IM_COL32(190, 35, 30, 255)); dl->AddCircle(b, 3.5f * k, IM_COL32_WHITE); }
        ImVec2 c = M(a.cam.pos.x, a.cam.pos.z); c.x = glm::clamp(c.x, o.x + 5, o.x + S - 5); c.y = glm::clamp(c.y, o.y + 5, o.y + S - 5); float y = glm::radians(a.cam.yaw), hf = std::atan(std::tan(glm::radians(a.cam.fov) / 2) * D.x / D.y);
        ImVec2 l{c.x + std::cos(y - hf) * 34 * k, c.y + std::sin(y - hf) * 34 * k}, r{c.x + std::cos(y + hf) * 34 * k, c.y + std::sin(y + hf) * 34 * k}; dl->AddTriangleFilled(c, l, r, IM_COL32(255, 255, 255, 80)); dl->AddCircleFilled(c, 4 * k, IM_COL32(20, 30, 35, 255)); dl->AddCircle(c, 4 * k, IM_COL32_WHITE, 0, 1.5f * k); dl->PopClipRect();
        if (ImGui::IsItemClicked()) { vec2 q((io.MousePos.x - o.x) / S - 0.5f, (io.MousePos.y - o.y) / S - 0.5f); q *= WORLD; a.setCamMode(CAM_FLY); float yy = glm::radians(a.cam.yaw); vec2 at = q - vec2(std::cos(yy), std::sin(yy)) * 260.0f; a.animateTo(vec3(at.x, std::max(a.r.terrain.height(at.x, at.y), p.seaLevel) + 95, at.y), a.cam.yaw, -18, 50); }
        tip("Click to fly there"); ImGui::TextDisabled("3 x 3 km, seed %d", p.seed); ImGui::End(); ImGui::PopStyleVar();
    }
    if (a.stats_) {
        ImGui::SetNextWindowPos({D.x - 14 * k, (a.map_ ? 262 : 14) * k}, 0, {1, 0}); ImGui::Begin("Statistics", &a.stats_, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings);
        auto& r = a.r; ImGui::Text("%.0f fps, %.1f ms", a.fps_, a.frameMs_); static const char* n[] = {"Simulation (CPU)", "Shadows (GPU)", "Reflection (GPU)", "Scene (GPU)", "Water (GPU)", "Post (GPU)"};
        for (int i = 0; i < Renderer::T_COUNT; i++) { ImGui::Text("%s", n[i]); ImGui::SameLine(140 * k); ImGui::Text("%6.2f ms", r.gpuMs[i]); } ImGui::Separator();
        ImGui::Text("Terrain %d chunks, %.2f M triangles", r.terrain.drawnChunks, r.terrain.drawnTris * 1e-6f); ImGui::Text("Plants  %d trees, %d rocks", r.veg.drawnTrees, r.veg.drawnRocks); ImGui::Text("        %.2f M triangles", r.veg.drawnTris * 1e-6f);
        if (r.terrain.data) ImGui::Text("Generated in %.0f ms", r.terrain.data->genMs);
        ImGui::Text("Buffer  %d x %d", r.scene().w, r.scene().h); ImGui::End();
    }

    // ------------------------------------------------------------ main panel
    bool drag = false, done = false;                               // terrain sliders: preview while dragging, full when released
    auto F = [&](const char* label, float* v, float lo, float hi, const char* fmt, const char* t = nullptr, bool terrain = false) { bool c = ImGui::SliderFloat(label, v, lo, hi, fmt, ImGuiSliderFlags_AlwaysClamp); if (terrain) { if (c) drag = true; if (ImGui::IsItemDeactivatedAfterEdit()) done = true; } tip(t); return c; };
    ImGui::SetNextWindowPos({14 * k, 14 * k}, ImGuiCond_FirstUseEver); ImGui::SetNextWindowSize({352 * k, std::min(D.y - 28 * k, 760 * k)}, ImGuiCond_FirstUseEver); ImGui::SetNextWindowSizeConstraints({300 * k, 120 * k}, {600 * k, std::max(140 * k, D.y - 20 * k)});
    ImGui::Begin("Archipelago"); ImGui::PushItemWidth(-128 * k);
    { static const char* m[] = {"Fly", "Orbit", "Walk", "Boat", "Tour"}; float w = (ImGui::GetContentRegionAvail().x - 4 * ImGui::GetStyle().ItemSpacing.x) / 5; for (int i = 0; i < 5; i++) { if (i) ImGui::SameLine(); bool on = a.cam.mode == i; if (on) ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyle().Colors[ImGuiCol_SliderGrab]); if (ImGui::Button(m[i], {w, 0}) && a.r.terrain.data) a.setCamMode((CamMode)i); if (on) ImGui::PopStyleColor(); } }
    { static const char* t[] = {"Right-drag to look, WASD and Q E to move", "Drag to rotate, wheel to zoom", "WASD to walk, Shift to run, Space to jump", "W S throttle, A D steer, Shift full power", "Flying round the islands. Move to take over"}; ImGui::TextDisabled("%s", t[a.cam.mode]); }
    { float w = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) / 2; if (ImGui::Button("Show how it is built (N)", {w, 0}) && !a.presenting) { a.presenting = true; a.setStage(ST_GRID); } ImGui::SameLine(); if (ImGui::Button("All controls (F1)", {w, 0})) a.help_ = !a.help_; }

    if (ImGui::BeginTabBar("tabs", ImGuiTabBarFlags_FittingPolicyResizeDown)) {
        if (ImGui::BeginTabItem("Terrain")) {
            if (ImGui::InputInt("Seed", &p.seed)) { p.seed = glm::clamp(p.seed, 0, 999999); done = true; }
            if (ImGui::Button("Random archipelago (R)", {-1, 0})) a.key(GLFW_KEY_R, 0);
            if (ImGui::SliderInt("Islands", &p.islandCount, 3, 5)) drag = true;
            if (ImGui::IsItemDeactivatedAfterEdit()) done = true;
            F("Spacing", &p.spacing, 500, 1200, "%.0f m", "Minimum distance between island centres. Relaxed automatically if the islands do not fit.", true); F("Size", &p.islandSize, 180, 450, "%.0f m", "Mean island radius", true); F("Max height", &p.maxHeight, 40, 220, "%.0f m", "The highest summit has exactly this height", true); F("Sea level", &p.seaLevel, -10, 25, "%.1f m", "Drowns or exposes the coast", true);
            heading("Shape"); F("Ruggedness", &p.ruggedness, 0, 1, "%.2f", "Weight of the ridged noise", true); F("Coast noise", &p.coastNoise, 0, 1, "%.2f", "How irregular the coastline is", true); F("Mask curve", &p.maskCurve, 0.6f, 2.5f, "%.2f", "Low: plateaus. High: pointed islands", true); F("Shelf depth", &p.shelfDepth, 2, 20, "%.1f m", "Depth of the flattened shallows", true); F("Erosion", &p.erosion, 0, 1, "%.2f", "Number of simulated raindrops", true);
            heading("Sculpt by hand"); if (ImGui::Checkbox("Sculpt with the left mouse button (G)", &a.sculptMode) && a.stage < ST_FULL) a.sculptMode = false;
            ImGui::BeginDisabled(!a.sculptMode); static const char* bm[] = {"Raise", "Lower", "Smooth", "Flatten"}; ImGui::Combo("Brush", &a.brushMode, bm, 4); F("Radius", &a.brushRadius, 10, 250, "%.0f m"); F("Strength", &a.brushStrength, 5, 80, "%.0f m/s"); ImGui::EndDisabled();
            if (ImGui::Button("Remove sculpting", {-1, 0})) { a.r.terrain.clearSculpt(); done = true; } ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Ocean")) {
            static const char* tech[] = {"FFT spectrum (selected)", "Gerstner waves", "Bump map only"}; ImGui::Combo("Technique", &p.oceanTechnique, tech, 3); tip("The alternatives of section 3 of the design document, for comparison");
            F("Spatial size", &p.spatialSize, 80, 400, "%.0f m", "Size of the main wave tile"); F("Wind speed", &p.windSpeed, 2, 25, "%.1f m/s"); F("Wind direction", &p.windDir, 0, 360, "%.0f deg"); F("Choppiness", &p.choppiness, 0, 1.6f, "%.2f", "Sideways displacement that sharpens crests"); F("Wave height", &p.waveScale, 0, 1.2f, "%.2f", "1 = fully developed open sea for this wind");
            ImGui::TextDisabled("Significant wave height %.2f m", a.r.ocean.expectedHs(p)); heading("Water"); F("Crest foam", &p.foam, 0, 1, "%.2f"); F("Shore foam", &p.shoreFoam, 0, 1, "%.2f"); F("Clarity", &p.clarity, 0.3f, 2.5f, "%.2f", "How far light travels through the water");
            ImGui::ColorEdit3("Shallow", &p.shallowColor.x, ImGuiColorEditFlags_Float | ImGuiColorEditFlags_NoInputs); ImGui::SameLine(); ImGui::ColorEdit3("Deep", &p.deepColor.x, ImGuiColorEditFlags_Float | ImGuiColorEditFlags_NoInputs); ImGui::Checkbox("Show water", &p.showWater); ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Plants")) {
            F("Tree density", &p.treeDensity, 0, 1, "%.2f", nullptr, true); F("Rock density", &p.rockDensity, 0, 1, "%.2f", nullptr, true); F("Trees above", &p.treeMinHeight, 0, 30, "%.1f m", "Minimum height above the sea", true); F("Slope below", &p.treeMaxSlope, 5, 60, "%.0f deg", "Steepest ground on which trees grow", true); F("Smallest", &p.scaleMin, 0.4f, 1.5f, "%.2f x", nullptr, true); F("Largest", &p.scaleMax, 0.5f, 2, "%.2f x", nullptr, true);
            F("Draw distance", &p.scatterDistance, 300, 5000, "%.0f m", "Islands further away get no scattering"); F("Wind sway", &p.treeSway, 0, 2, "%.2f"); ImGui::Checkbox("Show plants and rocks", &p.showVegetation); if (a.r.terrain.data) ImGui::TextDisabled("%d trees and %d rocks placed", (int)a.r.terrain.data->trees.size(), (int)a.r.terrain.data->rocks.size()); ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Sky")) {
            static const struct { const char* n; float el, cl, hz; } P[] = {{"Morning", 22, 0.45f, 0.18f}, {"Noon", 62, 0.35f, 0.18f}, {"Golden", 7, 0.50f, 0.32f}, {"Dusk", -1.5f, 0.50f, 0.30f}, {"Night", -18, 0.30f, 0.25f}}; float w = (ImGui::GetContentRegionAvail().x - 4 * ImGui::GetStyle().ItemSpacing.x) / 5;
            for (int i = 0; i < 5; i++) { if (i) ImGui::SameLine(); if (ImGui::Button(P[i].n, {w, 0})) { p.sunElevation = P[i].el; p.clouds = P[i].cl; p.haze = P[i].hz; p.dayCycle = false; } }
            F("Sun elevation", &p.sunElevation, -30, 90, "%.1f deg", "The design document asks for 15 to 25 degrees"); F("Sun direction", &p.sunAzimuth, 0, 360, "%.0f deg"); F("Haze", &p.haze, 0, 1, "%.2f"); F("Clouds", &p.clouds, 0, 1, "%.2f"); ImGui::Checkbox("Day cycle (T)", &p.dayCycle); F("Day length", &p.dayLength, 20, 600, "%.0f s"); ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Render")) {
            static const char* q[] = {"Low", "Medium", "High", "Ultra"}; int ql = a.quality_; if (ImGui::Combo("Quality", &ql, q, 4)) { a.applyQuality(ql); a.autoQ_ = false; }
            F("Exposure", &p.exposure, -3, 3, "%+.1f stops"); static const char* tm[] = {"AgX, punchy", "AgX", "ACES", "None"}; ImGui::Combo("View transform", &p.tonemap, tm, 4); F("Bloom", &p.bloom, 0, 1, "%.2f"); F("Resolution", &p.renderScale, 0.4f, 2, "%.2f x"); F("Field of view", &a.cam.fov, 15, 90, "%.0f deg");
            ImGui::Checkbox("Shadows", &p.shadows); ImGui::SameLine(150 * k); ImGui::Checkbox("Reflections", &p.reflections); ImGui::Checkbox("Antialiasing", &p.fxaa); ImGui::SameLine(150 * k); ImGui::Checkbox("Wireframe", &p.wireframe);
            static const char* dv[] = {"Finished image", "Height", "Slope", "Normals", "Distance to shore", "Sand, grass, rock", "Tree cover", "Shadow cascades", "Level of detail"}; ImGui::Combo("Show (V)", &p.debugView, dv, 9);
            heading("Camera"); if (ImGui::Button("Document view (C)", {(ImGui::GetContentRegionAvail().x - 8 * k) / 2, 0})) a.key(GLFW_KEY_C, 0); tip("150 m altitude, 20 degrees down, 40 mm lens"); ImGui::SameLine(); if (ImGui::Button("Horizon view (X)", {-1, 0})) a.key(GLFW_KEY_X, 0);
            heading("Still image"); static const char* sp[] = {"Draft, 960 x 540, 64", "Final, 1920 x 1080, 256", "Best, 1920 x 1080, 512"}; ImGui::Combo("Samples", &a.stillPreset_, sp, 3); if (ImGui::Button("Render still (F12)", {-1, 0})) a.key(GLFW_KEY_F12, 0);
            heading("Scene file"); ImGui::InputText("Name", a.sceneName_, sizeof a.sceneName_); float w = (ImGui::GetContentRegionAvail().x - 2 * ImGui::GetStyle().ItemSpacing.x) / 3;
            if (ImGui::Button("Save", {w, 0})) a.key(GLFW_KEY_S, GLFW_MOD_CONTROL); ImGui::SameLine(); if (ImGui::Button("Load", {w, 0})) a.toast(a.loadScene(a.sceneName_) ? std::string("Scene loaded: ") + a.sceneName_ : std::string("No scene called ") + a.sceneName_); ImGui::SameLine();
            if (ImGui::Button("Defaults", {w, 0})) { p = Params(); a.r.terrain.clearSculpt(); a.applyQuality(a.quality_); a.regen_ = true; a.boatPlaced_ = a.cam.mode == CAM_BOAT; a.toast("Default scene restored"); } ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }
    ImGui::PopItemWidth(); ImGui::End();
    if (done) { a.regen_ = true; a.regenPreview_ = false; } else if (drag && !a.r.terrain.busy()) { a.regen_ = true; a.regenPreview_ = true; }
}
