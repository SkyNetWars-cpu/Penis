#include "AudioMixer.h"
#include "../core/Math.h"

namespace ir {

void AudioMixer::init(const WavClip* clips) {
    clips_ = clips;
    for (int i = 0; i < SFX_COUNT; ++i) {
        cur_[i] = {0u, 0u};
        curGain_[i] = 0.0f;
        tgtGain_[i] = 0.0f;
        pitch_[i] = 1.0f;
        oneShotActive_[i] = false;
    }
    lastHorn_ = lastBump_ = lastThunder_ = lastChime_ = 0u;
    masterVol_ = 0.85f;
    paused_ = false;
}

void AudioMixer::applySnapshot(const AudioSnapshot& snap) {
    masterVol_ = clampf(snap.masterVol, 0.0f, 1.0f);
    paused_ = snap.paused;

    float spdNorm = clampf(std::fabs(snap.speedMps) / 38.0f, 0.0f, 1.0f);
    float rpm = clampf(snap.rpm, 0.0f, 1.0f);

    // Continuous beds
    tgtGain_[SFX_ENGINE_IDLE] = lerpf(0.28f, 0.12f, rpm);
    pitch_[SFX_ENGINE_IDLE] = lerpf(0.85f, 1.38f, rpm);

    tgtGain_[SFX_ENGINE_REV] = lerpf(0.05f, 0.34f, rpm);
    pitch_[SFX_ENGINE_REV] = lerpf(0.72f, 1.68f, rpm);

    tgtGain_[SFX_WIND] = spdNorm * spdNorm * 0.24f;
    pitch_[SFX_WIND] = lerpf(0.82f, 1.35f, spdNorm);

    tgtGain_[SFX_RAIN] = snap.rainActive ? (0.34f * clampf(snap.weatherStrength, 0.0f, 1.0f)) :
                         snap.snowActive ? (0.10f * clampf(snap.weatherStrength, 0.0f, 1.0f)) : 0.0f;
    pitch_[SFX_RAIN] = snap.rainActive ? 1.0f : 0.65f;

    float tire = 0.0f;
    if (snap.braking && std::fabs(snap.speedMps) > 8.0f) tire = 0.28f;
    if (snap.offRoad > 0.1f && std::fabs(snap.speedMps) > 4.0f) tire = std::max(tire, snap.offRoad * 0.26f);
    tgtGain_[SFX_TIRE] = tire;
    pitch_[SFX_TIRE] = lerpf(0.82f, 1.25f, spdNorm);

    tgtGain_[SFX_SIREN] = clampf(snap.sirenVol, 0.0f, 1.0f) * 0.28f;
    pitch_[SFX_SIREN] = 1.0f;

    tgtGain_[SFX_PASSBY] = clampf(snap.passbyVol, 0.0f, 1.0f) * 0.36f;
    pitch_[SFX_PASSBY] = lerpf(0.88f, 1.22f, spdNorm);

    // Edge-triggered one-shots (never block audio thread!)
    if (snap.trigHorn != lastHorn_) {
        lastHorn_ = snap.trigHorn;
        cur_[SFX_HORN] = {0u, 0u};
        oneShotActive_[SFX_HORN] = true;
        curGain_[SFX_HORN] = 0.42f;
        pitch_[SFX_HORN] = 1.0f;
    }
    if (snap.trigBump != lastBump_) {
        lastBump_ = snap.trigBump;
        cur_[SFX_TRUCK] = {0u, 0u};
        oneShotActive_[SFX_TRUCK] = true;
        curGain_[SFX_TRUCK] = 0.28f;
        pitch_[SFX_TRUCK] = 0.85f;
    }
    if (snap.trigThunder != lastThunder_) {
        lastThunder_ = snap.trigThunder;
        cur_[SFX_THUNDER] = {0u, 0u};
        oneShotActive_[SFX_THUNDER] = true;
        curGain_[SFX_THUNDER] = 0.46f;
        pitch_[SFX_THUNDER] = 0.92f;
    }
    if (snap.trigChime != lastChime_) {
        lastChime_ = snap.trigChime;
        cur_[SFX_CHIME] = {0u, 0u};
        oneShotActive_[SFX_CHIME] = true;
        curGain_[SFX_CHIME] = 0.24f;
        pitch_[SFX_CHIME] = 1.0f;
    }
}

int32_t AudioMixer::sampleLoop(SfxId id, float pitchMul) {
    if (!clips_ || !clips_[id].loaded || clips_[id].frameCount < 2) return 0;
    const WavClip& c = clips_[id];
    FixedCursor& cur = cur_[id];

    uint32_t i0 = cur.idx;
    if (i0 >= c.frameCount) { i0 = 0; cur.idx = 0; }
    uint32_t i1 = (i0 + 1u < c.frameCount) ? (i0 + 1u) : 0u;

    int32_t s0 = c.samples[i0];
    int32_t s1 = c.samples[i1];
    int32_t out = s0 + (((s1 - s0) * static_cast<int32_t>(cur.frac >> 8)) >> 8);

    uint32_t step = static_cast<uint32_t>(
        (static_cast<uint64_t>(c.sampleRate) * 65536ull) / OUT_RATE * pitchMul
    );
    uint32_t nextFrac = cur.frac + step;
    cur.idx += (nextFrac >> 16);
    cur.frac = nextFrac & 0xFFFFu;
    if (cur.idx >= c.frameCount) cur.idx %= c.frameCount;
    return out;
}

int32_t AudioMixer::sampleOneShot(SfxId id, float pitchMul) {
    if (!oneShotActive_[id] || !clips_ || !clips_[id].loaded || clips_[id].frameCount < 2) {
        return 0;
    }
    const WavClip& c = clips_[id];
    FixedCursor& cur = cur_[id];
    if (cur.idx >= c.frameCount) {
        oneShotActive_[id] = false;
        return 0;
    }
    int32_t out = c.samples[cur.idx];
    uint32_t step = static_cast<uint32_t>(
        (static_cast<uint64_t>(c.sampleRate) * 65536ull) / OUT_RATE * pitchMul
    );
    uint32_t nextFrac = cur.frac + step;
    cur.idx += (nextFrac >> 16);
    cur.frac = nextFrac & 0xFFFFu;
    if (cur.idx >= c.frameCount) oneShotActive_[id] = false;
    return out;
}

void AudioMixer::renderStereoBlock(int16_t* outStereo, int frameCount) {
    if (paused_ || masterVol_ <= 0.001f) {
        for (int i = 0; i < frameCount * 2; ++i) outStereo[i] = 0;
        return;
    }

    // Smooth gain ramp per block to prevent clicks/crackling
    for (int i = 0; i < SFX_COUNT; ++i) {
        if (i == SFX_HORN || i == SFX_TRUCK || i == SFX_THUNDER || i == SFX_CHIME) continue;
        curGain_[i] += (tgtGain_[i] - curGain_[i]) * 0.25f;
    }

    const int32_t masterQ = static_cast<int32_t>(masterVol_ * 256.0f);
    int32_t gLoop[SFX_COUNT];
    for (int i = 0; i < SFX_COUNT; ++i) gLoop[i] = static_cast<int32_t>(curGain_[i] * 256.0f);

    for (int f = 0; f < frameCount; ++f) {
        int32_t mix = 0;
        if (gLoop[SFX_ENGINE_IDLE] > 2) mix += (sampleLoop(SFX_ENGINE_IDLE, pitch_[SFX_ENGINE_IDLE]) * gLoop[SFX_ENGINE_IDLE]) >> 8;
        if (gLoop[SFX_ENGINE_REV]  > 2) mix += (sampleLoop(SFX_ENGINE_REV,  pitch_[SFX_ENGINE_REV])  * gLoop[SFX_ENGINE_REV])  >> 8;
        if (gLoop[SFX_WIND]        > 2) mix += (sampleLoop(SFX_WIND,        pitch_[SFX_WIND])        * gLoop[SFX_WIND])        >> 8;
        if (gLoop[SFX_RAIN]        > 2) mix += (sampleLoop(SFX_RAIN,        pitch_[SFX_RAIN])        * gLoop[SFX_RAIN])        >> 8;
        if (gLoop[SFX_TIRE]        > 2) mix += (sampleLoop(SFX_TIRE,        pitch_[SFX_TIRE])        * gLoop[SFX_TIRE])        >> 8;
        if (gLoop[SFX_SIREN]       > 2) mix += (sampleLoop(SFX_SIREN,       pitch_[SFX_SIREN])       * gLoop[SFX_SIREN])       >> 8;
        if (gLoop[SFX_PASSBY]      > 2) mix += (sampleLoop(SFX_PASSBY,      pitch_[SFX_PASSBY])      * gLoop[SFX_PASSBY])      >> 8;

        if (oneShotActive_[SFX_HORN])    mix += (sampleOneShot(SFX_HORN,    pitch_[SFX_HORN])    * gLoop[SFX_HORN])    >> 8;
        if (oneShotActive_[SFX_TRUCK])   mix += (sampleOneShot(SFX_TRUCK,   pitch_[SFX_TRUCK])   * gLoop[SFX_TRUCK])   >> 8;
        if (oneShotActive_[SFX_THUNDER]) mix += (sampleOneShot(SFX_THUNDER, pitch_[SFX_THUNDER]) * gLoop[SFX_THUNDER]) >> 8;
        if (oneShotActive_[SFX_CHIME])   mix += (sampleOneShot(SFX_CHIME,   pitch_[SFX_CHIME])   * gLoop[SFX_CHIME])   >> 8;

        mix = (mix * masterQ) >> 8;
        // Soft saturation limiter (prevents harsh digital clipping crackles!)
        if (mix > 26000) mix = 26000 + ((mix - 26000) >> 2);
        else if (mix < -26000) mix = -26000 + ((mix + 26000) >> 2);
        if (mix > 32700) mix = 32700;
        if (mix < -32700) mix = -32700;

        int16_t s = static_cast<int16_t>(mix);
        outStereo[f * 2] = s;
        outStereo[f * 2 + 1] = s;
    }
}

} // namespace ir
