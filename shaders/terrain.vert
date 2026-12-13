#include "common.glsl"
layout(location = 0) in vec3 aGrid;          // grid x, z, skirt flag
layout(location = 1) in vec2 aChunk;
uniform sampler2D tHeight, tHeightPrev;
out vec3 vPos; out vec2 vUv;
void main() {
    vUv = (aChunk * 64.0 + aGrid.xy) / 1536.0;
    float h = textureLod(tHeight, vUv, 0.0).r;
    if (uMisc.x < 1.0) h = mix(textureLod(tHeightPrev, vUv, 0.0).r, h, smoothstep(0.0, 1.0, uMisc.x));
    vPos = vec3((vUv.x - 0.5) * uSea.y, h - aGrid.z * 12.0, (vUv.y - 0.5) * uSea.y);
    gl_Position = uViewProj * vec4(vPos, 1.0);
    gl_ClipDistance[0] = uSea.z > 0.5 ? vPos.y - uSea.x + 0.15 : 1.0;
}
