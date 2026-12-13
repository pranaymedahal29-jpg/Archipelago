// Every value the user can change. Names in the table below are used by the
// control panel, by scene files (*.scene) and by the --set command line option.
#pragma once
#include <glm/glm.hpp>
#include <string>
#include <vector>

struct Params {
    // Terrain (design document 7.2)
    int   seed = 34;
    int   islandCount = 5;
    float spacing = 950.0f;        // minimum distance between island centres, m
    float islandSize = 330.0f;     // mean radius, m
    float maxHeight = 125.0f;      // m
    float seaLevel = 0.0f;         // m
    float ruggedness = 0.7f;      // weight of the ridged layer
    float coastNoise = 0.5f;       // how irregular the coastline is
    float maskCurve = 1.35f;       // exponent of the island mask "float curve"
    float shelfDepth = 7.0f;       // depth of the flattened shallows, m
    float erosion = 0.5f;          // hydraulic erosion amount
    // Ocean (7.3)
    int   oceanTechnique = 0;      // 0 FFT, 1 Gerstner, 2 bump only
    float spatialSize = 200.0f;    // m
    float windSpeed = 12.0f;       // m/s
    float windDir = 35.0f;         // degrees
    float choppiness = 1.0f;
    float waveScale = 0.42f;       // 1 = fully developed open sea
    float foam = 0.5f;
    float shoreFoam = 0.75f;
    float clarity = 1.0f;
    glm::vec3 shallowColor{0.055f, 0.42f, 0.40f};
    glm::vec3 deepColor{0.004f, 0.038f, 0.078f};
    // Scattering (7.4)
    float treeDensity = 0.7f;
    float rockDensity = 0.5f;
    float treeMinHeight = 3.0f;    // m above the sea
    float treeMaxSlope = 35.0f;    // degrees
    float scaleMin = 0.8f, scaleMax = 1.2f;
    float scatterDistance = 2600.0f; // islands further away than this get no scattering
    float treeSway = 0.6f;
    // Sky (7.5)
    float sunElevation = 22.0f;    // degrees
    float sunAzimuth = 130.0f;     // degrees
    float haze = 0.18f;
    float clouds = 0.5f;
    bool  dayCycle = false;
    float dayLength = 120.0f;      // seconds for a full day
    // Render (7.6)
    float exposure = 0.0f;         // stops on top of the automatic exposure
    int   tonemap = 0;             // 0 AgX punchy, 1 AgX neutral, 2 ACES, 3 none
    float bloom = 0.35f;
    float renderScale = 1.0f;
    int   shadowRes = 2048;
    bool  shadows = true;
    bool  reflections = true;
    bool  fxaa = true;
    bool  showWater = true;
    bool  showVegetation = true;
    bool  wireframe = false;
    int   debugView = 0;
};

struct ParamDesc {
    enum Type { Int, Float, Bool, Color } type;
    const char* name; void* ptr; float lo, hi;
};
std::vector<ParamDesc> describe(Params& p);
bool setParam(Params& p, const std::string& name, const std::string& value);  // clamps to the valid range
bool saveParams(Params& p, const std::string& path);
bool loadParams(Params& p, const std::string& path);
