uniform sampler2D tA, tB; uniform float uExposure, uBloom, uVignette; uniform int uMode; in vec2 vUv; layout(location = 0) out vec4 o;
// AgX (Troy Sobotka), the view transform chosen in the design document; curve fit by Benjamin Wrensch.
vec3 agxCurve(vec3 x) { vec3 x2 = x * x, x4 = x2 * x2; return 15.5 * x4 * x2 - 40.14 * x4 * x + 31.96 * x4 - 6.868 * x2 * x + 0.4298 * x2 + 0.1191 * x - 0.00232; }
vec3 agx(vec3 c, bool punchy) {
    const mat3 M = mat3(0.842479062253094, 0.0423282422610123, 0.0423756549057051, 0.0784335999999992, 0.878468636469772, 0.0784336, 0.0792237451477643, 0.0791661274605434, 0.879142973793104);
    const mat3 I = mat3(1.19687900512017, -0.0528968517574562, -0.0529716355144438, -0.0980208811401368, 1.15190312990417, -0.0980434501171241, -0.0990297440797205, -0.0989611768448433, 1.15107367264116);
    c = clamp((log2(max(M * c, vec3(1e-10))) + 12.47393) / (4.026069 + 12.47393), 0.0, 1.0);
    c = agxCurve(c);
    if (punchy) { float l = dot(c, vec3(0.2126, 0.7152, 0.0722)); c = pow(max(c, 0.0), vec3(1.38)); float l2 = dot(c, vec3(0.2126, 0.7152, 0.0722)); c = l2 + 1.38 * (c - l2); }
    return clamp(I * c, 0.0, 1.0);                       // already display-encoded
}
vec3 srgb(vec3 c) { return mix(12.92 * c, 1.055 * pow(max(c, vec3(1e-5)), vec3(1.0 / 2.4)) - 0.055, step(0.0031308, c)); }
void main() {
    vec3 c = texture(tA, vUv).rgb; c = mix(c, texture(tB, vUv).rgb / 6.0, uBloom * 0.30) * uExposure;
    vec2 q = vUv - 0.5; c *= 1.0 - uVignette * dot(q, q) * 0.55;
    if (uMode == 0) c = agx(c, true); else if (uMode == 1) c = agx(c, false);
    else if (uMode == 2) c = srgb(clamp(c * (2.51 * c + 0.03) / (c * (2.43 * c + 0.59) + 0.14), 0.0, 1.0));
    else c = srgb(clamp(c, 0.0, 1.0));
    c += (fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715)))) - 0.5) / 255.0;   // dithering hides banding
    o = vec4(c, dot(c, vec3(0.299, 0.587, 0.114)));
}
