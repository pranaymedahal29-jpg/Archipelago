// Adds one jittered sample to the running sum of the still renderer.
uniform sampler2D tA; in vec2 vUv; layout(location = 0) out vec4 o;
void main() { o = vec4(min(texture(tA, vUv).rgb, vec3(60.0)), 1.0); }
