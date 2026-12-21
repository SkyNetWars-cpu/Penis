#include "audio.h"
#include <pspaudio.h>
#include <cmath>
#include <cstdint>

namespace ac {

static int16_t audioBuf[PSP_AUDIO_SAMPLE_ALIGN(512) * 2];

void PspAudio::init() {
    if (initialized_) return;
    channel_ = sceAudioChReserve(PSP_AUDIO_NEXT_CHANNEL, 512, PSP_AUDIO_FORMAT_STEREO);
    initialized_ = (channel_ >= 0);
}

void PspAudio::update(const Simulation& sim) {
    if (!initialized_ || channel_ < 0) return;

    // Never block the 30/60 FPS render loop if the audio hardware buffer is still full
    if (sceAudioGetChannelRestLength(channel_) > 256) return;

    const float sr = 44100.0f;
    const float taxiSpd = sim.getTaxi().speed;
    const float engFreq = 48.0f + (taxiSpd / 195.0f) * 65.0f;
    const float rainAmp = sim.rainIntensity * 1400.0f;
    const bool hasEvent = (sim.eventRemaining > 0.0f);

    static uint32_t noise = 42;
    for (int i = 0; i < 512; ++i) {
        phase_ += (6.2831853f * engFreq) / sr;
        if (phase_ > 6.2831853f) phase_ -= 6.2831853f;
        float eng = std::sin(phase_) * 900.0f;

        noise = noise * 1664525u + 1013904223u;
        float n = (static_cast<int32_t>(noise >> 16) - 32768) / 32768.0f;
        float amb = n * (320.0f + rainAmp);

        float siren = 0.0f;
        if (hasEvent) {
            sirenPhase_ += (6.2831853f * (680.0f + std::sin(sim.simTime * 4.5f) * 180.0f)) / sr;
            if (sirenPhase_ > 6.2831853f) sirenPhase_ -= 6.2831853f;
            siren = std::sin(sirenPhase_) * 450.0f;
        }

        int32_t sample = static_cast<int32_t>(eng + amb + siren);
        if (sample > 32000) sample = 32000;
        if (sample < -32000) sample = -32000;
        audioBuf[i * 2] = static_cast<int16_t>(sample);
        audioBuf[i * 2 + 1] = static_cast<int16_t>(sample);
    }

    sceAudioOutput(channel_, PSP_AUDIO_VOLUME_MAX / 2, audioBuf);
}

void PspAudio::shutdown() {
    if (initialized_ && channel_ >= 0) {
        sceAudioChRelease(channel_);
        channel_ = -1;
        initialized_ = false;
    }
}

} // namespace ac
