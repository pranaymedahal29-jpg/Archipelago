#include "common.glsl"
layout(location = 0) in vec3 aPolar;         // cos, sin, ring parameter (-1 = centre)
uniform sampler2DArray tOceanDisp;
uniform sampler2D tHeight, tNormal;
out vec3 vPos; out vec2 vBase; out float vCrest; out float vAtt; out float vSwash;
#include "shore.glsl"
void main() {
    float r0 = uMisc.w, R = 45000.0, r = aPolar.z < 0.0 ? 0.0 : r0 * pow(R / r0, aPolar.z);
    vec2 xz = uCam.xz + aPolar.xy * r;
    float spacing = max(r * 0.0165, r0 * 0.02);
    vec2 uv = xz / uSea.y + 0.5;
    bool inside = all(greaterThan(uv, vec2(0.0))) && all(lessThan(uv, vec2(1.0)));
    float depth = inside ? uSea.x - textureLod(tHeight, uv, 0.0).r : 60.0;
    float att = mix(0.10, 1.0, smoothstep(0.0, 14.0, depth));      // waves lose height in the shallows
    vec3 D = vec3(0.0);
    if (uOceanL.w < 1.5) for (int c = 0; c < 3; c++) {
        float lod = max(0.0, log2(spacing * 256.0 / uOceanL[c]));   // skip waves this mesh cannot represent
        if (lod < 8.0) D += textureLod(tOceanDisp, vec3(xz / uOceanL[c] + 0.5 / 256.0, float(c)), lod).xyz;
    }
    vCrest = D.y; D *= att;
    float dist = inside ? textureLod(tNormal, uv, 0.0).a : 1500.0;
    vec2 sw = uOceanL.w < 1.5 ? shoreWave(dist, xz) * uSea.w : vec2(0.0);
    vSwash = sw.x;
    D.y += sw.x * smoothstep(120.0, 20.0, spacing * 40.0) * smoothstep(-16.0, -1.0, dist);
    if (inside) D.y -= 2.5 * smoothstep(-9.0, -22.0, dist);            // keep the sheet below dry land: no stray puddles
    if (spacing < 2.0) D.y += rippleAt(xz).r;
    vAtt = att; vBase = xz;
    vPos = vec3(xz.x + D.x, uSea.x + D.y, xz.y + D.z);
    gl_Position = uViewProj * vec4(vPos, 1.0);
}
