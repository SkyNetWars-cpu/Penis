#include "WeatherSystem.h"

namespace ir {

void WeatherSystem::init(uint32_t seed) {
    rng_ = Rng(seed ^ 0x41B9E7D3u);
    current_ = WEATHER_SUNNY;
    target_ = WEATHER_SUNNY;
    strength_ = 0.0f;
    thunderTimer_ = rng_.range(14.0f, 30.0f);
    thunderFlash_ = 0.0f;

    for (int i = 0; i < MAX_PRECIP; ++i) {
        drops[i].x = rng_.range(-22.0f, 22.0f);
        drops[i].y = rng_.range(0.0f, 18.0f);
        drops[i].z = rng_.range(-8.0f, 32.0f);
        drops[i].speed = rng_.range(12.0f, 22.0f);
    }
}

void WeatherSystem::update(WeatherKind targetWeather, const Vec3& camPos, float dt, bool& outThunder) {
    outThunder = false;
    target_ = targetWeather;

    if (current_ != target_) {
        strength_ = std::max(0.0f, strength_ - dt * 0.14f);
        if (strength_ <= 0.01f) {
            current_ = target_;
        }
    } else {
        float goal = (current_ == WEATHER_SUNNY) ? 0.0f : 1.0f;
        strength_ = lerpf(strength_, goal, clampf(dt * 0.18f, 0.0f, 1.0f));
    }

    if (thunderFlash_ > 0.0f) thunderFlash_ = std::max(0.0f, thunderFlash_ - dt * 2.8f);

    if (current_ == WEATHER_RAIN && strength_ > 0.55f) {
        thunderTimer_ -= dt;
        if (thunderTimer_ <= 0.0f) {
            thunderFlash_ = 0.95f;
            outThunder = true;
            thunderTimer_ = rng_.range(18.0f, 38.0f);
        }
    }

    bool activePrecip = (current_ == WEATHER_RAIN || current_ == WEATHER_SNOW) && strength_ > 0.12f;
    if (!activePrecip) return;

    float fallScale = (current_ == WEATHER_RAIN) ? 1.35f : 0.24f;
    float windX = (current_ == WEATHER_RAIN) ? -2.2f : -0.9f;
    for (int i = 0; i < MAX_PRECIP; ++i) {
        PrecipDrop& d = drops[i];
        d.y -= d.speed * fallScale * dt;
        d.x += windX * dt;
        if (d.y < camPos.y - 3.0f || std::fabs(d.x - camPos.x) > 28.0f || std::fabs(d.z - camPos.z) > 36.0f) {
            d.x = camPos.x + rng_.range(-22.0f, 22.0f);
            d.y = camPos.y + rng_.range(10.0f, 22.0f);
            d.z = camPos.z + rng_.range(-10.0f, 28.0f);
            d.speed = rng_.range(12.0f, 21.0f);
        }
    }
}

void WeatherSystem::shiftOrigin(float dx, float dz) {
    for (int i = 0; i < MAX_PRECIP; ++i) {
        drops[i].x -= dx;
        drops[i].z -= dz;
    }
}

float WeatherSystem::getGripFactor() const {
    if (current_ == WEATHER_RAIN) return lerpf(1.0f, 0.78f, strength_);
    if (current_ == WEATHER_SNOW) return lerpf(1.0f, 0.58f, strength_);
    if (current_ == WEATHER_FOG)  return lerpf(1.0f, 0.90f, strength_);
    return 1.0f;
}

const char* WeatherSystem::getNameRu() const {
    switch (current_) {
        case WEATHER_SUNNY:  return "Ясно";
        case WEATHER_CLOUDY: return "Облачно";
        case WEATHER_RAIN:   return "Дождь";
        case WEATHER_FOG:    return "Туман";
        case WEATHER_SNOW:   return "Снег";
        default:             return "Ясно";
    }
}

} // namespace ir
