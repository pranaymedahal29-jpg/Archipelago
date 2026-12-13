uniform sampler2D tA; uniform vec2 uTexel; in vec2 vUv; layout(location = 0) out vec4 o;
vec3 s(float x, float y) { return textureLod(tA, vUv + vec2(x, y) * uTexel, 0.0).rgb; }
void main() { o = vec4((s(-1, -1) + s(1, -1) + s(-1, 1) + s(1, 1) + 2.0 * (s(0, -1) + s(0, 1) + s(-1, 0) + s(1, 0)) + 4.0 * s(0, 0)) / 16.0, 1.0); }
