#pragma once
#include "../Types.h"
#include <cmath>
#include <cstdint>

namespace ir {

constexpr float PI_F     = 3.14159265f;
constexpr float TWO_PI_F = 6.28318530f;

inline float clampf(float v, float lo, float hi) {
    return (v < lo) ? lo : ((v > hi) ? hi : v);
}

inline float lerpf(float a, float b, float t) {
    return a + (b - a) * t;
}

inline float smoothstep01(float t) {
    t = clampf(t, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

inline float wrapAngle(float a) {
    while (a > PI_F) a -= TWO_PI_F;
    while (a < -PI_F) a += TWO_PI_F;
    return a;
}

inline float angleDiff(float from, float to) {
    return wrapAngle(to - from);
}

inline Vec3 vadd(const Vec3& a, const Vec3& b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline Vec3 vsub(const Vec3& a, const Vec3& b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline Vec3 vmul(const Vec3& a, float s) { return {a.x * s, a.y * s, a.z * s}; }
inline float vdot(const Vec3& a, const Vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline float vlenSqXZ(const Vec3& a, const Vec3& b) {
    float dx = a.x - b.x, dz = a.z - b.z;
    return dx * dx + dz * dz;
}
inline float vlen(const Vec3& a) { return std::sqrt(a.x * a.x + a.y * a.y + a.z * a.z); }
inline Vec3 vnorm(const Vec3& a) {
    float l = vlen(a);
    return (l > 1e-5f) ? Vec3{a.x / l, a.y / l, a.z / l} : Vec3{0.0f, 0.0f, 1.0f};
}
inline Vec3 vlerp(const Vec3& a, const Vec3& b, float t) {
    return {lerpf(a.x, b.x, t), lerpf(a.y, b.y, t), lerpf(a.z, b.z, t)};
}

// PSP ABGR 8888 color packing
inline uint32_t abgr(uint8_t r, uint8_t g, uint8_t b, uint8_t a = 255) {
    return static_cast<uint32_t>(r) |
           (static_cast<uint32_t>(g) << 8) |
           (static_cast<uint32_t>(b) << 16) |
           (static_cast<uint32_t>(a) << 24);
}

inline uint32_t lerpColor(uint32_t c1, uint32_t c2, float t) {
    t = clampf(t, 0.0f, 1.0f);
    uint8_t r = static_cast<uint8_t>(lerpf(c1 & 0xFFu, c2 & 0xFFu, t));
    uint8_t g = static_cast<uint8_t>(lerpf((c1 >> 8) & 0xFFu, (c2 >> 8) & 0xFFu, t));
    uint8_t b = static_cast<uint8_t>(lerpf((c1 >> 16) & 0xFFu, (c2 >> 16) & 0xFFu, t));
    uint8_t a = static_cast<uint8_t>(lerpf((c1 >> 24) & 0xFFu, (c2 >> 24) & 0xFFu, t));
    return abgr(r, g, b, a);
}

inline uint32_t shadeColor(uint32_t c, float f) {
    uint8_t r = static_cast<uint8_t>(clampf((c & 0xFFu) * f, 0.0f, 255.0f));
    uint8_t g = static_cast<uint8_t>(clampf(((c >> 8) & 0xFFu) * f, 0.0f, 255.0f));
    uint8_t b = static_cast<uint8_t>(clampf(((c >> 16) & 0xFFu) * f, 0.0f, 255.0f));
    return abgr(r, g, b, static_cast<uint8_t>((c >> 24) & 0xFFu));
}

// Fast deterministic XorShift32 RNG (reproducible routes from seed!)
struct Rng {
    uint32_t state;
    explicit Rng(uint32_t seed = 0x1337C0DEu) : state(seed ? seed : 0xA5A5A5A5u) {}
    uint32_t nextU32() {
        uint32_t x = state;
        x ^= x << 13;
        x ^= x >> 17;
        x ^= x << 5;
        state = x;
        return x;
    }
    float next01() { return (nextU32() & 0xFFFFFFu) / static_cast<float>(0x1000000u); }
    float range(float lo, float hi) { return lo + (hi - lo) * next01(); }
    int rangeInt(int lo, int hi) {
        if (hi <= lo) return lo;
        return lo + static_cast<int>(nextU32() % static_cast<uint32_t>(hi - lo + 1));
    }
};

// Fast hash for deterministic 2D value noise (zero lookup table needed!)
inline uint32_t hash2(int x, int z, uint32_t seed) {
    uint32_t h = static_cast<uint32_t>(x) * 374761393u +
                 static_cast<uint32_t>(z) * 668265263u +
                 seed * 1442695041u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}

inline float valueNoise2D(float x, float z, uint32_t seed) {
    int xi = static_cast<int>(std::floor(x));
    int zi = static_cast<int>(std::floor(z));
    float fx = x - xi;
    float fz = z - zi;
    fx = fx * fx * (3.0f - 2.0f * fx);
    fz = fz * fz * (3.0f - 2.0f * fz);

    float n00 = (hash2(xi,     zi,     seed) & 0xFFFFu) / 65535.0f;
    float n10 = (hash2(xi + 1, zi,     seed) & 0xFFFFu) / 65535.0f;
    float n01 = (hash2(xi,     zi + 1, seed) & 0xFFFFu) / 65535.0f;
    float n11 = (hash2(xi + 1, zi + 1, seed) & 0xFFFFu) / 65535.0f;

    float nx0 = lerpf(n00, n10, fx);
    float nx1 = lerpf(n01, n11, fx);
    return lerpf(nx0, nx1, fz);
}

inline float fbm2D(float x, float z, uint32_t seed, int octaves = 2) {
    float sum = 0.0f, amp = 0.5f, norm = 0.0f, freq = 1.0f;
    for (int i = 0; i < octaves; ++i) {
        sum += valueNoise2D(x * freq, z * freq, seed + static_cast<uint32_t>(i * 97)) * amp;
        norm += amp;
        amp *= 0.5f;
        freq *= 2.03f;
    }
    return (norm > 0.0f) ? (sum / norm) : 0.0f;
}

// Cubic Bezier position & derivative (C1 continuity guaranteed!)
inline Vec3 bezierPos(const Vec3& p0, const Vec3& p1, const Vec3& p2, const Vec3& p3, float t) {
    float u = 1.0f - t;
    float u2 = u * u, t2 = t * t;
    return {
        u2 * u * p0.x + 3.0f * u2 * t * p1.x + 3.0f * u * t2 * p2.x + t2 * t * p3.x,
        u2 * u * p0.y + 3.0f * u2 * t * p1.y + 3.0f * u * t2 * p2.y + t2 * t * p3.y,
        u2 * u * p0.z + 3.0f * u2 * t * p1.z + 3.0f * u * t2 * p2.z + t2 * t * p3.z
    };
}

inline Vec3 bezierDeriv(const Vec3& p0, const Vec3& p1, const Vec3& p2, const Vec3& p3, float t) {
    float u = 1.0f - t;
    return {
        3.0f * u * u * (p1.x - p0.x) + 6.0f * u * t * (p2.x - p1.x) + 3.0f * t * t * (p3.x - p2.x),
        3.0f * u * u * (p1.y - p0.y) + 6.0f * u * t * (p2.y - p1.y) + 3.0f * t * t * (p3.y - p2.y),
        3.0f * u * u * (p1.z - p0.z) + 6.0f * u * t * (p2.z - p1.z) + 3.0f * t * t * (p3.z - p2.z)
    };
}

// Fast 1024-entry sine LUT (much faster than libm sinf/cosf on 333 MHz MIPS!)
inline float fastSin(float x) {
    static float lut[256];
    static bool built = false;
    if (!built) {
        for (int i = 0; i < 256; ++i) lut[i] = std::sin(i * (TWO_PI_F / 256.0f));
        built = true;
    }
    float scaled = x * (256.0f / TWO_PI_F);
    int idx = static_cast<int>(scaled) & 255;
    return lut[idx];
}

inline float fastCos(float x) {
    return fastSin(x + PI_F * 0.5f);
}

} // namespace ir
