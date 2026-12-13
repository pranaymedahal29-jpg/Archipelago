// The uniform block shared by all shaders. Mirrors shaders/common.glsl (std140, vec4/mat4 only).
#pragma once
#include <glm/glm.hpp>
struct FrameUniforms {
    glm::mat4 viewProj, invViewProj, view;
    glm::mat4 shadow[4];
    glm::vec4 cam;        // xyz position, w time
    glm::vec4 light;      // xyz direction to the main light (sun or moon), w cloud shadow strength
    glm::vec4 lightCol;   // rgb, w day factor
    glm::vec4 sun;        // xyz true sun direction, w night factor
    glm::vec4 ambUp, ambDown;
    glm::vec4 fog;        // density, scale height, shadow sphere radius / split, cloud cover
    glm::vec4 sea;        // sea level, world size, clip plane enabled (+1 keep above), shore wave amplitude
    glm::vec4 splits;     // far distance of each shadow cascade
    glm::vec4 screen;     // w, h, 1/w, 1/h
    glm::vec4 shallow;    // rgb, clarity
    glm::vec4 deep;       // rgb, shore foam
    glm::vec4 oceanL;     // cascade lengths, technique
    glm::vec4 ripple;     // centre xz, size, unused
    glm::vec4 misc;       // terrain morph 0..1, debug view, shadows on, inner radius of the ocean grid
    glm::vec4 wind;       // direction xz, speed, tree sway
    glm::vec4 stage;      // materials on, water on, sky on, underwater camera
    glm::vec4 brush;      // xz, radius, visible
};
