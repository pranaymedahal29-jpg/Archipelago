// Instanced trees and rocks.
#ifdef DEPTH_ONLY
#define LITE
#endif
#include "common.glsl"
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec3 aTex;            // uv, part (0 trunk, 1 frond, 2 coconut, 3 rock)
layout(location = 3) in vec4 iPos;            // position, scale
layout(location = 4) in vec4 iRot;            // yaw, random, ground normal xz
out vec3 vPos; out vec3 vN; out vec2 vTex; flat out float vPart; flat out float vRnd; out float vAo;
void main() {
    vec3 p = aPos, n = aNormal; float s = sin(iRot.x), c = cos(iRot.x); bool rock = aTex.z > 2.5;
    if (rock) { vec3 st = vec3(0.8 + 0.5 * iRot.y, 0.65 + 0.5 * fract(iRot.y * 7.3), 0.8 + 0.5 * fract(iRot.y * 3.7)); p *= st; n /= st; }
    mat2 R = mat2(c, s, -s, c); p.xz = R * p.xz; n.xz = R * n.xz;
    p *= iPos.w;
    if (rock) {                                                   // tilt to the ground, half buried
        vec3 g = normalize(vec3(iRot.z, sqrt(max(0.05, 1.0 - dot(iRot.zw, iRot.zw))), iRot.w)), tx = normalize(cross(vec3(0, 0, 1), g) + vec3(1e-4, 0, 0)), tz = cross(tx, g);
        tx = normalize(vec3(g.y, -g.x, 0.0)); tz = cross(tx, g); mat3 M = mat3(tx, g, tz); p = M * p; n = M * n;
    } else {                                                      // wind: the crown leans and flutters
        float h = max(aPos.y, 0.0) / 9.0, ph = dot(iPos.xz, vec2(0.031, 0.027)) + iRot.y * 1.5;
        float gust = sin(uCam.w * 1.1 + ph) * 0.6 + sin(uCam.w * 0.43 + ph * 0.6) * 0.8 + 0.9;
        float amp = uWind.w * uWind.z / 12.0;
        p.xz += uWind.xy * gust * 0.16 * amp * h * h;
        if (aTex.z > 0.5 && aTex.z < 1.5) p.y += sin(uCam.w * (3.1 + iRot.y) + aPos.x * 2.1 + aPos.z * 1.7 + ph * 5.0) * 0.12 * aTex.y * amp;
    }
    vPos = p + iPos.xyz; vN = n; vTex = aTex.xy; vPart = aTex.z; vRnd = iRot.y;
    vAo = rock ? smoothstep(-0.5, 0.8, aPos.y) : (aTex.z > 0.5 ? 0.45 + 0.55 * aTex.y : smoothstep(-2.0, 6.0, 9.0 - aPos.y) );
    gl_Position = uViewProj * vec4(vPos, 1.0);
    gl_ClipDistance[0] = uSea.z > 0.5 ? vPos.y - uSea.x + 0.1 : 1.0;
}
