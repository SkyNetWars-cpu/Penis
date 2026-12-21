#include "TtsEngine.h"
#include "MathUtil.h"
#include <cmath>

namespace ac {

uint32_t TtsEngine::decodeUtf8(const char*& p) {
    unsigned char c0 = static_cast<unsigned char>(*p);
    if (c0 == 0) return 0;
    if (c0 < 0x80) { p++; return c0; }
    if ((c0 & 0xE0) == 0xC0 && p[1] != 0) {
        uint32_t cp = ((c0 & 0x1Fu) << 6) | (static_cast<unsigned char>(p[1]) & 0x3Fu);
        p += 2;
        return cp;
    }
    if ((c0 & 0xF0) == 0xE0 && p[1] != 0 && p[2] != 0) {
        uint32_t cp = ((c0 & 0x0Fu) << 12) | ((static_cast<unsigned char>(p[1]) & 0x3Fu) << 6) |
                      (static_cast<unsigned char>(p[2]) & 0x3Fu);
        p += 3;
        return cp;
    }
    p++;
    return ' ';
}

void TtsEngine::charToPhoneme(uint32_t cp, Phoneme& out) {
    // Normalize Cyrillic lowercase to uppercase (U+0430..U+044F -> U+0410..U+042F, ё->Ё)
    if (cp >= 0x0430 && cp <= 0x044F) cp -= 0x20;
    if (cp == 0x0451) cp = 0x0401;
    // Normalize ASCII lowercase
    if (cp >= 'a' && cp <= 'z') cp -= 32;

    out = {0, 400.0f, 1200.0f, 0.040f, 0.0f};
    switch (cp) {
        case ' ': out = {0, 0, 0, 0.036f, 0.0f}; break;
        case ',': out = {0, 0, 0, 0.11f,  0.0f}; break;
        case '.': case '!': case '?': out = {0, 0, 0, 0.16f, 0.0f}; break;

        // Russian vowels (also map English equivalents)
        case 0x0410: case 'A': out = {1, 730, 1180, 0.088f, 1.0f}; break; // А
        case 0x042F:           out = {1, 680, 1650, 0.090f, 1.0f}; break; // Я
        case 0x041E: case 'O': out = {1, 490,  860, 0.086f, 0.96f}; break; // О
        case 0x0401:           out = {1, 460, 1320, 0.092f, 1.0f}; break; // Ё
        case 0x0423: case 'U': out = {1, 320,  760, 0.084f, 0.90f}; break; // У
        case 0x042E:           out = {1, 310, 1780, 0.092f, 0.95f}; break; // Ю
        case 0x0415: case 0x042D: case 'E': out = {1, 520, 1860, 0.082f, 0.96f}; break; // Е/Э
        case 0x0418: case 'I': out = {1, 290, 2240, 0.080f, 0.94f}; break; // И
        case 0x042B: case 'Y': out = {1, 380, 1480, 0.078f, 0.88f}; break; // Ы
        case 0x0419:           out = {1, 300, 2120, 0.048f, 0.72f}; break; // Й

        // Nasals / Liquids
        case 0x041C: case 'M': out = {4, 280,  960, 0.056f, 0.56f}; break;
        case 0x041D: case 'N': out = {4, 300, 1420, 0.054f, 0.54f}; break;
        case 0x041B: case 'L': out = {4, 360, 1180, 0.052f, 0.60f}; break;
        case 0x0420: case 'R': out = {4, 420, 1360, 0.050f, 0.64f}; break;

        // Voiced fricatives
        case 0x0412: case 'V': out = {2, 340, 1080, 0.050f, 0.48f}; break;
        case 0x0417: case 'Z': out = {2, 360, 2000, 0.056f, 0.52f}; break;
        case 0x0416:           out = {2, 420, 1650, 0.062f, 0.56f}; break; // Ж

        // Unvoiced fricatives
        case 0x0421: case 'S': out = {3, 450, 3200, 0.062f, 0.46f}; break;
        case 0x0428: case 0x0429: out = {3, 420, 2100, 0.068f, 0.52f}; break; // Ш/Щ
        case 0x0424: case 'F': out = {3, 400, 1550, 0.056f, 0.36f}; break;
        case 0x0425: case 'H': out = {3, 520, 1420, 0.054f, 0.34f}; break; // Х
        case 0x0426: case 0x0427: out = {3, 440, 2600, 0.060f, 0.48f}; break; // Ц/Ч

        // Plosives (short transient burst)
        case 0x0411: case 'B': case 0x0414: case 'D': case 0x0413: case 'G':
            out = {5, 340, 1280, 0.044f, 0.58f}; break;
        case 0x041F: case 'P': case 0x0422: case 'T': case 0x041A: case 'K':
            out = {5, 480, 1920, 0.042f, 0.42f}; break;

        default:
            out = {0, 0, 0, 0.0f, 0.0f};
            break;
    }
}

void TtsEngine::reset() {
    seqLen_ = 0;
    seqIdx_ = 0;
    phTimer_ = 0.0f;
    active_ = false;
    r1_ = r2_ = r3_ = p1_ = p2_ = p3_ = 0.0f;
    hpPrev_ = lpOut_ = 0.0f;
    curSample_ = lastSample_ = 0.0f;
}

void TtsEngine::speak(const char* utf8Text, uint8_t voicePitch, bool isRadio) {
    reset();
    if (!utf8Text || !utf8Text[0]) return;

    radio_ = isRadio;
    baseF0_ = (voicePitch == 0) ? 116.0f : (voicePitch == 2 ? 208.0f : 152.0f);

    const char* p = utf8Text;
    while (*p && seqLen_ < MAX_PHONEMES) {
        uint32_t cp = decodeUtf8(p);
        Phoneme ph{};
        charToPhoneme(cp, ph);
        if (ph.dur > 0.005f) seq_[seqLen_++] = ph;
    }
    if (seqLen_ > 0) {
        active_ = true;
        totalPhonemes_ = seqLen_;
        seqIdx_ = 0;
        phTimer_ = seq_[0].dur;
    }
}

void TtsEngine::stop() {
    active_ = false;
    seqLen_ = 0;
}

float TtsEngine::nextSample() {
    if (!active_) return 0.0f;

    halfStep_ = !halfStep_;
    if (halfStep_) {
        // Linear interpolation between 22050 Hz vocal tract steps
        return (lastSample_ + curSample_) * 0.5f;
    }

    const float sr = 22050.0f;
    const Phoneme& ph = seq_[seqIdx_];
    phTimer_ -= 1.0f / sr;
    if (phTimer_ <= 0.0f) {
        seqIdx_++;
        if (seqIdx_ >= seqLen_) {
            active_ = false;
            lastSample_ = curSample_;
            curSample_ = 0.0f;
            return 0.0f;
        }
        phTimer_ = seq_[seqIdx_].dur;
    }

    // Natural intonation contour: slightly rising at start, gentle fall at end
    float prog = static_cast<float>(seqIdx_) / static_cast<float>(totalPhonemes_ > 1 ? totalPhonemes_ : 1);
    float f0 = baseF0_ * (1.06f - 0.18f * prog + 0.05f * std::sin(prog * 14.0f));
    glotPhase_ += f0 / sr;
    if (glotPhase_ >= 1.0f) glotPhase_ -= 1.0f;

    // Soft Rosenberg glottal pulse + white aspiration noise
    float glot = (glotPhase_ < 0.42f) ? std::sin((glotPhase_ / 0.42f) * PI_F * 0.5f)
               : (glotPhase_ < 0.62f) ? std::cos(((glotPhase_ - 0.42f) / 0.20f) * PI_F * 0.5f)
               : 0.0f;
    glot -= 0.28f;

    rng_ = rng_ * 1664525u + 1013904223u;
    float noise = (static_cast<int32_t>(rng_ >> 16) - 32768) / 32768.0f;

    float exc = 0.0f;
    float envPos = clampf(1.0f - (phTimer_ / (ph.dur > 0.005f ? ph.dur : 0.05f)), 0.0f, 1.0f);
    float env = std::sin(envPos * PI_F);
    if (ph.kind == 1) exc = glot * 1.15f + noise * 0.06f;
    else if (ph.kind == 2) exc = glot * 0.62f + noise * 0.34f;
    else if (ph.kind == 3) exc = noise * 0.58f;
    else if (ph.kind == 4) exc = glot * 0.78f + noise * 0.04f;
    else if (ph.kind == 5) exc = (envPos < 0.35f) ? (noise * 0.75f + glot * 0.35f) : (glot * 0.45f);

    // Two-pole resonant formant filters (F1 & F2)
    float w1 = TWO_PI_F * ph.f1 / sr;
    float w2 = TWO_PI_F * ph.f2 / sr;
    float bw1 = 0.90f, bw2 = 0.87f;

    float y1 = exc * 0.22f + 2.0f * bw1 * std::cos(w1) * r1_ - bw1 * bw1 * p1_;
    p1_ = r1_; r1_ = y1;
    float y2 = exc * 0.16f + 2.0f * bw2 * std::cos(w2) * r2_ - bw2 * bw2 * p2_;
    p2_ = r2_; r2_ = y2;

    float sig = (y1 * 0.65f + y2 * 0.45f) * ph.amp * (0.28f + 0.72f * env);
    if (ph.kind == 3) sig += noise * ph.amp * 0.32f * env;

    // Radio bandpass filter + subtle squelch hiss for dispatcher & auto-taxi
    if (radio_) {
        float hp = sig - hpPrev_;
        hpPrev_ += (sig - hpPrev_) * 0.12f;
        lpOut_ += (hp - lpOut_) * 0.42f;
        sig = lpOut_ * 1.45f + noise * 0.018f;
    }

    lastSample_ = curSample_;
    curSample_ = clampf(sig, -0.95f, 0.95f);
    return curSample_;
}

} // namespace ac
