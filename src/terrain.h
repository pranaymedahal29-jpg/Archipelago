// Procedural island terrain: point-based island mask x layered noise, hydraulic
// erosion, shallows, shore distance field, sculpt layer and rule-based scattering.
#pragma once
#include "gl_util.h"
#include "params.h"
#include <atomic>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <thread>

constexpr float WORLD = 3000.0f;            // the terrain covers 3 x 3 km
constexpr int   TERRAIN_RES = 1536;         // height samples per side

// How much of the pipeline is active (the "build-up" presentation mode).
enum BuildStage { ST_GRID = 0, ST_MASK, ST_LARGE, ST_RIDGED, ST_FULL, ST_MATERIAL, ST_OCEAN, ST_SCATTER, ST_FINAL };

struct Island { glm::vec2 pos; float radius; };

struct Instance {                            // one tree or rock, 32 bytes
    glm::vec3 pos; float scale;
    float yaw, rnd, nx, nz;                  // nx,nz: ground normal, so rocks sit flush
};

struct ScatterTile { glm::vec3 lo, hi; int first[2], count[2]; };   // [0] trees, [1] rocks

struct TerrainData {
    int n = 0;                               // samples per side
    std::vector<float> h;                    // elevation, m
    std::vector<glm::vec4> nrm;              // normal.x, normal.z, ambient occlusion, distance to shore (+ = water)
    std::vector<unsigned char> forest;       // tree cover, 512 x 512
    std::vector<Island> islands;
    std::vector<Instance> trees, rocks;
    std::vector<ScatterTile> tiles;
    float genMs = 0; bool preview = false; int version = 0;
    float sample(float x, float z) const;    // bilinear elevation at a world position
    glm::vec3 normalAt(float x, float z) const;
};

class TerrainGenerator {
public:
    using Sculpt = std::vector<float>;
    // Runs the complete pipeline. n = resolution, preview skips erosion and scattering.
    std::shared_ptr<TerrainData> generate(const Params& p, int stage, const Sculpt& sculpt, int n, bool preview);
    static std::vector<Island> placeIslands(const Params& p);
    static void computeNormals(TerrainData& d, int x0, int z0, int x1, int z1);
    static void distanceToShore(const TerrainData& d, float sea, std::vector<float>& out, int& res);
private:
    void procedural(const Params& p, int stage, int n, bool erode, const std::vector<Island>& isl, std::vector<float>& h);
    std::vector<float> cache_; std::string cacheKey_;
};

class Terrain {
public:
    Terrain(); ~Terrain();
    void initGL();
    void request(const Params& p, int stage, bool preview);      // asynchronous
    std::shared_ptr<TerrainData> generateNow(const Params& p, int stage);
    bool poll(bool morph);                    // true when new data was uploaded
    void tick(float dt) { if (blend < 1) blend = glm::min(1.0f, blend + dt / 1.4f); }
    bool busy() const { return busy_; }
    void bind() const;
    // Draws every visible chunk. The current program must be a terrain program.
    void draw(const glm::mat4& viewProj, glm::vec3 lodCenter, float lodBias, bool lodColors, const Shader& s);
    // Sculpting. mode: 0 raise, 1 lower, 2 smooth, 3 flatten
    void sculptAt(glm::vec2 c, float radius, float strength, int mode, float flattenTo);
    void clearSculpt();
    bool hasSculpt() const;
    bool saveSculpt(const std::string& path) const; bool loadSculpt(const std::string& path);
    bool raycast(glm::vec3 o, glm::vec3 d, float maxT, glm::vec3& hit) const;
    float height(float x, float z) const { return data ? data->sample(x, z) : -60.0f; }

    std::shared_ptr<TerrainData> data;
    float blend = 1;                          // 0..1 morph from the previous terrain to the current one
    int drawnChunks = 0, drawnTris = 0;
    int sculptVersion = 0;
private:
    void upload(std::shared_ptr<TerrainData> d, bool morph);
    void updateChunkBounds(int x0, int z0, int x1, int z1);
    void worker();
    Texture tH_[2], tN_[2], tForest_; int cur_ = 0;
    GLuint vao_[5]{}, vbo_ = 0, ibo_[5]{}, inst_ = 0; int idx_[5]{};
    std::vector<glm::vec2> bounds_;           // min/max height of every chunk
    std::vector<float> sculpt_;
    TerrainGenerator gen_;
    std::thread th_; std::mutex m_; std::condition_variable cv_; bool quit_ = false, hasJob_ = false;
    std::atomic<bool> busy_{false};
    struct Job { Params p; int stage; bool preview; std::vector<float> sculpt; int version; } job_;
    std::shared_ptr<TerrainData> result_;
};
