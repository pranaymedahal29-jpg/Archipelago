// Cuts leaflets out of a frond strip. uv.x runs across (-1..1), uv.y from the stem to the tip.
bool leafHole(vec2 uv) {
    float x = abs(uv.x), w = 1.0;
    if (x < 0.05) return false;                           // the midrib
    float f = fract(uv.y * 22.0 - x * 2.2);               // slanted leaflets
    float half_ = 0.43 * (1.0 - smoothstep(0.55, 1.0, x) * 0.85);
    return abs(f - 0.5) > half_ || x > w;
}
