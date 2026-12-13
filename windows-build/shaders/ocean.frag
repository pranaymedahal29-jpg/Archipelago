#include "common.glsl"
uniform sampler2DArray tOceanDisp, tOceanDeriv;
uniform sampler2D tSceneColor, tSceneDepth, tReflect, tNormal;
uniform sampler2D tHeight;
uniform float uUseReflect;
in vec3 vPos; in vec2 vBase; in float vCrest; in float vAtt; in float vSwash;
layout(location = 0) out vec4 o;
#include "shore.glsl"
vec3 worldAt(vec2 uv, float z) { vec4 p = uInvViewProj * vec4(vec3(uv, z) * 2.0 - 1.0, 1.0); return p.xyz / p.w; }

void main() {
    vec3 toCam = uCam.xyz - vPos; float dist = length(toCam); vec3 V = toCam / dist;
    // ---- surface normal from the analytic derivatives of all cascades
    vec4 d = vec4(0.0); float crestFoam = 0.0, lost = 0.0;
    for (int c = 0; c < 3; c++) {
        vec3 q = vec3(vBase / uOceanL[c] + 0.5 / 256.0, float(c));
        float f = c == 2 ? exp(-dist / 900.0) : 1.0;
        d += texture(tOceanDeriv, q) * vec4(f);
        crestFoam += texture(tOceanDisp, q).a * (c == 2 ? 0.35 * f : 1.0);
    }
    float bumpOnly = step(1.5, uOceanL.w);
    float att = mix(vAtt, 1.0, 0.25);
    vec2 slope = vec2(d.x / (1.0 + d.z * (1.0 - bumpOnly)), d.y / (1.0 + d.w * (1.0 - bumpOnly))) * att;
    vec4 rip = rippleAt(vBase);
    { float e = uRipple.z / 512.0; slope += vec2(rippleAt(vBase + vec2(e, 0.0)).r - rippleAt(vBase - vec2(e, 0.0)).r, rippleAt(vBase + vec2(0.0, e)).r - rippleAt(vBase - vec2(0.0, e)).r) / (2.0 * e); }
    slope += (texture(tNoise, vBase / 5.3 + uCam.w * 0.021).ga - 0.5) * 0.05 * exp(-dist / 70.0);
    vec3 N = normalize(vec3(-slope.x, 1.0, -slope.y));
    vec2 suv = gl_FragCoord.xy * uScreen.zw;
    vec3 L = uLight.xyz;
    vec2 camR = vec2(uView[0].x, uView[2].x), camF = normalize(-vec2(uView[0].z, uView[2].z) + vec2(1e-5, 0.0));   // screen axes on the sea plane

    // ================================================= camera under water: look up through the surface
    if (uStage.w > 0.5) {
        vec3 I = -V, n = -N; if (dot(I, n) > 0.0) n = -n;
        vec3 T = refract(I, n, 1.33); float c0 = abs(dot(I, n));
        vec3 water = mix(uShallow.rgb, uDeep.rgb, 0.45) * (luma(uLightCol.rgb) * sat(L.y) * 0.10 + luma(uAmbUp.rgb) * 0.8);
        vec3 col = water;                                            // total internal reflection
        if (dot(T, T) > 0.0) {
            T.y = max(T.y, 0.02); T = normalize(T);
            float F = 0.02 + 0.98 * pow(1.0 - sat(abs(dot(T, n))), 5.0);
            col = mix(skyColor(T, 0.4, 1.0), water, F);              // Snell's window
        }
        o = vec4(col, 1.0); return;
    }

    vec2 tuv = vPos.xz / uSea.y + 0.5;
    bool inside = all(greaterThan(tuv, vec2(0.0))) && all(lessThan(tuv, vec2(1.0)));
    float shore = inside ? texture(tNormal, tuv).a : 1500.0;
    float seabed = inside ? uSea.x - texture(tHeight, tuv).r : 60.0;

    // ================================================= refraction: the scene behind the surface, bent and tinted
    float zRaw = texture(tSceneDepth, suv).r; vec3 behind = worldAt(suv, zRaw);
    float thick = zRaw >= 1.0 ? 1e4 : distance(behind, vPos);
    vec3 refr = refract(-V, N, 1.0 / 1.33);
    vec2 off = slope * 0.16 * sat(thick * 0.25) / (1.0 + dist * 0.012);
    off = vec2(dot(off, camR), dot(off, camF));
    vec2 ruv = clamp(suv + off, vec2(0.001), vec2(0.999));
    float z2 = texture(tSceneDepth, ruv).r; vec3 b2 = worldAt(ruv, z2);
    if (z2 < 1.0 && b2.y > vPos.y + 0.1) { ruv = suv; z2 = zRaw; b2 = behind; }   // never smear objects above the water
    thick = z2 >= 1.0 ? 1e4 : distance(b2, vPos);
    // Beer-Lambert absorption along the real light path: red dies first, so shallow sand turns turquoise, then navy.
    float vertical = z2 >= 1.0 ? 60.0 : max(uSea.x - b2.y, 0.0);
    float path = min(thick, 1e4) * 0.55 + vertical * 0.9;
    vec3 sigma = vec3(0.30, 0.058, 0.046) / uShallow.w;
    vec3 trans = exp(-sigma * path);
    float sh = shadowAt(vPos + vec3(0.0, 0.3, 0.0), vec3(0.0, 1.0, 0.0)) * cloudShadow(vPos);
    float sunDown = sat(L.y) * mix(0.45, 1.0, sh);
    vec3 light = uLightCol.rgb * sunDown * 0.16 + uAmbUp.rgb * 0.85;
    float deepMix = 1.0 - exp(-max(vertical, 0.0) / (8.5 * uShallow.w));            // seabed depth drives the colour
    vec3 body = mix(uShallow.rgb, uDeep.rgb, smoothstep(0.0, 1.0, deepMix)) * light;
    vec3 under = texture(tSceneColor, ruv).rgb;
    if (z2 >= 1.0) under = body;
    vec3 col = under * trans + body * (1.0 - trans) ;
    // Light shining through thin wave crests.
    float back = pow(sat(dot(-V, normalize(vec3(L.x, 0.15, L.z))) * 0.5 + 0.5), 3.0);
    col += uShallow.rgb * uLightCol.rgb * sh * 0.10 * back * smoothstep(0.15, 1.6, vCrest) * vAtt * (0.4 + 0.6 * sat(length(slope) * 3.0)) * smoothstep(0.0, 0.25, L.y + 0.05);

    // ================================================= reflection
    float rough = mix(0.10, 0.24, 1.0 - exp(-dist / 900.0));                       // waves too small to see act as roughness
    vec3 Nr = normalize(mix(N, vec3(0.0, 1.0, 0.0), 0.35 * (1.0 - exp(-dist / 1500.0))));
    vec3 R = reflect(-V, Nr); R.y = abs(R.y) + 0.015; R = normalize(R);
    float cosV = sat(dot(Nr, V)); cosV = max(cosV, 0.06 + rough * 0.25 * (1.0 - exp(-dist / 300.0)));
    float F = 0.02037 + 0.97963 * pow(1.0 - cosV, 5.0);                            // Schlick, IOR 1.33
    vec3 refl = mix(skyBase(R), skyColor(R, 0.0, 4.0), 0.55);                      // rough water blurs the clouds
    if (uUseReflect > 0.5) {
        // Distort by the waves, then smear vertically: many small facets stretch a reflection towards the viewer.
        vec2 q = suv + vec2(dot(slope, camR) * 0.6, -abs(dot(slope, camF))) * 0.20 / (1.0 + dist * 0.0022);
        float smear = 0.012 + 0.035 * (1.0 - exp(-dist / 700.0)); vec4 m = vec4(0.0);
        float jit = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715)))) - 0.5;
        for (int i = 0; i < 5; i++) m += texture(tReflect, clamp(q - vec2(0.0, (float(i) + jit) * smear * 0.5), vec2(0.002), vec2(0.998))) * 0.2;
        m *= mix(0.85, 0.5, 1.0 - exp(-dist / 1200.0));
        refl = refl * (1.0 - m.a) + m.rgb;
    }
    refl *= mix(0.55, 1.0, smoothstep(0.0, 0.12, dot(R, vec3(0.0, 1.0, 0.0)) + 0.05));
    float edge = smoothstep(0.0, 0.35, thick);                                     // soft line where water meets sand
    col = mix(col, refl, F * edge);

    // Sun glitter: GGX lobe on the wave normals.
    vec3 H = normalize(V + L); float nh = sat(dot(N, H)), nl = sat(dot(N, L)), a2 = rough * rough * rough * rough;
    a2 = max(a2, 0.00012); float den = nh * nh * (a2 - 1.0) + 1.0, D = a2 / (PI * den * den);
    float Fs = 0.02037 + 0.97963 * pow(1.0 - sat(dot(V, H)), 5.0);
    float vis = 0.25 / max(mix(nl, 1.0, rough) * mix(sat(dot(N, V)), 1.0, rough), 0.08);
    col += uLightCol.rgb * min(D * Fs * vis * nl, 12.0) * sh * edge;

    // ================================================= foam
    vec2 fp = vBase / 11.0; float t = uCam.w;
    float tex = texture(tNoise, fp + t * 0.004).a, tex2 = texture(tNoise, fp * 3.1 - t * 0.006).a;
    float lace = mix(tex * 0.62 + tex2 * 0.38, 0.5, smoothstep(500.0, 1800.0, dist));
    float caps = smoothstep(0.0, 1.0, crestFoam) * vAtt * vAtt * (1.0 - bumpOnly);
    vec2 sw = shoreWave(shore, vBase);
    float vdepth = max(vPos.y - (inside ? texture(tHeight, tuv).r : -60.0), 0.0);
    float line = smoothstep(0.75, 0.05, vdepth) * smoothstep(-25.0, -2.0, shore) * smoothstep(0.0, 0.05, vdepth);   // edge of the wash
    float contact = thick < 900.0 ? smoothstep(1.3, 0.1, thick) * step(0.5, vdepth) * smoothstep(400.0, 50.0, dist) : 0.0;  // around rocks and the boat
    float sf = (sw.y * 1.05 + line * 0.75 + exp(-max(shore, 0.0) / 7.0) * 0.28 * step(0.0, shore) + contact * 0.5) * uDeep.w;
    float foam = smoothstep(1.0 - caps * 0.95, 1.35 - caps * 0.75, lace + caps * 0.35) * caps;
    foam = max(foam, smoothstep(1.0 - sat(sf), 1.28 - sat(sf) * 0.72, lace + 0.12) * smoothstep(0.02, 0.35, sf));
    foam = max(foam, smoothstep(0.85 - rip.b * 0.9, 1.15 - rip.b * 0.7, lace + 0.1) * smoothstep(0.02, 0.4, rip.b));
    vec3 foamLit = vec3(0.86, 0.90, 0.92) * (uLightCol.rgb * sat(dot(N, L) * 0.7 + 0.3 * L.y) * sh / PI + uAmbUp.rgb * 0.85);
    col = mix(col, foamLit, sat(foam) * 0.92);

    if (uBrush.w > 0.5) { float r = distance(vPos.xz, uBrush.xy); col = mix(col, vec3(6.0, 3.2, 0.6) * max(luma(uLightCol.rgb + uAmbUp.rgb) * 0.05, 0.02), 0.6 * (1.0 - sat(abs(r - uBrush.z) / max(fwidth(r) * 1.6, 0.2)))); }
    if (uStage.z > 0.5) col = applyFog(col, vPos);
    o = vec4(clamp(col, vec3(0.0), vec3(300.0)), 1.0);
}
