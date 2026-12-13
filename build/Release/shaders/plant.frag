#include "common.glsl"
#include "leaf.glsl"
in vec3 vPos; in vec3 vN; in vec2 vTex; flat in float vPart; flat in float vRnd; in float vAo;
layout(location = 0) out vec4 o;
uniform float uCut;
void main() {
    bool leaf = vPart > 0.5 && vPart < 1.5;
    if (leaf && uCut > 0.5 && leafHole(vTex)) discard;
    vec3 V = normalize(uCam.xyz - vPos), N = normalize(vN), L = uLight.xyz;
    if (leaf && dot(N, V) < 0.0) N = -N;
    vec3 alb; float gloss = 0.0;
    if (leaf) { alb = mix(vec3(0.050, 0.125, 0.018), vec3(0.135, 0.205, 0.035), vRnd * 0.65 + 0.35 * vTex.y); alb = mix(alb, vec3(0.24, 0.19, 0.07), step(0.93, fract(vRnd * 13.7)) * 0.5); gloss = 0.35; }
    else if (vPart < 0.5) { float ring = sin(vTex.y * 130.0) * 0.5 + 0.5; alb = mix(vec3(0.15, 0.115, 0.08), vec3(0.20, 0.16, 0.115), ring); }
    else if (vPart < 2.5) alb = vec3(0.16, 0.12, 0.03);
    else {
        vec3 w = pow(abs(N), vec3(4.0)); w /= w.x + w.y + w.z;
        vec3 t = texture(tNoise, vPos.zy / 5.0).rgb * w.x + texture(tNoise, vPos.xz / 5.0).rgb * w.y + texture(tNoise, vPos.xy / 5.0).rgb * w.z;
        alb = mix(vec3(0.11, 0.10, 0.09), vec3(0.31, 0.275, 0.235), t.b * 0.8 + 0.2 * vRnd); alb = mix(alb, vec3(0.08, 0.115, 0.04), smoothstep(0.5, 0.65, t.r) * sat(N.y) * 0.6);
        N = normalize(N + (t - 0.5) * 0.9); alb *= 1.0 - 0.45 * smoothstep(0.9, 0.2, vPos.y - uSea.x); gloss = 0.1;
    }
    if (uStage.x < 0.5) alb = vec3(0.4);
    float sh = shadowAt(vPos, N) * cloudShadow(vPos), nl = sat(dot(N, L));
    if (leaf) nl = nl * 0.75 + 0.18;                                           // thin leaves scatter light
    vec3 c = alb * (uLightCol.rgb * nl * sh / PI + ambient(N) * vAo);
    if (leaf) c += vec3(0.20, 0.30, 0.03) * uLightCol.rgb * sh * 0.11 * pow(sat(dot(-V, L)), 3.0) * vAo;
    vec3 H = normalize(V + L); c += uLightCol.rgb * sh * gloss * 0.05 * pow(sat(dot(N, H)), 24.0);
    if (uStage.z > 0.5) c = applyFog(c, vPos);
    o = vec4(max(c, vec3(0.0)), 1.0);
}
