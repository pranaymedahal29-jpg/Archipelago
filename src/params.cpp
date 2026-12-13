#include "params.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>

std::vector<ParamDesc> describe(Params& p) {
    using P = ParamDesc;
#define F(n, a, b) P{P::Float, #n, &p.n, a, b}
#define I(n, a, b) P{P::Int, #n, &p.n, a, b}
#define B(n) P{P::Bool, #n, &p.n, 0, 1}
#define C(n) P{P::Color, #n, &p.n, 0, 1}
    return {
        I(seed, 0, 999999), I(islandCount, 3, 5), F(spacing, 500, 1200), F(islandSize, 180, 450), F(maxHeight, 40, 220),
        F(seaLevel, -10, 25), F(ruggedness, 0, 1), F(coastNoise, 0, 1), F(maskCurve, 0.6f, 2.5f), F(shelfDepth, 2, 20), F(erosion, 0, 1),
        I(oceanTechnique, 0, 2), F(spatialSize, 80, 400), F(windSpeed, 2, 25), F(windDir, 0, 360), F(choppiness, 0, 1.6f),
        F(waveScale, 0, 1.2f), F(foam, 0, 1), F(shoreFoam, 0, 1), F(clarity, 0.3f, 2.5f), C(shallowColor), C(deepColor),
        F(treeDensity, 0, 1), F(rockDensity, 0, 1), F(treeMinHeight, 0, 30), F(treeMaxSlope, 5, 60), F(scaleMin, 0.4f, 1.5f), F(scaleMax, 0.5f, 2.0f),
        F(scatterDistance, 300, 5000), F(treeSway, 0, 2),
        F(sunElevation, -30, 90), F(sunAzimuth, 0, 360), F(haze, 0, 1), F(clouds, 0, 1), B(dayCycle), F(dayLength, 20, 600),
        F(exposure, -3, 3), I(tonemap, 0, 3), F(bloom, 0, 1), F(renderScale, 0.4f, 2), I(shadowRes, 512, 4096), B(shadows), B(reflections),
        B(fxaa), B(showWater), B(showVegetation), B(wireframe), I(debugView, 0, 8)};
#undef F
#undef I
#undef B
#undef C
}

bool setParam(Params& p, const std::string& name, const std::string& value) {
    for (auto& d : describe(p)) {
        if (name != d.name) continue;
        std::istringstream s(value);
        s.imbue(std::locale::classic());
        if (d.type == ParamDesc::Color) {
            glm::vec3 v; char c;
            if (!(s >> v.x >> c >> v.y >> c >> v.z)) return false;
            *(glm::vec3*)d.ptr = glm::clamp(v, 0.0f, 1.0f);
            return true;
        }
        float v;
        if (!(s >> v)) return false;
        v = std::min(std::max(v, d.lo), d.hi);
        if (d.type == ParamDesc::Int) *(int*)d.ptr = (int)std::lround(v);
        else if (d.type == ParamDesc::Bool) *(bool*)d.ptr = v > 0.5f;
        else *(float*)d.ptr = v;
        return true;
    }
    return false;
}

bool saveParams(Params& p, const std::string& path) {
    std::ofstream f(std::filesystem::u8path(path));
    if (!f) return false;
    f.imbue(std::locale::classic());
    f << "# Archipelago scene file. One name=value per line.\n";
    f.precision(9);
    for (auto& d : describe(p)) {
        f << d.name << "=";
        if (d.type == ParamDesc::Int) f << *(int*)d.ptr;
        else if (d.type == ParamDesc::Bool) f << (*(bool*)d.ptr ? 1 : 0);
        else if (d.type == ParamDesc::Float) f << *(float*)d.ptr;
        else { auto v = *(glm::vec3*)d.ptr; f << v.x << "," << v.y << "," << v.z; }
        f << "\n";
    }
    return (bool)f;
}

bool loadParams(Params& p, const std::string& path) {
    std::ifstream f(std::filesystem::u8path(path));
    if (!f) return false;
    std::string line;
    while (std::getline(f, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        size_t e = line.find('=');
        if (line.empty() || line[0] == '#' || e == std::string::npos) continue;
        setParam(p, line.substr(0, e), line.substr(e + 1));
    }
    return true;
}
