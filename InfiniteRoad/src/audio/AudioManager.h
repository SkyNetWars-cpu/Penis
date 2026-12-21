#pragma once
#include "../Types.h"
#include "AudioLoader.h"
#include "AudioMixer.h"

namespace ir {

class AudioManager {
public:
    bool init();
    void shutdown();
    void pushSnapshot(const VehicleState& v, WeatherKind weather, float weatherStrength,
                      const AudioFlags& flags, float masterVolume, bool paused);

    int getLoadedClipCount() const;
    uint32_t getAudioRamBytes() const;

private:
    WavClip clips_[SFX_COUNT]{};
    AudioMixer mixer_;
    AudioSnapshot sharedSnap_{};
    int semaId_ = -1;
    int channel_ = -1;
    int threadId_ = -1;
    volatile bool running_ = false;
    uint32_t cHorn_ = 0, cBump_ = 0, cThunder_ = 0, cChime_ = 0;

    static int audioThreadEntry(unsigned int args, void* argp);
    void threadLoop();
};

} // namespace ir
