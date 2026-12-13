// Nishita sky: single scattering by air molecules (Rayleigh), haze (Mie) and ozone absorption,
// plus an isotropic approximation of multiple scattering. Same constants as the CPU version in sky.cpp.
uniform vec3 uSunDir; uniform float uNight;
in vec2 vUv; layout(location = 0) out vec4 o;
const vec3 bR = vec3(5.802, 13.558, 33.1) * 1e-6, bO = vec3(0.650, 1.881, 0.085) * 1e-6;
const float bM = 3.996e-6, bMe = 4.44e-6, HR = 8000.0, HM = 1200.0, RG = 6360e3, RT = 6460e3, SUN = 20.0;
float exitDist(vec3 p, vec3 d, float R) { float b = dot(p, d); return -b + sqrt(max(0.0, b * b - dot(p, p) + R * R)); }
bool hitsGround(vec3 p, vec3 d) { float b = dot(p, d); return b < 0.0 && b * b - dot(p, p) + RG * RG > 0.0; }
vec3 dens(float h) { return vec3(exp(-h / HR), exp(-h / HM), max(0.0, 1.0 - abs(h - 25e3) / 15e3)); }
void main() {
    float a = vUv.x * 6.28318531, y = (vUv.y * 128.0 - 0.5) / 127.0; y = max(y * y, 0.0);
    vec3 d = vec3(cos(a) * sqrt(1.0 - y * y), y, sin(a) * sqrt(1.0 - y * y)), p0 = vec3(0.0, RG + 150.0, 0.0);
    float T = exitDist(p0, d, RT), mu = dot(d, uSunDir), g = 0.76;
    float pR = 3.0 / (16.0 * 3.14159265) * (1.0 + mu * mu), pM = 3.0 / (8.0 * 3.14159265) * (1.0 - g * g) * (1.0 + mu * mu) / ((2.0 + g * g) * pow(1.0 + g * g - 2.0 * g * mu, 1.5));
    vec3 od = vec3(0.0), sum = vec3(0.0); const int N = 24; float prev = 0.0;
    for (int i = 0; i < N; i++) {
        float t1 = T * pow(float(i + 1) / float(N), 2.0), dt = t1 - prev, t = 0.5 * (prev + t1); prev = t1;
        vec3 p = p0 + d * t; vec3 de = dens(length(p) - RG) * dt; od += de * 0.5;
        vec3 ol = vec3(0.0);
        float vis = hitsGround(p, uSunDir) ? 0.0 : 1.0;
        float TL = exitDist(p, uSunDir, RT), pl = 0.0;
        for (int j = 0; j < 8; j++) { float s1 = TL * pow(float(j + 1) / 8.0, 2.0); ol += dens(length(p + uSunDir * 0.5 * (pl + s1)) - RG) * (s1 - pl); pl = s1; }
        vec3 tau = bR * (od.x + ol.x) + bMe * (od.y + ol.y) + bO * (od.z + ol.z);
        vec3 tauV = bR * od.x + bMe * od.y + bO * od.z;
        vec3 ms = 0.055 * exp(-tauV) * smoothstep(-0.12, 0.35, uSunDir.y) * vec3(0.85, 0.95, 1.0);
        sum += (de.x * bR * pR + de.y * bM * pM) * exp(-tau) * vis + (de.x * bR + de.y * bM) * ms;
        od += de * 0.5;
    }
    vec3 nightSky = vec3(0.0035, 0.006, 0.014) * (1.0 - 0.5 * y) * uNight;
    o = vec4(min(sum * SUN + nightSky, vec3(200.0)), 1.0);
}
