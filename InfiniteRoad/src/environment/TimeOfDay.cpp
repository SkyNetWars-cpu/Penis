#include "TimeOfDay.h"
#include "../core/Math.h"

namespace ir {

void TimeOfDay::init(float startHour) {
    setHour(startHour);
}

void TimeOfDay::setHour(float h) {
    while (h >= 24.0f) h -= 24.0f;
    while (h < 0.0f) h += 24.0f;
    hour_ = h;
}

void TimeOfDay::update(float dt) {
    setHour(hour_ + hoursPerSec_ * dt);
}

TimePhase TimeOfDay::getPhase() const {
    if (hour_ >= 5.0f && hour_ < 8.5f) return TIME_DAWN;
    if (hour_ >= 8.5f && hour_ < 17.5f) return TIME_DAY;
    if (hour_ >= 17.5f && hour_ < 20.5f) return TIME_SUNSET;
    return TIME_NIGHT;
}

LightingState TimeOfDay::evaluate(uint32_t biomeFogColor, WeatherKind weather, float weatherStrength) const {
    // Anchor palettes (ABGR)
    const uint32_t nightTop  = abgr(14, 18, 36);
    const uint32_t nightHor  = abgr(28, 34, 58);
    const uint32_t dawnTop   = abgr(58, 78, 128);
    const uint32_t dawnHor   = abgr(218, 146, 108);
    const uint32_t dayTop    = abgr(66, 128, 206);
    const uint32_t dayHor    = abgr(178, 208, 232);
    const uint32_t sunsetTop = abgr(56, 62, 118);
    const uint32_t sunsetHor = abgr(228, 128, 78);

    uint32_t top = dayTop, hor = dayHor;
    float ambient = 1.0f;
    const char* name = "День";

    if (hour_ < 5.0f || hour_ >= 21.5f) {
        top = nightTop; hor = nightHor; ambient = 0.42f; name = "Ночь";
    } else if (hour_ < 8.5f) {
        float t = smoothstep01((hour_ - 5.0f) / 3.5f);
        if (t < 0.5f) {
            float u = t * 2.0f;
            top = lerpColor(nightTop, dawnTop, u);
            hor = lerpColor(nightHor, dawnHor, u);
            ambient = lerpf(0.42f, 0.78f, u);
        } else {
            float u = (t - 0.5f) * 2.0f;
            top = lerpColor(dawnTop, dayTop, u);
            hor = lerpColor(dawnHor, dayHor, u);
            ambient = lerpf(0.78f, 1.00f, u);
        }
        name = "Рассвет";
    } else if (hour_ < 17.5f) {
        top = dayTop; hor = dayHor; ambient = 1.00f; name = "День";
    } else {
        float t = smoothstep01((hour_ - 17.5f) / 4.0f);
        if (t < 0.5f) {
            float u = t * 2.0f;
            top = lerpColor(dayTop, sunsetTop, u);
            hor = lerpColor(dayHor, sunsetHor, u);
            ambient = lerpf(1.00f, 0.74f, u);
        } else {
            float u = (t - 0.5f) * 2.0f;
            top = lerpColor(sunsetTop, nightTop, u);
            hor = lerpColor(sunsetHor, nightHor, u);
            ambient = lerpf(0.74f, 0.42f, u);
        }
        name = "Закат";
    }

    LightingState ls{};
    ls.fogNear = 95.0f;
    ls.fogFar  = 340.0f;
    ls.skyTop  = top;
    ls.skyHorizon = lerpColor(hor, biomeFogColor, 0.25f);
    ls.fogColor = lerpColor(ls.skyHorizon, biomeFogColor, 0.35f);

    // Weather shifts atmosphere smoothly
    if (weather == WEATHER_CLOUDY) {
        ls.skyTop = lerpColor(ls.skyTop, abgr(98, 108, 122), 0.55f * weatherStrength);
        ls.skyHorizon = lerpColor(ls.skyHorizon, abgr(148, 156, 166), 0.55f * weatherStrength);
        ls.fogColor = lerpColor(ls.fogColor, abgr(142, 148, 156), 0.50f * weatherStrength);
        ambient *= lerpf(1.0f, 0.82f, weatherStrength);
        ls.fogFar = lerpf(ls.fogFar, 275.0f, weatherStrength);
    } else if (weather == WEATHER_RAIN) {
        ls.skyTop = lerpColor(ls.skyTop, abgr(64, 74, 88), 0.72f * weatherStrength);
        ls.skyHorizon = lerpColor(ls.skyHorizon, abgr(112, 122, 134), 0.72f * weatherStrength);
        ls.fogColor = lerpColor(ls.fogColor, abgr(104, 114, 126), 0.70f * weatherStrength);
        ambient *= lerpf(1.0f, 0.68f, weatherStrength);
        ls.fogNear = lerpf(ls.fogNear, 52.0f, weatherStrength);
        ls.fogFar  = lerpf(ls.fogFar, 195.0f, weatherStrength);
    } else if (weather == WEATHER_FOG) {
        uint32_t fogCol = lerpColor(abgr(182, 190, 196), abgr(48, 54, 66), clampf((0.85f - ambient) * 1.4f, 0.0f, 1.0f));
        ls.skyTop = lerpColor(ls.skyTop, fogCol, 0.85f * weatherStrength);
        ls.skyHorizon = lerpColor(ls.skyHorizon, fogCol, 0.90f * weatherStrength);
        ls.fogColor = lerpColor(ls.fogColor, fogCol, 0.90f * weatherStrength);
        ls.fogNear = lerpf(ls.fogNear, 28.0f, weatherStrength);
        ls.fogFar  = lerpf(ls.fogFar, 125.0f, weatherStrength);
    } else if (weather == WEATHER_SNOW) {
        ls.skyTop = lerpColor(ls.skyTop, abgr(142, 152, 168), 0.68f * weatherStrength);
        ls.skyHorizon = lerpColor(ls.skyHorizon, abgr(198, 206, 218), 0.72f * weatherStrength);
        ls.fogColor = lerpColor(ls.fogColor, abgr(192, 200, 212), 0.75f * weatherStrength);
        ambient *= lerpf(1.0f, 0.86f, weatherStrength);
        ls.fogNear = lerpf(ls.fogNear, 46.0f, weatherStrength);
        ls.fogFar  = lerpf(ls.fogFar, 175.0f, weatherStrength);
    }

    ls.ambient = clampf(ambient, 0.36f, 1.0f);
    ls.lampsOn = (hour_ < 6.8f || hour_ >= 18.8f || weather == WEATHER_RAIN || weather == WEATHER_FOG);
    ls.headlightsOn = ls.lampsOn || (weather == WEATHER_SNOW);
    ls.phaseNameRu = name;
    return ls;
}

} // namespace ir
