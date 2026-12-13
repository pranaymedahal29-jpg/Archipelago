// Drivable boat: procedural mesh and a small buoyancy model that samples the FFT waves at the hull.
#pragma once
#include "ocean.h"
#include "terrain.h"
class Boat {
public:
    void initGL();
    void reset(glm::vec3 near_, const Terrain& t, float sea);      // places the boat in open water close to a point
    void update(float dt, float throttle, float steer, const Ocean& o, const Terrain& t, float sea);
    void draw(const Shader& s) const;
    void wake(std::vector<RippleSource>& out) const;
    glm::mat4 model() const;
    glm::vec3 forward() const { return {std::cos(heading), 0, std::sin(heading)}; }
    static float waveAt(glm::vec2 p, const Ocean& o, const Terrain& t, float sea);
    glm::vec3 pos{0}; float heading = 0, speed = 0, pitch = 0, roll = 0; bool aground = false;
private:
    float vy_ = 0, vp_ = 0, vr_ = 0, turn_ = 0; Mesh mesh_;
};
