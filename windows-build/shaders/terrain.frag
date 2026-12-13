#include "common.glsl"
uniform sampler2D tNormal, tNormalPrev, tForest;
uniform float uLod;
in vec3 vPos; in vec2 vUv; layout(location = 0) out vec4 o;

vec4 nz(vec2 p) { return texture(tNoise, p); }
vec3 triNoise(vec3 p, vec3 n) {                      // triplanar projection: no stretching on cliffs
    vec3 w = pow(abs(n), vec3(4.0)); w /= w.x + w.y + w.z;
    return nz(p.zy).rgb * w.x + nz(p.xz).rgb * w.y + nz(p.xy).rgb * w.z;
}
vec3 ramp(float t) {                                 // elevation colours for the height view
    vec3 c = mix(vec3(0.02, 0.07, 0.25), vec3(0.10, 0.50, 0.62), smoothstep(-60.0, 0.0, t));
    c = mix(c, vec3(0.85, 0.78, 0.50), smoothstep(-0.2, 0.2, t)); c = mix(c, vec3(0.22, 0.50, 0.16), smoothstep(3.0, 12.0, t));
    c = mix(c, vec3(0.45, 0.32, 0.20), smoothstep(45.0, 95.0, t)); return mix(c, vec3(0.95), smoothstep(110.0, 160.0, t));
}
void main() {
    vec4 nd = texture(tNormal, vUv);
    if (uMisc.x < 1.0) nd = mix(texture(tNormalPrev, vUv), nd, smoothstep(0.0, 1.0, uMisc.x));
    vec3 N = normalize(vec3(nd.x, sqrt(max(0.02, 1.0 - dot(nd.xy, nd.xy))), nd.y));
    float ao = nd.z, shore = nd.w, h = vPos.y - uSea.x, dist = length(vPos - uCam.xyz);
    float big = nz(vPos.xz / 420.0).r, mid = nz(vPos.xz / 61.0).b, fine = nz(vPos.xz / 7.0).b;

    // Material weights from height and slope (7.3): sand low, grass on gentle slopes, rock on steep ones.
    float slopeDeg = degrees(acos(clamp(N.y, 0.0, 1.0)));
    float rock = smoothstep(31.0, 43.0, slopeDeg + (mid - 0.5) * 22.0 + (fine - 0.5) * 6.0);
    rock = max(rock, smoothstep(0.75, 1.1, h / 150.0 + (mid - 0.5) * 0.8) * 0.7);
    float sand = 1.0 - smoothstep(2.2, 4.6, h + (mid - 0.5) * 4.0);
    sand *= 1.0 - smoothstep(28.0, 40.0, slopeDeg);
    if (h < 0.0) rock = smoothstep(26.0, 38.0, slopeDeg + (mid - 0.5) * 20.0);
    float grass = (1.0 - sand) * (1.0 - rock);

    int dbg = int(uMisc.y + 0.5);
    if (dbg > 0) {
        vec3 c = vec3(0.0);
        if (dbg == 1) { c = ramp(h); float q = abs(fract(h / 10.0 - 0.5) - 0.5) / fwidth(h / 10.0); c *= 0.45 + 0.55 * sat(q); }
        else if (dbg == 2) { float s = slopeDeg / 60.0; c = mix(mix(vec3(0.05, 0.25, 0.55), vec3(0.95, 0.85, 0.25), sat(s * 2.0)), vec3(0.85, 0.12, 0.10), sat(s * 2.0 - 1.0)); }
        else if (dbg == 3) c = N.xzy * 0.5 + 0.5;
        else if (dbg == 4) { float s = shore; c = mix(s > 0.0 ? vec3(0.10, 0.45, 0.85) : vec3(0.90, 0.55, 0.15), vec3(0.02), sat(abs(s) / 400.0)); c *= 0.6 + 0.4 * step(0.12, fract(abs(s) / 25.0)); if (abs(s) < 2.0) c = vec3(1.0); }
        else if (dbg == 5) c = vec3(0.80, 0.62, 0.30) * sand + vec3(0.10, 0.36, 0.10) * grass + vec3(0.24, 0.24, 0.30) * (1.0 - sand) * rock;
        else if (dbg == 6) c = mix(vec3(0.12), vec3(0.1, 0.85, 0.3), texture(tForest, vUv).r);
        else if (dbg == 7) { int k = shadowCascade(vPos); c = (k == 0 ? vec3(0.9, 0.3, 0.3) : k == 1 ? vec3(0.3, 0.9, 0.3) : k == 2 ? vec3(0.3, 0.4, 0.95) : k == 3 ? vec3(0.9, 0.85, 0.3) : vec3(0.4)) * (0.25 + 0.75 * shadowAt(vPos, N)); }
        else { float L = uLod; c = L < 0.5 ? vec3(0.9, 0.25, 0.2) : L < 1.5 ? vec3(0.95, 0.65, 0.2) : L < 2.5 ? vec3(0.4, 0.8, 0.3) : L < 3.5 ? vec3(0.2, 0.6, 0.85) : vec3(0.5, 0.35, 0.8); c *= 0.35 + 0.65 * N.y * N.y; }
        o = vec4(c, 1.0); return;
    }

    // Detail normal from the procedural noise texture, fading out with distance.
    float nearW = exp(-dist / 260.0), nearF = exp(-dist / 45.0);
    vec3 tri = triNoise(vPos / 23.0, N), tri2 = triNoise(vPos / 4.1, N);
    float e = 0.004;
    vec2 dm = vec2(nz(vPos.xz / 23.0 + vec2(e, 0)).b - nz(vPos.xz / 23.0).b, nz(vPos.xz / 23.0 + vec2(0, e)).b - nz(vPos.xz / 23.0).b);
    vec2 df = vec2(nz(vPos.xz / 3.7 + vec2(e, 0)).b - nz(vPos.xz / 3.7).b, nz(vPos.xz / 3.7 + vec2(0, e)).b - nz(vPos.xz / 3.7).b);
    float bump = mix(0.8, 3.2, rock) * (1.0 - 0.6 * sand);
    vec3 Nd = normalize(N - vec3(dm.x, 0.0, dm.y) * bump * 2.2 * nearW - vec3(df.x, 0.0, df.y) * bump * 1.3 * nearF);

    // Wind ripples and grain on dry sand, visible on foot.
    float wr = (vPos.x * 0.62 + vPos.z * 0.78) * 9.0 + nz(vPos.xz / 9.0).r * 26.0;
    Nd = normalize(Nd + vec3(0.62, 0.0, 0.78) * cos(wr) * 0.17 * sand * exp(-dist / 22.0) * smoothstep(0.8, 1.8, h));
    float grain = mix(1.0, 0.80 + 0.40 * nz(vPos.xz * 1.7).b, exp(-dist / 14.0)) * mix(1.0, 0.86 + 0.28 * nz(vPos.xz / 2.3).r, exp(-dist / 60.0));
    vec3 cSand = grain * mix(vec3(0.58, 0.46, 0.29), vec3(0.74, 0.63, 0.44), mid) * (0.90 + 0.2 * mix(0.5, tri2.b, nearF));
    vec3 cGrass = mix(vec3(0.054, 0.094, 0.022), vec3(0.135, 0.155, 0.048), smoothstep(0.35, 0.68, big * 0.6 + mid * 0.4));
    cGrass = mix(cGrass, vec3(0.185, 0.165, 0.065), smoothstep(0.55, 0.78, mid * 0.7 + h / 400.0)) * (0.72 + 0.56 * mix(0.5, tri2.b, 0.35 + 0.65 * nearF));
    float strata = nz(vec2(vPos.y / 26.0 + tri.r * 0.4, big)).b;
    vec3 cRock = mix(vec3(0.115, 0.105, 0.095), vec3(0.30, 0.265, 0.225), 0.55 * tri.b + 0.45 * strata) * (0.70 + 0.6 * tri2.b);
    cRock = mix(cRock, vec3(0.09, 0.125, 0.045), 0.45 * smoothstep(0.45, 0.65, tri.r) * smoothstep(0.55, 0.8, N.y));   // moss
    float forest = texture(tForest, vUv).r;                             // ground under trees and distant canopy
    cGrass = mix(cGrass, vec3(0.032, 0.066, 0.014), forest * 0.75);
    vec3 alb = mix(mix(cGrass, cRock, rock), cSand * (1.0 - 0.45 * rock), sand);

    float uw = smoothstep(0.1, -0.5, h);                                 // below the surface
    if (uw > 0.0) {
        float reef = smoothstep(0.50, 0.62, nz(vPos.xz / 420.0 + 0.2).b * 0.65 + mid * 0.35) * smoothstep(-0.8, -3.0, h);
        vec3 bed = mix(cSand * 0.95, vec3(0.085, 0.095, 0.050) * (0.7 + 0.8 * fine), reef * 0.85);
        bed = mix(bed, cRock * 0.8, rock);
        bed *= 1.0 - 0.06 * sin((vPos.x * 0.8 + vPos.z * 0.5) * 3.0 + mid * 14.0) * nearF;   // sand ripples
        alb = mix(alb, bed, uw);
    }
    // The band the waves wash over stays wet and dark.
    float wet = smoothstep(1.1, 0.15, h + (mid - 0.5) * 0.5) * (1.0 - uw);
    alb *= 1.0 - 0.45 * wet;

    if (uStage.x < 0.5) { alb = vec3(0.42, 0.41, 0.39); wet = 0.0; Nd = N; }
    vec3 V = normalize(uCam.xyz - vPos), L = uLight.xyz, Hh = normalize(L + V);
    float nl = sat(dot(Nd, L)) * smoothstep(-0.05, 0.12, dot(N, L));
    float sh = nl > 0.0 ? shadowAt(vPos, N) * cloudShadow(vPos) : 0.0;
    vec3 sunL = uLightCol.rgb * nl * sh;
    if (h < 0.0 && uStage.y > 0.5) sunL *= 0.75 + 1.7 * caustics(vPos.xz, uCam.w) * exp(h * 0.16) * smoothstep(0.0, -0.8, h) * exp(-dist / 500.0);
    vec3 bounce = uLightCol.rgb * sat(L.y) * 0.045 * (1.0 - N.y * 0.6) * vec3(1.0, 0.9, 0.7);
    vec3 c = alb * (sunL / PI + (ambient(Nd) + bounce) * ao);
    c += wet * uLightCol.rgb * sh * 0.05 * pow(sat(dot(Nd, Hh)), 60.0) + wet * 0.10 * skyBase(reflect(-V, N)) * pow(1.0 - sat(dot(N, V)), 3.0);

    if (uStage.y < 0.5) {                                                 // build-up mode: grid lines on the bare mesh
        vec2 g = abs(fract(vPos.xz / 31.25 - 0.5) - 0.5) / fwidth(vPos.xz / 31.25);
        c *= 1.0 - 0.30 * (1.0 - sat(min(g.x, g.y))) * exp(-dist / 1800.0) * (1.0 - uStage.x);
    }
    if (uBrush.w > 0.5) {
        float r = distance(vPos.xz, uBrush.xy), w = fwidth(r) * 1.6;
        c = mix(c, vec3(6.0, 3.2, 0.6) * max(luma(uLightCol.rgb + uAmbUp.rgb) * 0.05, 0.02), 0.85 * (1.0 - sat(abs(r - uBrush.z) / max(w, 0.2))) + 0.10 * step(r, uBrush.z));
    }
    if (uStage.z > 0.5) c = applyFog(c, vPos);
    o = vec4(max(c, vec3(0.0)), 1.0);
}
