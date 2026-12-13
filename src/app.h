// Application state: input, cameras, presentation mode, still renderer and control panel.
#pragma once
#include "renderer.h"
#include <GLFW/glfw3.h>
#include <string>

enum CamMode { CAM_FLY = 0, CAM_ORBIT, CAM_WALK, CAM_BOAT, CAM_TOUR };
enum Quality { Q_LOW = 0, Q_MEDIUM, Q_HIGH, Q_ULTRA };

struct Camera {
    CamMode mode = CAM_FLY;
    glm::vec3 pos{0, 150, 900}, vel{0};
    float yaw = -90, pitch = -15;                   // degrees
    float fov = 50, speed = 70;
    glm::vec3 target{0}; float dist = 900;          // orbit
    float boatYaw = 0, boatPitch = 14, boatDist = 17;
    float tourT = 0, vy = 0; bool grounded = false;
    glm::vec3 forward() const;
    View view(float aspect) const;
};

struct StillJob {
    bool active = false; int w = 1920, h = 1080, samples = 256, done = 0; std::string path; double t0 = 0; float time = 0;
};

class App {
public:
    bool init(int w, int h, bool visible);
    void run();
    void shutdown();
    // Shared with the command line tools and the self-test
    void presetCamera(bool exact);                  // design document 7.5 / the same with the horizon in frame
    void setCamMode(CamMode m);
    void renderStillNow(StillJob j);                // blocking
    void warmup(float seconds);                     // advance sea, foam and boat without drawing
    bool underwater(const glm::vec3& pos) const;
    void setStage(int s);
    void applyQuality(int q);
    bool saveScene(const std::string& name); bool loadScene(const std::string& name);
    int  selfTest();
    std::string outDir(const char* sub) const;

    GLFWwindow* win = nullptr;
    Params p; Renderer r; Camera cam; StillJob still;
    float time = 20; bool paused = false;
    int stage = ST_FINAL; bool presenting = false;
    bool sculptMode = false; int brushMode = 0; float brushRadius = 60, brushStrength = 25; Brush brush;
private:
    friend void drawUi(App&);
    void update(float dt); void updateCamera(float dt); void updateSculpt(float dt);
    void frame(int w, int h); void stepStill(); void finishStill();
    void key(int k, int mods); void toast(const std::string& s);
    void requestTerrain(bool preview) { r.terrain.request(p, stage, preview); }
    void buildTour(); void sampleTour(float t, glm::vec3& pos, glm::vec3& look) const;
    void autoQuality(float dt);
    bool mouseRay(glm::vec3& o, glm::vec3& d) const;
    void animateTo(const glm::vec3& pos, float yaw, float pitch, float fov);

    std::vector<RippleSource> clicks_; glm::vec2 rippleFocus_{0};
    std::vector<glm::vec3> tourPos_, tourLook_;
    bool looking_ = false, uiVisible_ = true, help_ = false, stats_ = false, map_ = true, fullscreen_ = false, boatPlaced_ = false, firstTerrain_ = true, stroke_ = false, wantPreset_ = false, strokeDone_ = false;
    double mx_ = 0, my_ = 0; float scroll_ = 0; int winX_ = 0, winY_ = 0, winW_ = 0, winH_ = 0;
    std::string toast_; double toastUntil_ = 0; char sceneName_[64] = "my_archipelago"; std::string lastStill_;
    int quality_ = Q_HIGH; bool autoQ_ = true; float aqTime_ = 0; int aqFrames_ = 0; float fps_ = 0, frameMs_ = 0; float flattenTo_ = 0;
    int stillPreset_ = 1; bool regen_ = false, regenPreview_ = false; float uiScale_ = 1;
    float flyT_ = 1; glm::vec3 fromP_, toP_; float fromY_ = 0, toY_ = 0, fromPi_ = 0, toPi_ = 0, fromF_ = 0, toF_ = 0;
    View curView_; float stageT_ = 0;
};
void drawUi(App& a);
struct StageInfo { const char* title; const char* section; const char* text; };
extern const StageInfo kStages[ST_FINAL + 1];
