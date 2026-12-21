#include "AudioManager.h"
#include <pspaudio.h>
#include <pspthreadman.h>
#include <cstring>

namespace ir {

static constexpr int AUDIO_SAMPLES = 1024; // ~23.2 ms @ 44100 Hz
static int16_t g_audioBuf[2][AUDIO_SAMPLES * 2] __attribute__((aligned(64)));

static const char* kClipPaths[SFX_COUNT] = {
    "assets/audio/engine_idle.wav",
    "assets/audio/engine_rev.wav",
    "assets/audio/wind.wav",
    "assets/audio/rain.wav",
    "assets/audio/thunder.wav",
    "assets/audio/tire.wav",
    "assets/audio/horn.wav",
    "assets/audio/siren.wav",
    "assets/audio/passby.wav",
    "assets/audio/truck.wav",
    "assets/audio/chime.wav"
};

bool AudioManager::init() {
    std::memset(&sharedSnap_, 0, sizeof(sharedSnap_));
    sharedSnap_.masterVol = 0.85f;
    cHorn_ = cBump_ = cThunder_ = cChime_ = 0u;

    // Preload ALL audio strictly at startup — ZERO file I/O or malloc in audio thread!
    for (int i = 0; i < SFX_COUNT; ++i) {
        AudioLoader::loadMonoWav(kClipPaths[i], clips_[i]);
    }
    mixer_.init(clips_);

    channel_ = sceAudioChReserve(PSP_AUDIO_NEXT_CHANNEL, AUDIO_SAMPLES, PSP_AUDIO_FORMAT_STEREO);
    if (channel_ < 0) return false;

    semaId_ = sceKernelCreateSema("ir_aud_sema", 0, 1, 1, nullptr);
    running_ = true;

    AudioManager* self = this;
    threadId_ = sceKernelCreateThread("ir_audio_mix", &AudioManager::audioThreadEntry, 0x12, 0x10000, 0, nullptr);
    if (threadId_ >= 0) {
        sceKernelStartThread(threadId_, sizeof(self), &self);
    }
    return (threadId_ >= 0);
}

void AudioManager::shutdown() {
    running_ = false;
    if (threadId_ >= 0) {
        sceKernelWaitThreadEnd(threadId_, nullptr);
        sceKernelDeleteThread(threadId_);
        threadId_ = -1;
    }
    if (channel_ >= 0) {
        sceAudioChRelease(channel_);
        channel_ = -1;
    }
    if (semaId_ >= 0) {
        sceKernelDeleteSema(semaId_);
        semaId_ = -1;
    }
    for (int i = 0; i < SFX_COUNT; ++i) {
        AudioLoader::freeClip(clips_[i]);
    }
}

void AudioManager::pushSnapshot(const VehicleState& v, WeatherKind weather, float weatherStrength,
                                const AudioFlags& flags, float masterVolume, bool paused) {
    if (flags.horn) cHorn_++;
    if (flags.bump) cBump_++;
    if (flags.thunder) cThunder_++;
    if (flags.eventChime) cChime_++;

    // Non-blocking poll so the render/physics loop can NEVER stall waiting on audio!
    if (semaId_ >= 0 && sceKernelPollSema(semaId_, 1) == 0) {
        sharedSnap_.speedMps = v.speed;
        sharedSnap_.rpm = v.rpm;
        sharedSnap_.offRoad = v.offRoadFactor;
        sharedSnap_.braking = v.braking;
        sharedSnap_.rainActive = (weather == WEATHER_RAIN);
        sharedSnap_.snowActive = (weather == WEATHER_SNOW);
        sharedSnap_.weatherStrength = weatherStrength;
        sharedSnap_.passbyVol = flags.passbyVol;
        sharedSnap_.sirenVol = flags.sirenVol;
        sharedSnap_.masterVol = masterVolume;
        sharedSnap_.paused = paused;
        sharedSnap_.trigHorn = cHorn_;
        sharedSnap_.trigBump = cBump_;
        sharedSnap_.trigThunder = cThunder_;
        sharedSnap_.trigChime = cChime_;
        sceKernelSignalSema(semaId_, 1);
    }
}

int AudioManager::audioThreadEntry(unsigned int args, void* argp) {
    (void)args;
    AudioManager* self = *static_cast<AudioManager**>(argp);
    if (self) self->threadLoop();
    return 0;
}

void AudioManager::threadLoop() {
    int bufIdx = 0;
    while (running_) {
        AudioSnapshot localSnap;
        bool got = false;
        if (semaId_ >= 0 && sceKernelPollSema(semaId_, 1) == 0) {
            localSnap = sharedSnap_;
            sceKernelSignalSema(semaId_, 1);
            got = true;
        }
        if (got) mixer_.applySnapshot(localSnap);

        mixer_.renderStereoBlock(g_audioBuf[bufIdx], AUDIO_SAMPLES);
        sceAudioOutputBlocking(channel_, PSP_AUDIO_VOLUME_MAX, g_audioBuf[bufIdx]);
        bufIdx ^= 1;
    }
}

int AudioManager::getLoadedClipCount() const {
    int n = 0;
    for (int i = 0; i < SFX_COUNT; ++i) {
        if (clips_[i].loaded) n++;
    }
    return n;
}

uint32_t AudioManager::getAudioRamBytes() const {
    uint32_t total = sizeof(g_audioBuf);
    for (int i = 0; i < SFX_COUNT; ++i) {
        total += clips_[i].frameCount * sizeof(int16_t);
    }
    return total;
}

} // namespace ir
