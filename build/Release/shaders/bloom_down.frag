uniform sampler2D tA; uniform vec2 uTexel; uniform float uFirst; in vec2 vUv; layout(location = 0) out vec4 o;
vec3 s(vec2 d) { vec3 c = textureLod(tA, vUv + d * uTexel, 0.0).rgb; return uFirst > 0.5 ? c / (1.0 + max(c.r, max(c.g, c.b)) * 0.02) : c; }
void main() { o = vec4((s(vec2(-1, -1)) + s(vec2(1, -1)) + s(vec2(-1, 1)) + s(vec2(1, 1))) * 0.125 + s(vec2(0)) * 0.5, 1.0); }
