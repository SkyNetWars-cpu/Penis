#pragma once
#include "../Types.h"
#include "../core/Math.h"

namespace ir {

class WeatherSystem {
public:
    void init(uint32_t seed);
    void update(WeatherKind targetWeather, const Vec3& camPos, float dt, bool& outThunder);
    void shiftOrigin(float dx, float dz);

    WeatherKind getCurrent() const { return current_; }
    float getStrength() const { return strength_; }
    float getGripFactor() const;
    float getThunderFlash() const { return thunderFlash_; }
    const char* getNameRu() const;

    PrecipDrop drops[MAX_PRECIP]{};

private:
    Rng rng_;
    WeatherKind current_ = WEATHER_SUNNY;
    WeatherKind target_ = WEATHER_SUNNY;
    float strength_ = 0.0f;
    float thunderTimer_ = 16.0f;
    float thunderFlash_ = 0.0f;
};

} // namespace ir
