// Comparison technique: a sum of 12 Gerstner waves per cascade, written in the same format as the FFT result.
uniform sampler2DArray tOceanDisp;
uniform vec4 uWaves[36]; uniform vec3 uL; uniform float uTime;
uniform int uCascade; uniform float uChop, uDecay, uDt, uFoam;
layout(location = 0) out vec4 oDisp;
layout(location = 1) out vec4 oDeriv;
void main() {
    ivec2 p = ivec2(gl_FragCoord.xy); vec2 u = (vec2(p)) / 256.0;
    vec3 D = vec3(0.0); vec4 d = vec4(0.0); float dxz = 0.0;
    for (int i = 0; i < 12; i++) {
        vec4 w = uWaves[uCascade * 12 + i]; vec2 k = w.xy * 6.28318531 / uL[uCascade]; float m = max(length(k), 1e-5); vec2 n = k / m;
        float ph = 6.28318531 * dot(w.xy, u) - sqrt(9.81 * m) * uTime + w.w, s = sin(ph), c = cos(ph);
        D += vec3(-n.x * s, c, -n.y * s) * w.z;
        d += vec4(-k * s, -k.x * n.x * c, -k.y * n.y * c) * w.z; dxz -= k.x * n.y * c * w.z;
    }
    float J = (1.0 + uChop * d.z) * (1.0 + uChop * d.w) - uChop * uChop * dxz * dxz;
    float fresh = smoothstep(0.80, 0.25, J - 0.55 * (uFoam - 0.5)) * step(0.001, uFoam), old = texelFetch(tOceanDisp, ivec3(p, uCascade), 0).a * uDecay;
    oDisp = vec4(uChop * D.x, D.y, uChop * D.z, uDecay == 0.0 ? fresh : max(old, min(fresh, old + uDt * 5.0)));
    oDeriv = vec4(d.xy, uChop * d.zw);
}
