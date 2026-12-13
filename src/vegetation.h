// One palm asset and one rock asset, drawn with GPU instancing and three levels of detail.
#pragma once
#include "terrain.h"
class Vegetation {
public:
    void initGL();
    // Picks visible instances and draws them. depthOnly selects the shadow variant of the shader.
    void draw(const TerrainData& d, const Params& p, const glm::mat4& viewProj, glm::vec3 eye, bool depthOnly, int minLod, float maxDist, bool wire = false);
    int drawnTrees = 0, drawnRocks = 0, drawnTris = 0;
private:
    Shader lit_, depth_;
    Mesh palm_[3], rock_[2]; GLuint stream_ = 0;
    std::vector<Instance> lists_[5];
};
