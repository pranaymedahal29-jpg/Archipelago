// Shared by every lit shader. The block mirrors src/frame.h.
layout(std140) uniform Frame {
    mat4 uViewProj, uInvViewProj, uView;
    mat4 uShadow[4];
    vec4 uCam, uLight, uLightCol, uSun, uAmbUp, uAmbDown, uFog, uSea, uSplits, uScreen;
    vec4 uShallow, uDeep, uOceanL, uRipple, uMisc, uWind, uStage, uBrush;
};
uniform sampler2D tNoise;
uniform sampler2D tSky;
uniform sampler2DArrayShadow tShadow;

const float PI = 3.14159265;
float sat(float x) { return clamp(x, 0.0, 1.0); }
float luma(vec3 c) { return dot(c, vec3(0.2126, 0.7152, 0.0722)); }

vec2 skyUv(vec3 d) { return vec2(atan(d.z, d.x) / (2.0 * PI), sqrt(clamp(d.y, 0.0, 1.0)) * (127.0 / 128.0) + 0.5 / 128.0); }
vec3 skyBase(vec3 d) { return textureLod(tSky, skyUv(d), 0.0).rgb; }

// ---- 2D cloud layer -------------------------------------------------------------
const float CLOUD_H = 1700.0;
float cloudDensity(vec2 p, float lod) {
    p += uWind.xy * uCam.w * 6.0;
    float a = textureLod(tNoise, p / 9000.0, lod).r, b = textureLod(tNoise, p / 3300.0 + 0.37, lod).b, c = textureLod(tNoise, p / 900.0, lod).b;
    float n = a * 0.62 + b * 0.28 + c * 0.12;
    float t = mix(0.66, 0.34, uFog.w);
    return smoothstep(t, t + 0.17, n) * step(0.001, uFog.w);
}
vec4 clouds(vec3 d, float lod) {                       // premultiplied colour, alpha
    if (d.y < 0.02 || uFog.w < 0.001) return vec4(0.0);
    vec2 p = uCam.xz + d.xz / d.y * max(CLOUD_H - uCam.y, 100.0);
    lod += clamp(-log2(d.y * 4.0), 0.0, 3.0) * 0.8;                  // flatter view, coarser detail
    float den = cloudDensity(p, lod);
    if (den <= 0.0) return vec4(0.0);
    vec2 toSun = uLight.xz / max(uLight.y, 0.15);
    float shade = cloudDensity(p + toSun * 90.0, lod) * 0.6 + cloudDensity(p + toSun * 260.0, lod) * 0.4;
    float mu = dot(d, uLight.xyz);
    float silver = 0.25 * pow(sat(mu), 12.0) * (1.0 - den * 0.7);
    vec3 lit = uLightCol.rgb * (0.085 * exp(-shade * 1.9) + silver * 0.5) + uAmbUp.rgb * 0.95;
    float fade = smoothstep(0.02, 0.09, d.y);
    float al = den * 0.92 * fade;
    return vec4(mix(skyBase(vec3(d.x, max(d.y, 0.03), d.z)), lit, 0.35 + 0.65 * fade) * al, al);
}

float hash13(vec3 p) { p = fract(p * 0.1031); p += dot(p, p.zyx + 31.32); return fract((p.x + p.y) * p.z); }
vec3 stars(vec3 d) {
    vec3 q = d * 260.0, c = floor(q); float h = hash13(c);
    float s = smoothstep(0.35, 0.0, length(fract(q) - 0.5)) * step(0.988, h);
    return vec3(0.8, 0.9, 1.0) * s * (0.15 + 0.85 * pow(fract(h * 917.0), 3.0)) * 0.16;
}

// Full sky: scattering, sun or moon disc, stars, clouds.
vec3 skyColor(vec3 d, float disc, float lod) {
    vec3 c = skyBase(d);
    float night = uSun.w;
    if (night > 0.0 && disc > 0.0) c += stars(d) * night * smoothstep(0.0, 0.2, d.y);
    vec4 cl = clouds(d, lod);
    float mu = dot(d, uLight.xyz);
    float day = 1.0 - night;
    c += uLightCol.rgb * disc * smoothstep(0.99990, 0.99995, mu) * mix(1.2, 60.0, day) * step(0.0, d.y);
    c += uLightCol.rgb * (0.30 * disc * pow(sat(mu), 9000.0) + 0.012 * pow(sat(mu), 220.0) + 0.004 * pow(sat(mu), 24.0)) * mix(0.6, 1.0, day);
    return c * (1.0 - cl.a) + cl.rgb;
}

