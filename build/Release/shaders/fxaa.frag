// Compact FXAA: finds edges from luma (stored in alpha) and blends along them.
uniform sampler2D tA; uniform vec2 uTexel; uniform float uOn; in vec2 vUv; layout(location = 0) out vec4 o;
void main() {
    vec4 m = texture(tA, vUv); if (uOn < 0.5) { o = vec4(m.rgb, 1.0); return; }
    float nw = texture(tA, vUv + vec2(-1, -1) * uTexel).a, ne = texture(tA, vUv + vec2(1, -1) * uTexel).a, sw = texture(tA, vUv + vec2(-1, 1) * uTexel).a, se = texture(tA, vUv + vec2(1, 1) * uTexel).a;
    float lo = min(m.a, min(min(nw, ne), min(sw, se))), hi = max(m.a, max(max(nw, ne), max(sw, se)));
    if (hi - lo < max(0.04, hi * 0.11)) { o = vec4(m.rgb, 1.0); return; }
    vec2 d = vec2(-((nw + ne) - (sw + se)), (nw + sw) - (ne + se));
    d = clamp(d / (min(abs(d.x), abs(d.y)) + max((nw + ne + sw + se) * 0.03125, 0.0078125)), -8.0, 8.0) * uTexel;
    vec3 a = 0.5 * (texture(tA, vUv + d * (1.0 / 3.0 - 0.5)).rgb + texture(tA, vUv + d * (2.0 / 3.0 - 0.5)).rgb);
    vec3 b = a * 0.5 + 0.25 * (texture(tA, vUv - d * 0.5).rgb + texture(tA, vUv + d * 0.5).rgb);
    float lb = dot(b, vec3(0.299, 0.587, 0.114)); o = vec4(lb < lo || lb > hi ? a : b, 1.0);
}
