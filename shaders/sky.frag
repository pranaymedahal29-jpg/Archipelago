#include "common.glsl"
in vec2 vUv; layout(location = 0) out vec4 o;
void main() {
    vec4 w = uInvViewProj * vec4(vUv * 2.0 - 1.0, 1.0, 1.0); vec3 d = normalize(w.xyz / w.w - uCam.xyz);
    if (uStage.z < 0.5) { o = vec4(mix(vec3(0.30, 0.33, 0.37), vec3(0.11, 0.13, 0.17), sat(d.y * 1.5 + 0.35)), 1.0); return; }
    vec3 c = skyColor(d, 1.0, 0.0);
    if (d.y < 0.0) c = applyFog(c, uCam.xyz + d * 30000.0);
    o = vec4(min(c, vec3(400.0)), 1.0);
}
