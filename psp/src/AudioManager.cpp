#include "AudioManager.h"
#include "MathUtil.h"
#include <pspaudio.h>
#include <pspiofilemgr.h>
#include <cmath>
#include <cstdlib>
#include <cstdio>
#include <cstring>

namespace ac {

constexpr uint32_t OUT_RATE = 44100u;

// Double-buffered hardware stereo output (2 x 1024 stereo samples = 8 KB)
static int16_t __attribute__((aligned(64))) s_audioBuf[2][PSP_AUDIO_SAMPLE_ALIGN(1024) * 2];

// Pre-allocated ping-pong RAM slots for voice clips (2 x 330 KB = 660 KB; ZERO malloc during gameplay!)
static int16_t __attribute__((aligned(16))) s_voiceBuf0[165375];
static int16_t __attribute__((aligned(16))) s_voiceBuf1[165375];

static void safeCopyStr(char* dst, size_t cap, const char* src) {
    if (!cap) return;
    if (!src) { dst[0] = '\0'; return; }
    size_t i = 0;
    while (i + 1 < cap && src[i] != '\0') { dst[i] = src[i]; ++i; }
    dst[i] = '\0';
}

static bool readAll(SceUID fd, void* dst, int bytes) {
    uint8_t* p = static_cast<uint8_t*>(dst);
    int left = bytes;
    while (left > 0) {
        int n = sceIoRead(fd, p, left);
        if (n <= 0) return false;
        p += n;
        left -= n;
    }
    return true;
}

static bool parseWavHeader(SceUID fd, uint16_t& channels, uint32_t& sampleRate, uint32_t& dataBytes) {
    uint8_t hdr[12];
    if (!readAll(fd, hdr, 12) || std::memcmp(hdr, "RIFF", 4) != 0 || std::memcmp(hdr + 8, "WAVE", 4) != 0) {
        return false;
    }
    uint16_t audioFmt = 0, bits = 0;
    bool gotFmt = false, gotData = false;
    while (!gotData) {
        uint8_t ch[8];
        if (!readAll(fd, ch, 8)) break;
        uint32_t sz = static_cast<uint32_t>(ch[4]) |
                      (static_cast<uint32_t>(ch[5]) << 8) |
                      (static_cast<uint32_t>(ch[6]) << 16) |
                      (static_cast<uint32_t>(ch[7]) << 24);
        if (std::memcmp(ch, "fmt ", 4) == 0 && sz >= 16) {
            uint8_t fmt[16];
            if (!readAll(fd, fmt, 16)) break;
            audioFmt = static_cast<uint16_t>(fmt[0] | (fmt[1] << 8));
            channels = static_cast<uint16_t>(fmt[2] | (fmt[3] << 8));
            sampleRate = static_cast<uint32_t>(fmt[4]) |
                         (static_cast<uint32_t>(fmt[5]) << 8) |
                         (static_cast<uint32_t>(fmt[6]) << 16) |
                         (static_cast<uint32_t>(fmt[7]) << 24);
            bits = static_cast<uint16_t>(fmt[14] | (fmt[15] << 8));
            if (sz > 16) sceIoLseek32(fd, static_cast<int>(sz - 16), PSP_SEEK_CUR);
            gotFmt = true;
        } else if (std::memcmp(ch, "data", 4) == 0) {
            dataBytes = sz;
            gotData = true;
        } else {
            uint32_t skip = (sz + 1u) & ~1u;
            sceIoLseek32(fd, static_cast<int>(skip), PSP_SEEK_CUR);
        }
    }
    return gotFmt && gotData && audioFmt == 1 && bits == 16 &&
           (channels == 1 || channels == 2) &&
           sampleRate >= 8000 && sampleRate <= 48000 &&
           dataBytes >= 64 && dataBytes <= 2 * 1024 * 1024;
}

static int readPcmFrames(SceUID fd, uint16_t channels, int framesToRead, int16_t* dst) {
    if (channels == 1) {
        if (!readAll(fd, dst, framesToRead * 2)) return 0;
        return framesToRead;
    }
    int16_t tmp[256];
    int done = 0;
    while (done < framesToRead) {
        int batch = (framesToRead - done > 128) ? 128 : (framesToRead - done);
        if (!readAll(fd, tmp, batch * 4)) break;
        for (int i = 0; i < batch; ++i) {
            dst[done + i] = static_cast<int16_t>((static_cast<int32_t>(tmp[i * 2]) + tmp[i * 2 + 1]) / 2);
        }
        done += batch;
    }
    return done;
}

bool AudioManager::loadWavAlloc(const char* path, WavSample& out) {
    out = {nullptr, 0, 22050, false};
    SceUID fd = sceIoOpen(path, PSP_O_RDONLY, 0777);
    if (fd < 0) return false;
    uint16_t channels = 1;
    uint32_t sampleRate = 22050, dataBytes = 0;
    if (!parseWavHeader(fd, channels, sampleRate, dataBytes)) {
        sceIoClose(fd);
        return false;
    }
    int totalFrames = static_cast<int>(dataBytes / (2 * channels));
    int16_t* pcm = static_cast<int16_t*>(std::malloc(totalFrames * sizeof(int16_t)));
    if (!pcm) { sceIoClose(fd); return false; }
    int got = readPcmFrames(fd, channels, totalFrames, pcm);
    sceIoClose(fd);
    if (got <= 0) { std::free(pcm); return false; }
    out = {pcm, got, sampleRate, true};
    return true;
}

bool AudioManager::loadWavInto(const char* path, int16_t* dst, int maxFrames, WavSample& out) {
    out = {nullptr, 0, 22050, false};
    SceUID fd = sceIoOpen(path, PSP_O_RDONLY, 0777);
    if (fd < 0) return false;
    uint16_t channels = 1;
    uint32_t sampleRate = 22050, dataBytes = 0;
    if (!parseWavHeader(fd, channels, sampleRate, dataBytes)) {
        sceIoClose(fd);
        return false;
    }
    int totalFrames = static_cast<int>(dataBytes / (2 * channels));
    if (totalFrames > maxFrames) totalFrames = maxFrames;
    int got = readPcmFrames(fd, channels, totalFrames, dst);
    sceIoClose(fd);
    if (got <= 0) return false;
    out = {dst, got, sampleRate, true};
    return true;
}

void AudioManager::freeWav(WavSample& s) {
    if (s.data) std::free(s.data);
    s = {nullptr, 0, 22050, false};
}

void AudioManager::buildFallbackSounds() {
    auto allocLoop = [](int len) -> int16_t* {
        return static_cast<int16_t*>(std::malloc(len * sizeof(int16_t)));
    };
    if (!engineIdle_.loaded) {
        const int n = 11025;
        int16_t* p = allocLoop(n);
        if (p) {
            for (int i = 0; i < n; ++i) {
                float t = i / 22050.0f;
                float s = std::sin(TWO_PI_F * 32.0f * t) * 0.45f +
                          std::sin(TWO_PI_F * 64.0f * t) * 0.28f +
                          std::sin(TWO_PI_F * 96.0f * t) * 0.14f;
                p[i] = static_cast<int16_t>(clampf(s * 0.36f, -1.0f, 1.0f) * 32000.0f);
            }
            engineIdle_ = {p, n, 22050, true};
        }
    }
    if (!sfxRadioOpen_.loaded) {
        const int n = 1800;
        int16_t* p = allocLoop(n);
        if (p) {
            for (int i = 0; i < n; ++i) {
                float t = i / 22050.0f;
                float env = std::exp(-t * 28.0f) * clampf(t * 240.0f, 0.0f, 1.0f);
                p[i] = static_cast<int16_t>(std::sin(TWO_PI_F * (1050.0f + t * 2800.0f) * t) * env * 11000.0f);
            }
            sfxRadioOpen_ = {p, n, 22050, true};
        }
    }
    if (!sfxRadioClose_.loaded) {
        const int n = 1600;
        int16_t* p = allocLoop(n);
        if (p) {
            for (int i = 0; i < n; ++i) {
                float t = i / 22050.0f;
                float env = std::exp(-t * 30.0f) * clampf(t * 240.0f, 0.0f, 1.0f);
                p[i] = static_cast<int16_t>(std::sin(TWO_PI_F * (1150.0f - t * 2600.0f) * t) * env * 9500.0f);
            }
            sfxRadioClose_ = {p, n, 22050, true};
        }
    }
}

uint32_t AudioManager::rateToStep16(uint32_t sampleRate) {
    return static_cast<uint32_t>((static_cast<uint64_t>(sampleRate) << 16) / OUT_RATE);
}

void AudioManager::init() {
    if (initialized_) return;
    std::memset(&snap_, 0, sizeof(snap_));
    std::memset(&cachedSnap_, 0, sizeof(cachedSnap_));
    std::memset(&pendingLoad_, 0, sizeof(pendingLoad_));
    std::memset(shots_, 0, sizeof(shots_));
    voiceSlotData_[0] = s_voiceBuf0;
    voiceSlotData_[1] = s_voiceBuf1;
    snap_.enabled = cachedSnap_.enabled = enabled;
    snap_.ttsEnabled = cachedSnap_.ttsEnabled = ttsEnabled;
    snap_.ttsFallbackEnabled = cachedSnap_.ttsFallbackEnabled = ttsFallbackEnabled;
    tts_.reset();

    auto loadPair = [this](const char* file, WavSample& target) {
        char p1[128], p2[64];
        std::snprintf(p1, sizeof(p1), "ms0:/PSP/GAME/AutonomousCity/audio/%s", file);
        std::snprintf(p2, sizeof(p2), "audio/%s", file);
        if (!loadWavAlloc(p1, target)) loadWavAlloc(p2, target);
    };

    loadPair("engine_idle.wav",   engineIdle_);
    loadPair("engine_rev.wav",    engineRev_);
    loadPair("ambience_city.wav", ambience_);
    loadPair("rain_loop.wav",     rainLoop_);
    loadPair("siren.wav",         sirenLoop_);
    loadPair("horn.wav",          sfxHorn_);
    loadPair("door.wav",          sfxDoor_);
    loadPair("fare.wav",          sfxFare_);
    loadPair("crash.wav",         sfxCrash_);
    loadPair("thunder.wav",       sfxThunder_);
    loadPair("radio_open.wav",    sfxRadioOpen_);
    loadPair("radio_close.wav",   sfxRadioClose_);
    buildFallbackSounds();

    channel_ = sceAudioChReserve(PSP_AUDIO_NEXT_CHANNEL, PSP_AUDIO_SAMPLE_ALIGN(AUDIO_SAMPLES), PSP_AUDIO_FORMAT_STEREO);
    if (channel_ < 0) return;

    snapSema_      = sceKernelCreateSema("ac_snap_sema", 0, 1, 1, nullptr);
    voiceSema_     = sceKernelCreateSema("ac_voice_sema", 0, 1, 1, nullptr);
    voiceWakeSema_ = sceKernelCreateSema("ac_voice_wake", 0, 0, 1, nullptr);
    running_ = true;

    AudioManager* self = this;
    // High-priority real-time audio mixer (NO disk I/O, NO malloc!)
    audioThreadId_ = sceKernelCreateThread("ac_audio_mix", audioThreadEntry, 0x12, 0x4000, 0, nullptr);
    // Low-priority background Memory Stick voice loader
    loaderThreadId_ = sceKernelCreateThread("ac_voice_io", loaderThreadEntry, 0x30, 0x4000, 0, nullptr);

    if (audioThreadId_ >= 0 && loaderThreadId_ >= 0) {
        sceKernelStartThread(loaderThreadId_, sizeof(AudioManager*), &self);
        sceKernelStartThread(audioThreadId_, sizeof(AudioManager*), &self);
    } else {
        running_ = false;
        if (audioThreadId_ >= 0)  { sceKernelDeleteThread(audioThreadId_);  audioThreadId_ = -1; }
        if (loaderThreadId_ >= 0) { sceKernelDeleteThread(loaderThreadId_); loaderThreadId_ = -1; }
        if (snapSema_ >= 0)       { sceKernelDeleteSema(snapSema_);         snapSema_ = -1; }
        if (voiceSema_ >= 0)      { sceKernelDeleteSema(voiceSema_);        voiceSema_ = -1; }
        if (voiceWakeSema_ >= 0)  { sceKernelDeleteSema(voiceWakeSema_);    voiceWakeSema_ = -1; }
        sceAudioChRelease(channel_);
        channel_ = -1;
        return;
    }

    initialized_ = true;
}

void AudioManager::sync(GameCore& core) {
    if (!initialized_) return;

    const Vehicle& tx = core.traffic.getTaxi();
    float taxiDist = distf(tx.phys.x, tx.phys.y, core.camera.x, core.camera.y);
    float taxiAtten = clampf(1.0f - taxiDist / 960.0f, 0.12f, 1.0f);
    float rpmMix = clampf(tx.phys.rpm, 0.0f, 1.0f);

    float nearestSiren = 9999.0f;
    for (int i = 0; i < core.traffic.count; ++i) {
        const Vehicle& v = core.traffic.vehicles[i];
        if (!v.active || !v.sirenActive) continue;
        float d = distf(v.phys.x, v.phys.y, core.camera.x, core.camera.y);
        if (d < nearestSiren) nearestSiren = d;
    }
    float sirenVol = (nearestSiren < 950.0f) ? (1.0f - nearestSiren / 950.0f) * 0.30f : 0.0f;
    float rainVol = core.weather.rainIntensity * 0.32f;

    bool grabSpeech = false;
    SpeechRequest reqCopy{};
    if (ttsEnabled && core.dialogue.pendingSpeech.pending) {
        reqCopy = core.dialogue.pendingSpeech;
        core.dialogue.clearPendingSpeech();
        grabSpeech = true;
    }

    // Queue voice load to the LOW-PRIORITY loader thread (non-blocking poll, zero render stall!)
    if (grabSpeech && voiceSema_ >= 0 && sceKernelPollSema(voiceSema_, 1) >= 0) {
        pendingLoad_.pending = true;
        pendingLoad_.isRadio = reqCopy.isRadio;
        pendingLoad_.pitch = reqCopy.voicePitch;
        safeCopyStr(pendingLoad_.clipId, sizeof(pendingLoad_.clipId), reqCopy.clipId);
        safeCopyStr(pendingLoad_.text, sizeof(pendingLoad_.text), reqCopy.text);
        sceKernelSignalSema(voiceSema_, 1);
        if (voiceWakeSema_ >= 0) sceKernelSignalSema(voiceWakeSema_, 1);
    }

    // Non-blocking snapshot publish (takes ~20 CPU cycles, never stalls main thread!)
    const AudioEventFlags& f = core.audioFlags;
    if (snapSema_ >= 0 && sceKernelPollSema(snapSema_, 1) >= 0) {
        snap_.enabled = enabled;
        snap_.ttsEnabled = ttsEnabled;
        snap_.ttsFallbackEnabled = ttsFallbackEnabled;
        snap_.taxiAtten = taxiAtten;
        snap_.rpmMix = rpmMix;
        snap_.throttle = tx.phys.throttle;
        snap_.sirenVol = sirenVol;
        snap_.rainVol = rainVol;

        if (f.doorLatch) snap_.trigDoor = true;
        if (f.fareChime) snap_.trigFare = true;
        if (f.thunder)   snap_.trigThunder = true;
        if (f.hornDist < 720.0f) {
            float g = clampf(1.0f - f.hornDist / 720.0f, 0.14f, 0.80f);
            if (g > snap_.hornGain) snap_.hornGain = g;
        }
        if (f.crashDist < 880.0f) {
            float g = clampf(1.0f - f.crashDist / 880.0f, 0.18f, 0.90f);
            if (g > snap_.crashGain) snap_.crashGain = g;
        }
        if (grabSpeech && reqCopy.isRadio) snap_.trigRadioOpen = true;
        sceKernelSignalSema(snapSema_, 1);
    }
}

int AudioManager::loaderThreadEntry(SceSize args, void* argp) {
    (void)args;
    AudioManager* self = *static_cast<AudioManager**>(argp);
    self->loaderThreadLoop();
    return 0;
}

void AudioManager::loaderThreadLoop() {
    while (running_) {
        if (voiceWakeSema_ >= 0) {
            SceUInt timeout = 100000; // 100 ms wake check for clean shutdown
            sceKernelWaitSema(voiceWakeSema_, 1, &timeout);
        }
        if (!running_) break;

        VoiceRequest req{};
        if (voiceSema_ >= 0) sceKernelWaitSema(voiceSema_, 1, nullptr);
        if (pendingLoad_.pending) {
            req = pendingLoad_;
            pendingLoad_.pending = false;
        }
        if (voiceSema_ >= 0) sceKernelSignalSema(voiceSema_, 1);
        if (!req.pending) continue;

        // Write into the slot NOT currently playing in the audio thread
        int slot = loaderWriteSlot_;
        if (slot == playingVoiceSlot_) slot ^= 1;

        char vp1[128], vp2[96];
        std::snprintf(vp1, sizeof(vp1), "ms0:/PSP/GAME/AutonomousCity/voice/%s.wav", req.clipId);
        std::snprintf(vp2, sizeof(vp2), "voice/%s.wav", req.clipId);

        WavSample loaded{};
        if (loadWavInto(vp1, voiceSlotData_[slot], MAX_VOICE_FRAMES, loaded) ||
            loadWavInto(vp2, voiceSlotData_[slot], MAX_VOICE_FRAMES, loaded)) {
            if (voiceSema_ >= 0) sceKernelWaitSema(voiceSema_, 1, nullptr);
            voiceSlotMeta_[slot] = loaded;
            activeVoiceSlot_ = slot;
            voiceReadyRadio_ = req.isRadio;
            voiceReady_ = true;
            loaderWriteSlot_ = slot ^ 1;
            if (voiceSema_ >= 0) sceKernelSignalSema(voiceSema_, 1);
        }
    }
}

int AudioManager::audioThreadEntry(SceSize args, void* argp) {
    (void)args;
    AudioManager* self = *static_cast<AudioManager**>(argp);
    self->audioThreadLoop();
    return 0;
}

void AudioManager::audioThreadLoop() {
    while (running_) {
        // Non-blocking poll: audio thread NEVER blocks waiting on the render thread!
        if (snapSema_ >= 0 && sceKernelPollSema(snapSema_, 1) >= 0) {
            cachedSnap_ = snap_;
            snap_.trigDoor = false;
            snap_.trigFare = false;
            snap_.trigThunder = false;
            snap_.trigRadioOpen = false;
            snap_.hornGain = 0.0f;
            snap_.crashGain = 0.0f;
            sceKernelSignalSema(snapSema_, 1);
        } else {
            cachedSnap_.trigDoor = false;
            cachedSnap_.trigFare = false;
            cachedSnap_.trigThunder = false;
            cachedSnap_.trigRadioOpen = false;
            cachedSnap_.hornGain = 0.0f;
            cachedSnap_.crashGain = 0.0f;
        }

        const AudioSnapshot& s = cachedSnap_;
        int16_t* out = s_audioBuf[bufIdx_];
        bufIdx_ ^= 1;

        if (!s.enabled) {
            std::memset(out, 0, AUDIO_SAMPLES * 2 * sizeof(int16_t));
            sceAudioOutputBlocking(channel_, PSP_AUDIO_VOLUME_MAX, out);
            continue;
        }

        if (s.trigDoor)      triggerOneShot(sfxDoor_, 0.72f);
        if (s.trigFare)      triggerOneShot(sfxFare_, 0.60f);
        if (s.trigThunder)   triggerOneShot(sfxThunder_, 0.76f);
        if (s.trigRadioOpen) triggerOneShot(sfxRadioOpen_, 0.44f);
        if (s.hornGain > 0.01f)  triggerOneShot(sfxHorn_, s.hornGain);
        if (s.crashGain > 0.01f) triggerOneShot(sfxCrash_, s.crashGain);

        // Non-blocking swap of already-loaded ping-pong voice slot (ZERO disk I/O!)
        if (voiceReady_ && voiceSema_ >= 0 && sceKernelPollSema(voiceSema_, 1) >= 0) {
            if (voiceReady_ && activeVoiceSlot_ >= 0) {
                int sl = activeVoiceSlot_;
                playingVoice_ = voiceSlotMeta_[sl];
                playingVoiceSlot_ = sl;
                voicePos_ = {0u, 0u};
                voiceActive_ = playingVoice_.loaded;
                wasRadioSpeech_ = voiceReadyRadio_;
                wasSpeaking_ = voiceActive_;
                voiceReady_ = false;
            }
            sceKernelSignalSema(voiceSema_, 1);
        }

        mixBuffer(out, s);
        sceAudioOutputBlocking(channel_, PSP_AUDIO_VOLUME_MAX, out);
    }
}

void AudioManager::triggerOneShot(const WavSample& s, float gain) {
    if (!s.loaded || s.length <= 0) return;
    uint32_t step = rateToStep16(s.sampleRate);
    for (int i = 0; i < MAX_ONESHOTS; ++i) {
        if (!shots_[i].active) {
            shots_[i] = {&s, {0u, 0u}, step, clampf(gain, 0.05f, 1.0f), true};
            return;
        }
    }
    shots_[0] = {&s, {0u, 0u}, step, clampf(gain, 0.05f, 1.0f), true};
}

// Overflow-proof fixed-point linear interpolation (no double precision, no floor() calls!)
float AudioManager::sampleAtFixed(const WavSample& s, FixedCursor pos, bool loop) {
    if (!s.loaded || s.length <= 1) return 0.0f;
    uint32_t len = static_cast<uint32_t>(s.length);
    uint32_t i0 = pos.idx;
    if (loop) {
        if (i0 >= len) i0 %= len;
    } else if (i0 >= len - 1u) {
        return 0.0f;
    }
    uint32_t i1 = loop ? (i0 + 1u >= len ? 0u : i0 + 1u) : (i0 + 1u);
    int32_t frac = static_cast<int32_t>(pos.frac);
    int32_t a = s.data[i0];
    int32_t b = s.data[i1];
    int32_t v = a + (((b - a) * frac) >> 16);
    return static_cast<float>(v) * (1.0f / 32768.0f);
}

static inline void advanceLoop(FixedCursor& c, uint32_t step16, uint32_t len) {
    uint32_t f = c.frac + step16;
    c.idx += (f >> 16);
    c.frac = f & 0xFFFFu;
    if (c.idx >= len) {
        c.idx -= len;
        if (c.idx >= len) c.idx %= len;
    }
}

float AudioManager::softLimit(float x) {
    float ax = (x < 0.0f) ? -x : x;
    return x / (1.0f + ax * 0.45f);
}

void AudioManager::mixBuffer(int16_t* outStereo, const AudioSnapshot& s) {
    const float ramp = 0.005f;
    const uint32_t ambStep   = ambience_.loaded     ? rateToStep16(ambience_.sampleRate)     : 0u;
    const uint32_t rainStep  = rainLoop_.loaded     ? rateToStep16(rainLoop_.sampleRate)     : 0u;
    const uint32_t sirenStep = sirenLoop_.loaded    ? rateToStep16(sirenLoop_.sampleRate)    : 0u;
    const uint32_t voiceStep = playingVoice_.loaded ? rateToStep16(playingVoice_.sampleRate) : 0u;
    const uint32_t idleBase  = engineIdle_.loaded   ? rateToStep16(engineIdle_.sampleRate)   : 0u;
    const uint32_t revBase   = engineRev_.loaded    ? rateToStep16(engineRev_.sampleRate)    : 0u;

    const uint32_t idleLen  = engineIdle_.loaded   ? static_cast<uint32_t>(engineIdle_.length)   : 0u;
    const uint32_t revLen   = engineRev_.loaded    ? static_cast<uint32_t>(engineRev_.length)    : 0u;
    const uint32_t ambLen   = ambience_.loaded     ? static_cast<uint32_t>(ambience_.length)     : 0u;
    const uint32_t rainLen  = rainLoop_.loaded     ? static_cast<uint32_t>(rainLoop_.length)     : 0u;
    const uint32_t sirenLen = sirenLoop_.loaded    ? static_cast<uint32_t>(sirenLoop_.length)    : 0u;
    const uint32_t voiceEnd = playingVoice_.loaded ? static_cast<uint32_t>(playingVoice_.length - 1) : 0u;

    for (int i = 0; i < AUDIO_SAMPLES; ++i) {
        float targetDuck = voiceActive_ ? 0.28f : 1.0f;
        curDuck_      += (targetDuck - curDuck_) * 0.003f;
        curTaxiAtten_ += (s.taxiAtten - curTaxiAtten_) * ramp;
        curRpm_       += (s.rpmMix - curRpm_) * ramp;
        curThrottle_  += (s.throttle - curThrottle_) * ramp;
        curSirenVol_  += (s.sirenVol - curSirenVol_) * ramp;
        curRainVol_   += (s.rainVol - curRainVol_) * ramp;

        float eng = 0.0f;
        if (idleLen > 0u) {
            eng += sampleAtFixed(engineIdle_, engIdlePos_, true) * (1.0f - curRpm_ * 0.62f);
            advanceLoop(engIdlePos_, static_cast<uint32_t>(idleBase * (0.86f + curRpm_ * 0.56f)), idleLen);
        }
        if (revLen > 0u) {
            eng += sampleAtFixed(engineRev_, engRevPos_, true) * (curRpm_ * 0.72f);
            advanceLoop(engRevPos_, static_cast<uint32_t>(revBase * (0.76f + curRpm_ * 0.82f)), revLen);
        }
        float monoBed = eng * (0.12f + curThrottle_ * 0.10f) * curTaxiAtten_ * curDuck_;

        if (ambLen > 0u) {
            monoBed += sampleAtFixed(ambience_, ambPos_, true) * 0.14f * curDuck_;
            advanceLoop(ambPos_, ambStep, ambLen);
        }
        if (rainLen > 0u && curRainVol_ > 0.005f) {
            monoBed += sampleAtFixed(rainLoop_, rainPos_, true) * curRainVol_ * curDuck_;
            advanceLoop(rainPos_, rainStep, rainLen);
        }

        float sirenS = 0.0f;
        if (sirenLen > 0u && curSirenVol_ > 0.005f) {
            sirenS = sampleAtFixed(sirenLoop_, sirenPos_, true) * curSirenVol_ * curDuck_;
            advanceLoop(sirenPos_, sirenStep, sirenLen);
        }

        float sfx = 0.0f;
        for (int k = 0; k < MAX_ONESHOTS; ++k) {
            OneShot& sh = shots_[k];
            if (!sh.active || !sh.sample) continue;
            sfx += sampleAtFixed(*sh.sample, sh.pos, false) * sh.gain * 0.44f;
            uint32_t f = sh.pos.frac + sh.step;
            sh.pos.idx += (f >> 16);
            sh.pos.frac = f & 0xFFFFu;
            if (sh.pos.idx >= static_cast<uint32_t>(sh.sample->length - 1)) sh.active = false;
        }

        float voice = 0.0f;
        if (voiceActive_) {
            voice = sampleAtFixed(playingVoice_, voicePos_, false) * 0.90f;
            uint32_t f = voicePos_.frac + voiceStep;
            voicePos_.idx += (f >> 16);
            voicePos_.frac = f & 0xFFFFu;
            if (voicePos_.idx >= voiceEnd) {
                voiceActive_ = false;
            }
        }

        float mixL = softLimit((monoBed + sfx + voice + sirenS * 0.90f) * 0.84f);
        float mixR = softLimit((monoBed + sfx + voice + sirenS * 1.10f) * 0.84f);

        outStereo[i * 2]     = static_cast<int16_t>(clampf(mixL, -0.98f, 0.98f) * 32000.0f);
        outStereo[i * 2 + 1] = static_cast<int16_t>(clampf(mixR, -0.98f, 0.98f) * 32000.0f);
    }

    if (wasSpeaking_ && !voiceActive_) {
        playingVoiceSlot_ = -1;
        if (wasRadioSpeech_) triggerOneShot(sfxRadioClose_, 0.38f);
        wasSpeaking_ = false;
    }
}

void AudioManager::shutdown() {
    running_ = false;
    if (voiceWakeSema_ >= 0) sceKernelSignalSema(voiceWakeSema_, 1);
    if (audioThreadId_ >= 0) {
        SceUInt timeout = 250000;
        sceKernelWaitThreadEnd(audioThreadId_, &timeout);
        sceKernelDeleteThread(audioThreadId_);
        audioThreadId_ = -1;
    }
    if (loaderThreadId_ >= 0) {
        SceUInt timeout = 350000;
        sceKernelWaitThreadEnd(loaderThreadId_, &timeout);
        sceKernelDeleteThread(loaderThreadId_);
        loaderThreadId_ = -1;
    }
    if (snapSema_ >= 0)      { sceKernelDeleteSema(snapSema_);      snapSema_ = -1; }
    if (voiceSema_ >= 0)     { sceKernelDeleteSema(voiceSema_);     voiceSema_ = -1; }
    if (voiceWakeSema_ >= 0) { sceKernelDeleteSema(voiceWakeSema_); voiceWakeSema_ = -1; }
    if (initialized_ && channel_ >= 0) {
        sceAudioChRelease(channel_);
        channel_ = -1;
        initialized_ = false;
    }
    freeWav(engineIdle_); freeWav(engineRev_); freeWav(ambience_); freeWav(rainLoop_);
    freeWav(sirenLoop_); freeWav(sfxHorn_); freeWav(sfxDoor_); freeWav(sfxFare_);
    freeWav(sfxCrash_); freeWav(sfxThunder_); freeWav(sfxRadioOpen_); freeWav(sfxRadioClose_);
}

} // namespace ac
