#pragma once
#include "GameCore.h"
#include "TtsEngine.h"
#include <cstdint>

namespace ac {

struct WavSample {
    int16_t* data;
    int length;
    bool loaded;
};

class AudioManager {
public:
    bool enabled = true;
    bool ttsEnabled = true;

    void init();
    void update(GameCore& core, float dt);
    void shutdown();

private:
    int channel_ = -1;
    bool initialized_ = false;
    TtsEngine tts_;

    // Loaded WAV assets (with RAM fallback if files missing on device)
    WavSample engineIdle_{};
    WavSample engineRev_{};
    WavSample ambience_{};
    WavSample rainLoop_{};
    WavSample sirenLoop_{};
    WavSample sfxHorn_{};
    WavSample sfxDoor_{};
    WavSample sfxFare_{};
    WavSample sfxCrash_{};
    WavSample sfxThunder_{};
    WavSample sfxRadioOpen_{};
    WavSample sfxRadioClose_{};
    WavSample voiceClip_{};

    // Playback cursors (in 22050 Hz sample units)
    float engIdlePos_ = 0.0f;
    float engRevPos_ = 0.0f;
    float ambPos_ = 0.0f;
    float rainPos_ = 0.0f;
    float sirenPos_ = 0.0f;

    struct OneShot {
        const WavSample* sample;
        float pos;
        float gain;
        bool active;
    };
    static constexpr int MAX_ONESHOTS = 8;
    OneShot shots_[MAX_ONESHOTS]{};

    float voicePos_ = 0.0f;
    bool voiceWavActive_ = false;
    bool wasSpeaking_ = false;
    bool wasRadioSpeech_ = false;

    bool loadWavFile(const char* path, WavSample& out);
    void freeWav(WavSample& s);
    void triggerOneShot(const WavSample& s, float gain);
    void buildFallbackSounds();
    static float sampleAt(const WavSample& s, float pos, bool loop);
};

} // namespace ac
