// Gradient (Perlin) noise and the fractal sums built on it. Deterministic for a seed.
#pragma once
#include <cmath>
#include <cstdint>

inline uint32_t hash2(int x, int y, uint32_t s) {
    uint32_t h = s ^ (uint32_t)x * 0x9E3779B1u ^ (uint32_t)y * 0x85EBCA77u;
    h ^= h >> 15; h *= 0x2C1B3C6Du; h ^= h >> 12; h *= 0x297A2D39u; h ^= h >> 15;
    return h;
}
inline float hash01(int x, int y, uint32_t s) { return (hash2(x, y, s) >> 8) * (1.0f / 16777216.0f); }

// period > 0 makes the noise tile with that integer period.
inline float perlin(float x, float y, uint32_t s, int period = 0) {
    float fx = std::floor(x), fy = std::floor(y);
    int ix = (int)fx, iy = (int)fy; x -= fx; y -= fy;
    auto g = [&](int i, int j, float dx, float dy) {
        int a = ix + i, b = iy + j;
        if (period) { a = ((a % period) + period) % period; b = ((b % period) + period) % period; }
        static const float gx[8] = {1, -1, 0, 0, .7071f, -.7071f, .7071f, -.7071f};
        static const float gy[8] = {0, 0, 1, -1, .7071f, .7071f, -.7071f, -.7071f};
        uint32_t h = hash2(a, b, s) & 7;
        return gx[h] * dx + gy[h] * dy;
    };
    float u = x * x * x * (x * (x * 6 - 15) + 10), v = y * y * y * (y * (y * 6 - 15) + 10);
    float a = g(0, 0, x, y), b = g(1, 0, x - 1, y), c = g(0, 1, x, y - 1), d = g(1, 1, x - 1, y - 1);
    return 1.5f * ((a + (b - a) * u) + ((c + (d - c) * u) - (a + (b - a) * u)) * v);   // about -1..1
}

inline float fbm(float x, float y, int oct, uint32_t s, int period = 0) {
    float sum = 0, amp = 0.5f, norm = 0;
    for (int i = 0; i < oct; i++) {
        sum += amp * perlin(x, y, s + i * 131u, period); norm += amp;
        if (period) { x *= 2; y *= 2; period *= 2; }
        else { float t = 1.616f * x - 1.212f * y; y = 1.212f * x + 1.616f * y + 17.3f; x = t + 5.7f; }  // rotate to hide the lattice
        amp *= 0.5f;
    }
    return sum / norm;
}

// Ridged multifractal: sharp crests, 0..1.
inline float ridged(float x, float y, int oct, uint32_t s) {
    float sum = 0, amp = 0.5f, norm = 0, prev = 1;
    for (int i = 0; i < oct; i++) {
        float n = 1 - std::fabs(perlin(x, y, s + i * 197u)); n *= n;
        sum += n * amp * prev; norm += amp; prev = n;
        float t = 1.616f * x - 1.212f * y; y = 1.212f * x + 1.616f * y + 11.1f; x = t + 3.3f;
        amp *= 0.5f;
    }
    return sum / norm;
}