// ---- distance haze: exponential height fog, integrated analytically ---------------
vec3 applyFog(vec3 col, vec3 wp) {
    vec3 v = wp - uCam.xyz; float dist = length(v); v /= max(dist, 1e-4);
    float H = uFog.y, k = v.y / H;
    float od = uFog.x * exp(-max(uCam.y - uSea.x, 0.0) / H) * (abs(k * dist) > 1e-3 ? (1.0 - exp(-k * dist)) / k : dist);
    float a = 1.0 - exp(-od);
    vec3 fc = skyBase(normalize(vec3(v.x, max(v.y, 0.0) + 0.035, v.z)));
    fc += uLightCol.rgb * 0.010 * pow(sat(dot(v, uLight.xyz)), 10.0);
    return mix(col, fc, a);
}

// ---- cascaded shadow maps with 9-tap PCF ------------------------------------------
int shadowCascade(vec3 wp) {
    float d = length(wp - uCam.xyz);
    return d < uSplits.x ? 0 : d < uSplits.y ? 1 : d < uSplits.z ? 2 : d < uSplits.w ? 3 : 4;
}
float sampleCascade(int c, vec3 wp, vec3 n) {
    float R = uSplits[c] * uFog.z, texel = 2.0 * R / float(textureSize(tShadow, 0).x);
    vec4 p = uShadow[c] * vec4(wp + n * texel * 1.6, 1.0);
    vec3 q = p.xyz * 0.5 + 0.5;
    if (q.z > 1.0 || any(lessThan(q.xy, vec2(0.0))) || any(greaterThan(q.xy, vec2(1.0)))) return 1.0;
    vec2 ts = 1.0 / vec2(textureSize(tShadow, 0).xy);
    float s = 0.0, bias = (0.04 + texel * 0.8) / (2.0 * R + 900.0);
    for (int y = -1; y <= 1; y++) for (int x = -1; x <= 1; x++) s += texture(tShadow, vec4(q.xy + vec2(x, y) * ts * 1.1, float(c), q.z - bias));
    return s / 9.0;
}
float shadowAt(vec3 wp, vec3 n) {
    if (uMisc.z < 0.5) return 1.0;
    int c = shadowCascade(wp);
    if (c > 3) return 1.0;
    float s = sampleCascade(c, wp, n), d = length(wp - uCam.xyz), edge = uSplits[c];
    float b = smoothstep(edge * 0.88, edge, d);                  // blend into the next cascade
    if (b > 0.0) s = mix(s, c < 3 ? sampleCascade(c + 1, wp, n) : 1.0, b);
    return s;
}
float cloudShadow(vec3 wp) {
    if (uFog.w < 0.001) return 1.0;
    vec2 p = wp.xz + uLight.xz / max(uLight.y, 0.12) * (CLOUD_H - wp.y);
    return 1.0 - uLight.w * cloudDensity(p, 2.0);
}
vec3 ambient(vec3 n) { return mix(uAmbDown.rgb, uAmbUp.rgb, n.y * 0.5 + 0.5); }

// Moving web of light that waves focus on the seabed.
float caustics(vec2 p, float t) {
    float a = texture(tNoise, p * 0.021 + vec2(t * 0.006, t * 0.004)).g, b = texture(tNoise, p * 0.027 - vec2(t * 0.005, -t * 0.006) + 0.5).g;
    return pow(sat(1.0 - abs(a - b) * 6.0), 5.0);
}

uniform sampler2D tRipple;
vec4 rippleAt(vec2 xz) {
    vec2 u = (xz - uRipple.xy) / uRipple.z + 0.5;
    vec2 e = smoothstep(vec2(0.0), vec2(0.06), u) * smoothstep(vec2(0.0), vec2(0.06), 1.0 - u);
    return textureLod(tRipple, u, 0.0) * e.x * e.y;
}
