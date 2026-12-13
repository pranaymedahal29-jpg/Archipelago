#include "common.glsl"
in vec3 vPos; in vec3 vN; in vec4 vCol; layout(location = 0) out vec4 o;
void main() {
    vec3 V = normalize(uCam.xyz - vPos), N = normalize(vN), L = uLight.xyz; if (dot(N, V) < 0.0) N = -N;
    float sh = shadowAt(vPos, N) * cloudShadow(vPos); vec3 H = normalize(V + L);
    vec3 c = vCol.rgb * (uLightCol.rgb * sat(dot(N, L)) * sh / PI + ambient(N));
    float F = 0.04 + 0.96 * pow(1.0 - sat(dot(N, V)), 5.0); vec3 R = reflect(-V, N); R.y = abs(R.y);
    c += vCol.a * (F * skyBase(R) + uLightCol.rgb * sh * 0.25 * pow(sat(dot(N, H)), 90.0));
    c += vCol.rgb * step(1.5, vCol.a) * (0.5 + 6.0 * uSun.w);                   // navigation lamps
    if (uStage.z > 0.5) c = applyFog(c, vPos);
    o = vec4(c, 1.0);
}
