#include "TimeSystem.h"
#include "MathUtil.h"
#include <cmath>

namespace ac {

static const char* DAY_SHORT[7] = {"MON", "TUE", "WED", "THU", "FRI", "SAT", "SUN"};

void TimeSystem::update(float dt) {
    totalMinutes = std::fmod(totalMinutes + dt * minutesPerSecond, 7.0f * 1440.0f);
    if (totalMinutes < 0.0f) totalMinutes += 7.0f * 1440.0f;
}

int TimeSystem::getDayIndex() const {
    return static_cast<int>(totalMinutes / 1440.0f) % 7;
}

const char* TimeSystem::getDayName() const {
    return DAY_SHORT[getDayIndex()];
}

float TimeSystem::getHourFloat() const {
    return std::fmod(totalMinutes, 1440.0f) / 60.0f;
}

int TimeSystem::getHour() const {
    return (static_cast<int>(totalMinutes) % 1440) / 60;
}

int TimeSystem::getMinute() const {
    return static_cast<int>(totalMinutes) % 60;
}

TimePhase TimeSystem::getPhase() const {
    float h = getHourFloat();
    if (h >= 5.5f && h < 10.5f) return PHASE_MORNING;
    if (h >= 10.5f && h < 17.5f) return PHASE_DAY;
    if (h >= 17.5f && h < 21.0f) return PHASE_EVENING;
    return PHASE_NIGHT;
}

const char* TimeSystem::getPhaseLabel() const {
    switch (getPhase()) {
        case PHASE_MORNING: return "MORNING";
        case PHASE_DAY: return "DAY";
        case PHASE_EVENING: return "EVENING";
        case PHASE_NIGHT: return "NIGHT";
        default: return "DAY";
    }
}

float TimeSystem::getTrafficMultiplier() const {
    float h = getHourFloat();
    if ((h >= 7.5f && h <= 10.0f) || (h >= 17.0f && h <= 20.0f)) return 1.15f;
    if (h >= 20.0f && h < 23.5f) return 0.8f;
    if (h >= 23.5f || h < 5.5f) return 0.45f;
    return 0.95f;
}

float TimeSystem::getPedMultiplier() const {
    float h = getHourFloat();
    if (h >= 8.0f && h < 21.0f) return 1.0f;
    if (h >= 21.0f && h < 24.0f) return 0.65f;
    if (h >= 6.0f && h < 8.0f) return 0.55f;
    return 0.25f;
}

LightingPalette TimeSystem::getLighting(float cloudiness) const {
    LightingPalette p{};
    float h = getHourFloat();
    float r = 255, g = 248, b = 230, alpha = 0.03f, lamps = 0.0f;
    float sx = 8.0f, sy = 10.0f, sa = 0.28f, wlit = 0.08f;

    if (h >= 5.0f && h < 8.0f) {
        float t = (h - 5.0f) / 3.0f;
        r = 28 + 100 * t; g = 34 + 75 * t; b = 68 + 20 * t;
        alpha = 0.36f * (1.0f - t) + 0.08f * t;
        lamps = clampf(1.0f - t * 1.4f, 0.0f, 1.0f);
        sx = -12.0f + t * 6.0f; sy = 10.0f; sa = 0.22f + t * 0.07f;
        wlit = 0.48f * (1.0f - t) + 0.1f * t;
    } else if (h >= 8.0f && h < 17.0f) {
        float noonDist = std::fabs(h - 12.5f) / 4.5f;
        alpha = 0.03f + noonDist * 0.03f;
        sx = (h - 12.5f) * 2.0f; sy = 10.0f + noonDist * 4.0f; sa = 0.29f;
        wlit = 0.06f;
    } else if (h >= 17.0f && h < 20.5f) {
        float t = (h - 17.0f) / 3.5f;
        if (t < 0.55f) {
            float k = t / 0.55f;
            r = 235 - 140 * k; g = 135 - 90 * k; b = 65 + 25 * k;
            alpha = 0.11f + k * 0.18f;
        } else {
            float k = (t - 0.55f) / 0.45f;
            r = 95 - 81 * k; g = 45 - 26 * k; b = 90 - 46 * k;
            alpha = 0.29f + k * 0.21f;
        }
        lamps = clampf((t - 0.2f) * 1.55f, 0.0f, 1.0f);
        sx = 10.0f + t * 6.0f; sy = 11.0f - t * 3.0f; sa = 0.30f * (1.0f - t * 0.35f);
        wlit = 0.12f + t * 0.72f;
    } else {
        r = 12; g = 18; b = 44;
        alpha = 0.46f;
        lamps = 1.0f;
        sx = 7.0f; sy = 7.0f; sa = 0.16f;
        wlit = 0.80f;
    }

    if (cloudiness > 0.05f) {
        r = r * (1.0f - cloudiness * 0.4f) + 30.0f * (cloudiness * 0.4f);
        g = g * (1.0f - cloudiness * 0.35f) + 38.0f * (cloudiness * 0.35f);
        b = b * (1.0f - cloudiness * 0.25f) + 56.0f * (cloudiness * 0.25f);
        alpha = clampf(alpha + cloudiness * 0.12f, 0.0f, 0.58f);
        if (cloudiness > 0.55f) {
            float cl = (cloudiness - 0.55f) * 1.6f;
            if (cl > lamps) lamps = cl;
            if (wlit < 0.45f) wlit = 0.45f;
        }
    }

    p.r = static_cast<uint8_t>(clampf(r, 0, 255));
    p.g = static_cast<uint8_t>(clampf(g, 0, 255));
    p.b = static_cast<uint8_t>(clampf(b, 0, 255));
    p.alpha = alpha;
    p.shadowX = sx;
    p.shadowY = sy;
    p.shadowAlpha = sa;
    p.lampIntensity = clampf(lamps, 0.0f, 1.0f);
    p.lampsOn = (p.lampIntensity > 0.15f);
    p.headlightsOn = (p.lampIntensity > 0.12f || cloudiness > 0.48f);
    p.windowsLitRatio = wlit;
    return p;
}

} // namespace ac
