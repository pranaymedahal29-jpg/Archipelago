// Local water simulation around the camera or boat: 2D wave equation plus advected foam.
uniform sampler2D tA; uniform sampler2D tHeight;
uniform vec2 uCenter, uShift; uniform float uSize, uSea, uStep;
uniform int uCount; uniform vec4 uSrc[8], uSrcFoam[8];
in vec2 vUv; layout(location = 0) out vec4 o;
vec4 at(ivec2 p) { return any(lessThan(p, ivec2(0))) || any(greaterThanEqual(p, ivec2(512))) ? vec4(0.0) : texelFetch(tA, p, 0); }
void main() {
    ivec2 p = ivec2(gl_FragCoord.xy) + ivec2(uShift);
    vec4 c = at(p), l = at(p - ivec2(1, 0)), r = at(p + ivec2(1, 0)), d = at(p - ivec2(0, 1)), u = at(p + ivec2(0, 1));
    if (uStep < 0.5) { o = c; return; }
    vec2 xz = uCenter + (vUv - 0.5) * uSize;
    float k = 0.045;                                             // (c dt / dx)^2, stable below 0.5
    float h = (2.0 * c.r - c.g + k * (l.r + r.r + d.r + u.r - 4.0 * c.r)) , foam = mix(c.b, 0.25 * (l.b + r.b + d.b + u.b), 0.12) * 0.9935;
    h = mix(h, c.r, 0.004) * 0.9945;
    for (int i = 0; i < uCount; i++) {
        float f = exp(-dot(xz - uSrc[i].xy, xz - uSrc[i].xy) / (uSrc[i].z * uSrc[i].z));
        h += uSrc[i].w * f; foam = max(foam, uSrcFoam[i].x * f);
    }
    float depth = uSea - texture(tHeight, xz / 3000.0 + 0.5).r;
    float wet = smoothstep(-0.2, 0.8, depth);
    vec2 e = smoothstep(vec2(0.0), vec2(0.05), vUv) * smoothstep(vec2(0.0), vec2(0.05), 1.0 - vUv);
    h *= wet * mix(0.96, 1.0, e.x * e.y);                        // shores and borders absorb
    o = vec4(clamp(h, -1.5, 1.5), c.r * wet, clamp(foam * wet, 0.0, 1.0), 1.0);
}
