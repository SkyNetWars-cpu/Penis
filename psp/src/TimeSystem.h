#pragma once
#include "types.h"

namespace ac {

class TimeSystem {
public:
    float totalMinutes = 4.0f * 1440.0f + 17.0f * 60.0f + 35.0f; // Fri 17:35
    float minutesPerSecond = 2.0f;

    void update(float dt);
    int getDayIndex() const;
    const char* getDayName() const;
    float getHourFloat() const;
    int getHour() const;
    int getMinute() const;
    TimePhase getPhase() const;
    const char* getPhaseLabel() const;
    float getTrafficMultiplier() const;
    float getPedMultiplier() const;
    LightingPalette getLighting(float cloudiness) const;
};

} // namespace ac
