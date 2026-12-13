// Small shaded chart of the archipelago for the corner of the screen.
uniform sampler2D tHeight, tNormal, tForest; uniform float uSeaLevel; in vec2 vUv; layout(location = 0) out vec4 o;
void main() {
    float h = texture(tHeight, vUv).r - uSeaLevel; vec4 n = texture(tNormal, vUv); vec3 c;
    if (h < 0.0) { c = mix(vec3(0.30, 0.68, 0.70), vec3(0.06, 0.17, 0.30), smoothstep(0.0, 32.0, -h)); float q = abs(fract(-h / 10.0 - 0.5) - 0.5) / max(fwidth(h / 10.0), 1e-4); c *= 0.93 + 0.07 * clamp(q, 0.0, 1.0); }
    else { c = mix(vec3(0.90, 0.82, 0.60), vec3(0.42, 0.56, 0.27), smoothstep(2.0, 6.0, h)); c = mix(c, vec3(0.20, 0.38, 0.17), texture(tForest, vUv).r * 0.8); c = mix(c, vec3(0.62, 0.55, 0.46), smoothstep(40.0, 120.0, h) * 0.6); c *= clamp(0.95 + 0.9 * dot(n.xy, normalize(vec2(-1.0, -1.0))), 0.35, 1.4); }
    o = vec4(c, 1.0);
}
