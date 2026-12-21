#pragma once
#include "GameCore.h"
#include "TtsEngine.h"
#include <pspkernel.h>
#include <cstdint>

namespace ac {

struct FixedCursor {
    uint32_t idx;
    uint32_t frac; // 0..65535
};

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

    // Pending one-shot event triggers (consumed by audio thread)
    bool trigDoor;
    bool trigFare;
    bool trigThunder;
    float hornGain;
    float crashGain;

    // Pending radio chime flags (consumed by audio thread)
    bool trigRadioOpen;
};

struct VoiceRequest {
    bool pending;
    bool isRadio;
    uint8_t pitch;
    char clipId[32];
    char text[160];
};

class AudioManager {
public:
    bool enabled = true;
    bool ttsEnabled = true;
    bool ttsFallbackEnabled = false; // Real neural WAVs from voice/; robot buzz disabled by default

    void init();
    void sync(GameCore& core);
    void update(GameCore& core, float dt) { (void)dt; sync(core); }
    void shutdown();

private:
    static constexpr int AUDIO_SAMPLES = 1024; // ~23.2 ms @ 44100 Hz
    static constexpr int MAX_VOICE_FRAMES = 165375; // ~7.5 sec @ 22050 Hz mono PCM16 (330 KB/slot)
    static constexpr int MAX_ONESHOTS = 8;

    int channel_ = -1;
    SceUID audioThreadId_ = -1;
    SceUID loaderThreadId_ = -1;
    SceUID snapSema_ = -1;
    SceUID voiceSema_ = -1;
    SceUID voiceWakeSema_ = -1;
    volatile bool running_ = false;
    bool initialized_ = false;
    int bufIdx_ = 0;

    TtsEngine tts_;
    AudioSnapshot snap_{};
    AudioSnapshot cachedSnap_{}; // Used if audio thread polls semaphore while main thread writes

    // Pre-loaded SFX & ambient loops (loaded once in init(), NEVER in audio thread)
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

    // Double-buffered static voice slots (ZERO malloc/free/sceIo in audio thread!)
    int16_t* voiceSlotData_[2]{};
    WavSample voiceSlotMeta_[2]{};
    volatile int activeVoiceSlot_ = -1;
    volatile bool voiceReady_ = false;
    volatile bool voiceReadyRadio_ = false;
    int loaderWriteSlot_ = 0;

    VoiceRequest pendingLoad_{};

    // Overflow-proof fixed-point playback cursors (zero software double math on MIPS!)
    FixedCursor engIdlePos_{};
    FixedCursor engRevPos_{};
    FixedCursor ambPos_{};
    FixedCursor rainPos_{};
    FixedCursor sirenPos_{};
    FixedCursor voicePos_{};
    WavSample playingVoice_{};
    volatile int playingVoiceSlot_ = -1;
    bool voiceActive_ = false;
    bool wasSpeaking_ = false;
    bool wasRadioSpeech_ = false;

    // Smoothed gains (eliminate pops/clicks)
    float curDuck_ = 1.0f;
    float curTaxiAtten_ = 0.5f;
    float curRpm_ = 0.0f;
    float curThrottle_ = 0.0f;
    float curSirenVol_ = 0.0f;
    float curRainVol_ = 0.0f;

    struct OneShot {
        const WavSample* sample;
        FixedCursor pos;
        uint32_t step; // 16.16 fixed-point step
        float gain;
        bool active;
    };
    OneShot shots_[MAX_ONESHOTS]{};

    static int audioThreadEntry(SceSize args, void* argp);
    static int loaderThreadEntry(SceSize args, void* argp);
    void audioThreadLoop();
    void loaderThreadLoop();
    void mixBuffer(int16_t* outStereo, const AudioSnapshot& s);

    bool loadWavAlloc(const char* path, WavSample& out);
    bool loadWavInto(const char* path, int16_t* dst, int maxFrames, WavSample& out);
    void freeWav(WavSample& s);
    void triggerOneShot(const WavSample& s, float gain);
    void buildFallbackSounds();
    static float sampleAtFixed(const WavSample& s, FixedCursor pos, bool loop);
    static uint32_t rateToStep16(uint32_t sampleRate);
    static float softLimit(float x);
};

} // namespace ac
