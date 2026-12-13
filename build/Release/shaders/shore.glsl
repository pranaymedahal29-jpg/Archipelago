// Waves that roll towards the beach, driven by the shore distance field.
// x: height (m, before the amplitude slider), y: foam on the breaking front.
vec2 shoreWave(float dist, vec2 xz) {
    if (dist > 95.0 || dist < -25.0) return vec2(0.0);
    float n = textureLod(tNoise, xz / 260.0, 0.0).r, m = textureLod(tNoise, xz / 90.0 + 0.3, 0.0).r;
    float ph = dist / 24.0 + uCam.w / 7.5 + n * 2.6, f = fract(ph);
    float env = smoothstep(95.0, 22.0, dist) * smoothstep(0.30, 0.55, m + 0.12 * sin(uCam.w * 0.13 + n * 9.0));
    float prof = smoothstep(0.0, 0.16, f) * pow(1.0 - f, 1.6) * 1.9;          // steep front, long back
    float foam = smoothstep(0.02, 0.12, f) * exp(-max(f - 0.12, 0.0) * 5.0) * smoothstep(34.0, 12.0, dist) * env;
    float swash = 0.22 * sin(6.2832 * (uCam.w / 7.5 + n * 2.6)) * smoothstep(14.0, 0.0, dist);
    return vec2(prof * env * 0.42 + swash, foam);
}
