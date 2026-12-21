#pragma once
#include <cstdint>

namespace ac {

// Lightweight offline Russian/English formant TTS synthesizer for Sony PSP.
// Runs in zero-allocation fixed buffers at 22050 Hz (upsampled 2x to 44100 Hz in mixer).
class TtsEngine {
public:
    void reset();
    void speak(const char* utf8Text, uint8_t voicePitch, bool isRadio);
    void stop();
    bool isSpeaking() const { return active_; }

    // Pull one 44100 Hz sample (internally steps 22050 Hz vocal tract)
    float nextSample();

private:
    struct Phoneme {
        uint8_t kind;   // 0=pause, 1=vowel, 2=voiced fric, 3=unvoiced fric, 4=nasal/liq, 5=plosive
        float f1, f2;   // formant frequencies (Hz)
        float dur;      // seconds
        float amp;      // gain
    };

    static constexpr int MAX_PHONEMES = 128;
    Phoneme seq_[MAX_PHONEMES]{};
    int seqLen_ = 0;
    int seqIdx_ = 0;
    float phTimer_ = 0.0f;
    bool active_ = false;
    bool radio_ = false;
    bool halfStep_ = false;
    float baseF0_ = 140.0f;
    float curSample_ = 0.0f;
    float lastSample_ = 0.0f;
    float glotPhase_ = 0.0f;
    float r1_ = 0.0f, r2_ = 0.0f, r3_ = 0.0f;
    float p1_ = 0.0f, p2_ = 0.0f, p3_ = 0.0f;
    float hpPrev_ = 0.0f, lpOut_ = 0.0f;
    uint32_t rng_ = 0x13572468u;
    int totalPhonemes_ = 1;

    static uint32_t decodeUtf8(const char*& p);
    static void charToPhoneme(uint32_t cp, Phoneme& out);
};

} // namespace ac
