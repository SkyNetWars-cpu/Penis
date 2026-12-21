#pragma once
#include "../Types.h"
#include "AudioLoader.h"
#include <cstdint>

namespace ir {

enum SfxId : uint8_t {
    SFX_ENGINE_IDLE = 0,
    SFX_ENGINE_REV,
    SFX_WIND,
    SFX_RAIN,
    SFX_THUNDER,
    SFX_TIRE,
    SFX_HORN,
    SFX_SIREN,
    SFX_PASSBY,
    SFX_TRUCK,
    SFX_CHIME,
    SFX_COUNT
};

// Overflow-proof fixed-point cursor (handles arbitrarily long clips without 32-bit shift overflow!)
struct FixedCursor {
    uint32_t idx;
    uint32_t frac;
};

struct AudioSnapshot {
    float speedMps;
    float rpm;
    float offRoad;
    bool braking;
    bool rainActive;
    bool snowActive;
    float weatherStrength;
    float passbyVol;
    float sirenVol;
    float masterVol;
    bool paused;
    uint32_t trigHorn;
    uint32_t trigBump;
    uint32_t trigThunder;
    uint32_t trigChime;
};

class AudioMixer {
public:
    static constexpr uint32_t OUT_RATE = 44100u;

    void init(const WavClip* clips);
    void applySnapshot(const AudioSnapshot& snap);
    void renderStereoBlock(int16_t* outStereo, int frameCount);

private:
    const WavClip* clips_ = nullptr;
    FixedCursor cur_[SFX_COUNT]{};
    float curGain_[SFX_COUNT]{};
    float tgtGain_[SFX_COUNT]{};
    float pitch_[SFX_COUNT]{};
    bool oneShotActive_[SFX_COUNT]{};

    uint32_t lastHorn_ = 0;
    uint32_t lastBump_ = 0;
    uint32_t lastThunder_ = 0;
    uint32_t lastChime_ = 0;
    float masterVol_ = 0.85f;
    bool paused_ = false;

    int32_t sampleLoop(SfxId id, float pitchMul);
    int32_t sampleOneShot(SfxId id, float pitchMul);
};

} // namespace ir
