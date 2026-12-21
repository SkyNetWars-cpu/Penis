#pragma once
#include "types.h"
#include "MathUtil.h"

namespace ac {

class WeatherSystem {
public:
    WeatherType current = W_CLOUDY;
    float wetness = 0.22f;
    float rainIntensity = 0.0f;
    float fogIntensity = 0.0f;
    float cloudiness = 0.28f;
    float lightningFlash = 0.0f;
    float shiftTimer = 58.0f;
    float stormTimer = 6.0f;
    int seqIdx = 0;
    RainDrop drops[MAX_RAIN];
    FastRng rng;

    WeatherSystem();
    void setWeather(WeatherType next);
    void cycleNext();
    void update(float dt, bool& outChanged, bool& outThunder);
    float getGripMultiplier() const;
    float getSpeedSafety() const;
    bool isRaining() const;
    const char* getLabel() const;
};

} // namespace ac
