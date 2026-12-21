#pragma once
#include <cmath>
#include <cstdint>

namespace ac {

constexpr float PI_F = 3.14159265f;
constexpr float TWO_PI_F = 6.28318530f;

inline float clampf(float v, float lo, float hi) {
    return (v < lo) ? lo : ((v > hi) ? hi : v);
}

inline float wrapAngle(float a) {
    while (a > PI_F) a -= TWO_PI_F;
    while (a < -PI_F) a += TWO_PI_F;
    return a;
}

inline float angleDiff(float a, float b) {
    return wrapAngle(b - a);
}

inline float dist2f(float x1, float y1, float x2, float y2) {
    float dx = x2 - x1;
    float dy = y2 - y1;
    return dx * dx + dy * dy;
}

inline float distf(float x1, float y1, float x2, float y2) {
    return std::sqrt(dist2f(x1, y1, x2, y2));
}

inline uint32_t abgr(uint8_t r, uint8_t g, uint8_t b, uint8_t a = 255) {
    return (static_cast<uint32_t>(a) << 24) |
           (static_cast<uint32_t>(b) << 16) |
           (static_cast<uint32_t>(g) << 8) |
           static_cast<uint32_t>(r);
}

struct FastRng {
    uint32_t state;
    explicit FastRng(uint32_t seed = 2006) : state(seed) {}
    uint32_t nextU32() {
        state = state * 1664525u + 1013904223u;
        return state;
    }
    float next01() {
        return (nextU32() & 0xFFFFFFu) / static_cast<float>(0x1000000u);
    }
    float range(float lo, float hi) {
        return lo + next01() * (hi - lo);
    }
    int rangeInt(int lo, int hi) {
        if (hi <= lo) return lo;
        return lo + static_cast<int>(nextU32() % static_cast<uint32_t>(hi - lo + 1));
    }
};

} // namespace ac
