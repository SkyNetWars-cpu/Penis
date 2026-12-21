#pragma once
#include "simulation.h"

namespace ac {

class PspAudio {
public:
    void init();
    void update(const Simulation& sim);
    void shutdown();

private:
    int channel_ = -1;
    bool initialized_ = false;
    float phase_ = 0.0f;
    float sirenPhase_ = 0.0f;
};

} // namespace ac
