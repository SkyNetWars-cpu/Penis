#pragma once
#include "../Types.h"

namespace ir {

class TimeOfDay {
public:
    void init(float startHour = 9.5f);
    void update(float dt);
    LightingState evaluate(uint32_t biomeFogColor, WeatherKind weather, float weatherStrength) const;

    float getHour() const { return hour_; }
    TimePhase getPhase() const;
    void setHour(float h);

private:
    float hour_ = 9.5f;        // 0..24
    float hoursPerSec_ = 0.032f; // Full day/night cycle ~12.5 real minutes
};

} // namespace ir
