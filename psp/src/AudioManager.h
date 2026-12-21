#pragma once
#include "GameCore.h"
#include "TtsEngine.h"
#include <pspkernel.h>
#include <cstdint>

namespace ac {

struct WavSample {
    int16_t* data;
    int length;
    uint32_t sampleRate;
    bool loaded;
};

struct AudioSnapshot {
    bool enabled;
    bool ttsEnabled;
    bool ttsFallbackEnabled;
    float taxiAtten;
    float rpmMix;
    float throttle;
    float sirenVol;
    float rainVol;
    float windVol;

    // Pending one-shot event counters/gains (consumed by audio thread)
    bool trigDoor;
    bool trigFare;
    bool trigThunder;
    float hornGain;
    float crashGain;

    // Pending dialogue voice request (consumed by audio thread)
    bool hasPendingSpeech;
    bool speechIsRadio;
    uint8_t speechPitch;
    char speechClipId[32];
    char speechText[160];
};

class AudioManager {
public:
    bool enabled = true;
    bool ttsEnabled = true;
    bool ttsFallbackEnabled = false; // Real neural voice WAVs play from voice/; robot buzz disabled by default

    void init();
    void sync(GameCore& core);
    void update(GameCore& core, float dt) { (void)dt; sync(core); }
    void shutdown();

private:
    int channel_ = -1;
    SceUID threadId_ = -1;
    SceUID semaId_ = -1;
    volatile bool running_ = false;
    bool initialized_ = false;
    int bufIdx_ = 0;
    TtsEngine tts_;

    AudioSnapshot snap_{};

    // Loaded WAV assets (RAM resident once at startup)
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

    // Audio-thread playback state
    double engIdlePos_ = 0.0;
    double engRevPos_ = 0.0;
    double ambPos_ = 0.0;
    double rainPos_ = 0.0;
    double sirenPos_ = 0.0;

    // Smoothed gains to eliminate pops/clicks/crackle
    float curDuck_ = 1.0f;
    float curTaxiAtten_ = 0.5f;
    float curRpm_ = 0.0f;
    float curThrottle_ = 0.0f;
    float curSirenVol_ = 0.0f;
    float curRainVol_ = 0.0f;

    struct OneShot {
        const WavSample* sample;
        double pos;
        float gain;
        bool active;
    };
    static constexpr int MAX_ONESHOTS = 8;
    OneShot shots_[MAX_ONESHOTS]{};

    double voicePos_ = 0.0;
    bool voiceWavActive_ = false;
    bool wasSpeaking_ = false;
    bool wasRadioSpeech_ = false;

    static int threadEntry(SceSize args, void* argp);
    void threadLoop();
    void mixBuffer(int16_t* outStereo, const AudioSnapshot& s);

    bool loadWavFile(const char* path, WavSample& out);
    void freeWav(WavSample& s);
    void triggerOneShot(const WavSample& s, float gain);
    void buildFallbackSounds();
    static float sampleAt(const WavSample& s, double pos, bool loop);
    static float softLimit(float x);
};

} // namespace ac
