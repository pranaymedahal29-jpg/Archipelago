// Water fills the space between the lens and everything it sees.
#include "common.glsl"
uniform sampler2D tA, tSceneDepth; in vec2 vUv; layout(location = 0) out vec4 o;
void main() {
    float z = texture(tSceneDepth, vUv).r; vec4 w = uInvViewProj * vec4(vec3(vUv, z) * 2.0 - 1.0, 1.0); vec3 p = w.xyz / w.w, v = p - uCam.xyz;
    float d = z >= 1.0 ? 1e4 : length(v); v = normalize(v);
    vec2 wob = vec2(sin(vUv.y * 24.0 + uCam.w * 1.7), cos(vUv.x * 21.0 + uCam.w * 1.4)) * 0.0014;
    vec3 c = texture(tA, vUv + wob).rgb;
    vec3 T = exp(-vec3(0.11, 0.032, 0.026) / uShallow.w * d);
    float down = exp(-max(uSea.x - uCam.y, 0.0) * 0.035);
    vec3 glow = mix(uDeep.rgb * 1.8, uShallow.rgb * 0.75, sat(v.y * 0.6 + 0.45)) * (uLightCol.rgb * max(uLight.y, 0.0) * 0.16 + uAmbUp.rgb * 0.9) * down;
    // Shafts of light slanting down from the surface.
    vec2 q = uCam.xz + v.xz * 14.0 + uLight.xz * (v.y * 14.0); float sh = smoothstep(0.50, 0.78, texture(tNoise, q * 0.011 + uCam.w * 0.004).r * 0.5 + texture(tNoise, q * 0.017 - uCam.w * 0.003).b * 0.5);
    glow += uShallow.rgb * uLightCol.rgb * 0.10 * sh * sat(v.y + 0.55) * down * max(uLight.y, 0.0);
    o = vec4(c * T + glow * (1.0 - T), 1.0);
}
