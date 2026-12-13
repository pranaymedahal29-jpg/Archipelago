// One radix-2 Stockham pass of the inverse FFT. Three 256 x 256 tiles sit side by side.
uniform sampler2D tA, tB; uniform int uNs, uAxis;
layout(location = 0) out vec4 o0;
layout(location = 1) out vec4 o1;
vec4 tw(vec4 v, vec2 w) { return vec4(v.x * w.x - v.y * w.y, v.x * w.y + v.y * w.x, v.z * w.x - v.w * w.y, v.z * w.y + v.w * w.x); }
void main() {
    ivec2 p = ivec2(gl_FragCoord.xy), base = ivec2(p.x / 256 * 256, 0), q = p - base;
    int i = uAxis == 0 ? q.x : q.y, r = i % (2 * uNs), j = i / (2 * uNs) * uNs + r % uNs;
    float a = 6.28318531 * float(r) / float(2 * uNs); vec2 w = vec2(cos(a), sin(a));
    ivec2 a0 = base + (uAxis == 0 ? ivec2(j, q.y) : ivec2(q.x, j)), a1 = a0 + (uAxis == 0 ? ivec2(128, 0) : ivec2(0, 128));
    o0 = texelFetch(tA, a0, 0) + tw(texelFetch(tA, a1, 0), w);
    o1 = texelFetch(tB, a0, 0) + tw(texelFetch(tB, a1, 0), w);
}
