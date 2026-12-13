uniform sampler2D tA; uniform float uScale; in vec2 vUv; layout(location = 0) out vec4 o;
void main() { o = vec4(texture(tA, vUv).rgb * uScale, 1.0); }
