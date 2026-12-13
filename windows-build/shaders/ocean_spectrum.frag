// Evolves the spectrum to time t and packs the eight real fields we need into four complex ones.
uniform sampler2D tA;            // h0(k), conj(h0(-k))
uniform vec3 uL; uniform float uTime;
layout(location = 0) out vec4 o0;
layout(location = 1) out vec4 o1;
vec2 cmul(vec2 a, vec2 b) { return vec2(a.x * b.x - a.y * b.y, a.x * b.y + a.y * b.x); }
vec2 muli(vec2 a) { return vec2(-a.y, a.x); }
void main() {
    ivec2 p = ivec2(gl_FragCoord.xy); int c = p.x / 256; ivec2 n = ivec2(p.x % 256, p.y);
    vec2 k = vec2(n.x < 128 ? n.x : n.x - 256, n.y < 128 ? n.y : n.y - 256) * 6.28318531 / uL[c];
    float m = length(k);
    if (m < 1e-6) { o0 = o1 = vec4(0.0); return; }
    vec4 h0 = texelFetch(tA, p, 0);
    float w = sqrt(9.81 * m) * uTime; vec2 e = vec2(cos(w), sin(w));      // deep-water dispersion
    vec2 h = cmul(h0.xy, e) + cmul(h0.zw, vec2(e.x, -e.y)), ih = muli(h);
    vec2 u = k / m;
    vec2 dx = ih * u.x, dz = ih * u.y, sx = ih * k.x, sz = ih * k.y;
    vec2 dxx = -h * k.x * u.x, dzz = -h * k.y * u.y, dxz = -h * k.x * u.y;
    o0 = vec4(dx + muli(dz), h + muli(dxz));                              // (Dx, Dz), (height, dDx/dz)
    o1 = vec4(sx + muli(sz), dxx + muli(dzz));                            // slopes, (dDx/dx, dDz/dz)
}
