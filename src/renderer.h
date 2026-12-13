// Frame graph: shadows -> planar reflection -> opaque scene -> water -> underwater -> bloom -> AgX -> FXAA.
#pragma once
#include "boat.h"
#include "frame.h"
#include "ocean.h"
#include "sky.h"
#include "terrain.h"
#include "vegetation.h"

struct View { glm::mat4 view{1}, proj{1}; glm::vec3 pos{0}; float fovY = 0.8f, aspect = 1.6f; };
struct Brush { bool visible = false; glm::vec2 pos{0}; float radius = 60; };

class Renderer {
public:
    void initGL();
    void resize(int w, int h);                                   // internal resolution
    void renderScene(const Params& p, const View& v, float time, int stage, bool underwater, const Brush& b, glm::vec2 sunJitter = glm::vec2(0));
    void post(const Params& p, const Texture& hdr, GLuint fbo, int w, int h, bool fxaa);
    void drawMinimap(float sea);
    // Progressive still: sum many jittered samples, then resolve.
    void accumBegin(); void accumAdd(); void accumResolve(int samples);
    const Texture& resolved() const { return resolved_.color; }
    const Target& scene() const { return scene_; }
    const Texture& minimap() const { return map_.color; }
    bool savePng(const std::string& path, const Params& p, const Texture& hdr, int w, int h, bool fxaa);

    Terrain terrain; Vegetation veg; Ocean ocean; Sky sky; Boat boat; bool boatVisible = true;
    enum { T_SIM, T_SHADOW, T_REFLECT, T_SCENE, T_WATER, T_POST, T_COUNT };
    float gpuMs[T_COUNT]{}; void beginTimer(int i); void endTimer(); bool timers = false;
private:
    void createNoise();
    void setFrame(const FrameUniforms& f);
    void createShadow(int res);
    Shader sTerrain_, sTerrainDepth_, sOcean_, sSky_, sBoat_, sBoatDepth_, sDown_, sUp_, sTone_, sFxaa_, sUnder_, sAcc_, sResolve_, sMap_;
    Target scene_, copy_, reflect_, bloom_[6], bloomUp_[6], ldr_, accum_, resolved_, map_;
    Texture noise_, shadowTex_; GLuint shadowFbo_ = 0, ubo_ = 0; int shadowRes_ = 0;
    GLuint query_[2][T_COUNT]{}; bool qUsed_[2][T_COUNT]{}; int qFrame_ = 0;
};
