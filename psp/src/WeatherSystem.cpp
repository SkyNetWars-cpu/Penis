#include "WeatherSystem.h"

namespace ac {

static const WeatherType WEATHER_SEQ[8] = {
    W_CLOUDY, W_RAIN, W_HEAVY_RAIN, W_STORM, W_CLOUDY, W_SUNNY, W_SUNNY, W_FOG
};

WeatherSystem::WeatherSystem() : rng(1337) {
    for (int i = 0; i < MAX_RAIN; ++i) {
        drops[i].x = rng.next01();
        drops[i].y = rng.next01();
        drops[i].len = rng.range(9.0f, 18.0f);
        drops[i].speed = rng.range(0.75f, 1.35f);
    }
}

void WeatherSystem::setWeather(WeatherType next) {
    current = next;
    shiftTimer = rng.range(65.0f, 110.0f);
}

void WeatherSystem::cycleNext() {
    setWeather(static_cast<WeatherType>((static_cast<int>(current) + 1) % 6));
}

void WeatherSystem::update(float dt, bool& outChanged, bool& outThunder) {
    outChanged = false;
    outThunder = false;

    shiftTimer -= dt;
    if (shiftTimer <= 0.0f) {
        seqIdx = (seqIdx + 1 + rng.rangeInt(0, 1)) % 8;
        if (WEATHER_SEQ[seqIdx] != current) {
            current = WEATHER_SEQ[seqIdx];
            outChanged = true;
        }
        shiftTimer = rng.range(60.0f, 110.0f);
    }

    float gRain = (current == W_RAIN) ? 0.55f : (current == W_HEAVY_RAIN) ? 0.88f : (current == W_STORM) ? 1.0f : 0.0f;
    float gFog = (current == W_FOG) ? 0.65f : (current == W_HEAVY_RAIN || current == W_STORM) ? 0.22f : 0.0f;
    float gCloud = (current == W_SUNNY) ? 0.0f : (current == W_CLOUDY) ? 0.35f : (current == W_FOG) ? 0.50f : 0.85f;

    float k = clampf(dt * 0.45f, 0.0f, 1.0f);
    rainIntensity += (gRain - rainIntensity) * k;
    fogIntensity += (gFog - fogIntensity) * k;
    cloudiness += (gCloud - cloudiness) * k;

    if (rainIntensity > 0.1f) wetness = clampf(wetness + dt * 0.06f * rainIntensity, 0.0f, 1.0f);
    else wetness = clampf(wetness - dt * 0.014f, 0.0f, 1.0f);

    lightningFlash = clampf(lightningFlash - dt * 2.8f, 0.0f, 1.0f);
    if (current == W_STORM) {
        stormTimer -= dt;
        if (stormTimer <= 0.0f) {
            lightningFlash = 0.88f;
            outThunder = true;
            stormTimer = rng.range(6.5f, 15.0f);
        }
    }

    if (rainIntensity > 0.04f) {
        float wind = (current == W_STORM) ? 0.32f : 0.15f;
        int n = static_cast<int>(MAX_RAIN * rainIntensity);
        for (int i = 0; i < n; ++i) {
            RainDrop& d = drops[i];
            d.x += wind * d.speed * dt;
            d.y += d.speed * (1.25f + rainIntensity * 0.55f) * dt;
            if (d.y > 1.05f || d.x > 1.05f) {
                d.y = -0.05f;
                d.x = rng.range(-0.1f, 1.05f);
            }
        }
    }
}

float WeatherSystem::getGripMultiplier() const {
    return 1.0f - wetness * 0.28f;
}

float WeatherSystem::getSpeedSafety() const {
    switch (current) {
        case W_STORM: return 0.72f;
        case W_HEAVY_RAIN: return 0.80f;
        case W_FOG: return 0.76f;
        case W_RAIN: return 0.88f;
        default: return 1.0f;
    }
}

bool WeatherSystem::isRaining() const {
    return rainIntensity > 0.18f;
}

const char* WeatherSystem::getLabel() const {
    switch (current) {
        case W_SUNNY: return "SUNNY";
        case W_CLOUDY: return "CLOUDY";
        case W_RAIN: return "RAIN";
        case W_HEAVY_RAIN: return "HEAVY RAIN";
        case W_FOG: return "FOG";
        case W_STORM: return "STORM";
        default: return "CLOUDY";
    }
}

} // namespace ac
