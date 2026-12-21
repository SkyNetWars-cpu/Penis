#include "AudioManager.h"
#include "MathUtil.h"
#include <pspaudio.h>
#include <pspiofilemgr.h>
#include <cmath>
#include <cstdlib>
#include <cstdio>
#include <cstring>

namespace ac {

constexpr int AUDIO_SAMPLES = 1024; // ~23.2 ms @ 44100 Hz (eliminates frame-rate underruns!)
constexpr float OUT_RATE_F = 44100.0f;

static int16_t __attribute__((aligned(64))) s_audioBuf[2][PSP_AUDIO_SAMPLE_ALIGN(AUDIO_SAMPLES) * 2];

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

bool AudioManager::loadWavFile(const char* path, WavSample& out) {
    out = {nullptr, 0, 22050, false};
    SceUID fd = sceIoOpen(path, PSP_O_RDONLY, 0777);
    if (fd < 0) return false;

    uint8_t hdr[12];
    if (!readAll(fd, hdr, 12) || std::memcmp(hdr, "RIFF", 4) != 0 || std::memcmp(hdr + 8, "WAVE", 4) != 0) {
        sceIoClose(fd);
        return false;
    }

    uint16_t audioFmt = 1, channels = 1, bits = 16;
    uint32_t sampleRate = 22050;
    uint32_t dataBytes = 0;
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
            if (sz > 16) sceIoLseek32(fd, sz - 16, PSP_SEEK_CUR);
            gotFmt = true;
        } else if (std::memcmp(ch, "data", 4) == 0) {
            dataBytes = sz;
            gotData = true;
        } else {
            // Skip unknown/metadata chunk (padded to even size in RIFF)
            uint32_t skip = (sz + 1u) & ~1u;
            sceIoLseek32(fd, static_cast<int>(skip), PSP_SEEK_CUR);
        }
    }

    if (!gotFmt || !gotData || audioFmt != 1 || bits != 16 || channels < 1 || channels > 2 ||
        sampleRate < 8000 || sampleRate > 48000 || dataBytes < 64 || dataBytes > 2 * 1024 * 1024) {
        sceIoClose(fd);
        return false;
    }

    int totalFrames = static_cast<int>(dataBytes / (2 * channels));
    int16_t* pcm = static_cast<int16_t*>(std::malloc(totalFrames * sizeof(int16_t)));
    if (!pcm) { sceIoClose(fd); return false; }

    if (channels == 1) {
        if (!readAll(fd, pcm, totalFrames * 2)) {
            std::free(pcm);
            sceIoClose(fd);
            return false;
        }
    } else {
        int16_t tmp[256];
        int done = 0;
        while (done < totalFrames) {
            int batch = (totalFrames - done > 128) ? 128 : (totalFrames - done);
            if (!readAll(fd, tmp, batch * 4)) break;
            for (int i = 0; i < batch; ++i) {
                pcm[done + i] = static_cast<int16_t>((static_cast<int32_t>(tmp[i * 2]) + tmp[i * 2 + 1]) / 2);
            }
            done += batch;
        }
        totalFrames = done;
    }
    sceIoClose(fd);
    out = {pcm, totalFrames, sampleRate, totalFrames > 0};
    return out.loaded;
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
                p[i] = static_cast<int16_t>(clampf(s * 0.38f, -1.0f, 1.0f) * 32000.0f);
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

void AudioManager::init() {
    if (initialized_) return;
    std::memset(&snap_, 0, sizeof(snap_));
    snap_.enabled = enabled;
    snap_.ttsEnabled = ttsEnabled;
    snap_.ttsFallbackEnabled = ttsFallbackEnabled;
    tts_.reset();

    auto loadPair = [this](const char* file, WavSample& target) {
        char p1[128], p2[64];
        std::snprintf(p1, sizeof(p1), "ms0:/PSP/GAME/AutonomousCity/audio/%s", file);
        std::snprintf(p2, sizeof(p2), "audio/%s", file);
        if (!loadWavFile(p1, target)) loadWavFile(p2, target);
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

    semaId_ = sceKernelCreateSema("ac_audio_sema", 0, 1, 1, nullptr);
    running_ = true;

    AudioManager* self = this;
    threadId_ = sceKernelCreateThread("ac_audio_thread", threadEntry, 0x12, 0x4000, 0, nullptr);
    if (threadId_ >= 0) {
        sceKernelStartThread(threadId_, sizeof(AudioManager*), &self);
    } else {
        running_ = false;
        if (semaId_ >= 0) { sceKernelDeleteSema(semaId_); semaId_ = -1; }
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
    float sirenVol = (nearestSiren < 950.0f) ? (1.0f - nearestSiren / 950.0f) * 0.34f : 0.0f;
    float rainVol = core.weather.rainIntensity * 0.36f;

    // Consume pending speech on main thread & hand off lightweight clipId to audio thread
    bool grabSpeech = false;
    SpeechRequest reqCopy{};
    if (ttsEnabled && core.dialogue.pendingSpeech.pending) {
        reqCopy = core.dialogue.pendingSpeech;
        core.dialogue.clearPendingSpeech();
        grabSpeech = true;
    }

    const AudioEventFlags& f = core.audioFlags;
    if (semaId_ >= 0) sceKernelWaitSema(semaId_, 1, nullptr);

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
        float g = clampf(1.0f - f.hornDist / 720.0f, 0.14f, 0.85f);
        if (g > snap_.hornGain) snap_.hornGain = g;
    }
    if (f.crashDist < 880.0f) {
        float g = clampf(1.0f - f.crashDist / 880.0f, 0.20f, 0.95f);
        if (g > snap_.crashGain) snap_.crashGain = g;
    }
    if (grabSpeech) {
        snap_.hasPendingSpeech = true;
        snap_.speechIsRadio = reqCopy.isRadio;
        snap_.speechPitch = reqCopy.voicePitch;
        safeCopyStr(snap_.speechClipId, sizeof(snap_.speechClipId), reqCopy.clipId);
        safeCopyStr(snap_.speechText, sizeof(snap_.speechText), reqCopy.text);
    }

    if (semaId_ >= 0) sceKernelSignalSema(semaId_, 1);
}

int AudioManager::threadEntry(SceSize args, void* argp) {
    (void)args;
    AudioManager* self = *static_cast<AudioManager**>(argp);
    self->threadLoop();
    return 0;
}

void AudioManager::threadLoop() {
    while (running_) {
        AudioSnapshot s{};
        if (semaId_ >= 0) sceKernelWaitSema(semaId_, 1, nullptr);
        s = snap_;
        snap_.trigDoor = false;
        snap_.trigFare = false;
        snap_.trigThunder = false;
        snap_.hornGain = 0.0f;
        snap_.crashGain = 0.0f;
        snap_.hasPendingSpeech = false;
        if (semaId_ >= 0) sceKernelSignalSema(semaId_, 1);

        int16_t* out = s_audioBuf[bufIdx_];
        bufIdx_ ^= 1;

        if (!s.enabled) {
            std::memset(out, 0, AUDIO_SAMPLES * 2 * sizeof(int16_t));
            sceAudioOutputBlocking(channel_, PSP_AUDIO_VOLUME_MAX, out);
            continue;
        }

        // Handle one-shots & voice loading strictly on the audio thread (never stalls GU!)
        if (s.trigDoor)    triggerOneShot(sfxDoor_, 0.78f);
        if (s.trigFare)    triggerOneShot(sfxFare_, 0.65f);
        if (s.trigThunder) triggerOneShot(sfxThunder_, 0.80f);
        if (s.hornGain > 0.01f)  triggerOneShot(sfxHorn_, s.hornGain);
        if (s.crashGain > 0.01f) triggerOneShot(sfxCrash_, s.crashGain);

        if (s.ttsEnabled && s.hasPendingSpeech) {
            wasRadioSpeech_ = s.speechIsRadio;
            if (s.speechIsRadio) triggerOneShot(sfxRadioOpen_, 0.50f);

            freeWav(voiceClip_);
            char vp1[128], vp2[96];
            std::snprintf(vp1, sizeof(vp1), "ms0:/PSP/GAME/AutonomousCity/voice/%s.wav", s.speechClipId);
            std::snprintf(vp2, sizeof(vp2), "voice/%s.wav", s.speechClipId);
            if (loadWavFile(vp1, voiceClip_) || loadWavFile(vp2, voiceClip_)) {
                voicePos_ = 0.0;
                voiceWavActive_ = true;
                wasSpeaking_ = true;
                tts_.stop();
            } else if (s.ttsFallbackEnabled) {
                voiceWavActive_ = false;
                tts_.speak(s.speechText, s.speechPitch, s.speechIsRadio);
                wasSpeaking_ = true;
            } else {
                // Clean radio beep only — avoid garbled robot buzz when neural voice/ pack is absent
                voiceWavActive_ = false;
                tts_.stop();
                wasSpeaking_ = false;
            }
        }

        mixBuffer(out, s);
        sceAudioOutputBlocking(channel_, PSP_AUDIO_VOLUME_MAX, out);
    }
}

void AudioManager::triggerOneShot(const WavSample& s, float gain) {
    if (!s.loaded || s.length <= 0) return;
    for (int i = 0; i < MAX_ONESHOTS; ++i) {
        if (!shots_[i].active) {
            shots_[i] = {&s, 0.0, clampf(gain, 0.05f, 1.1f), true};
            return;
        }
    }
    // Steal oldest slot cleanly if saturated
    shots_[0] = {&s, 0.0, clampf(gain, 0.05f, 1.1f), true};
}

float AudioManager::sampleAt(const WavSample& s, double pos, bool loop) {
    if (!s.loaded || s.length <= 1) return 0.0f;
    int i0 = static_cast<int>(pos);
    if (loop) {
        i0 %= s.length;
        if (i0 < 0) i0 += s.length;
    } else if (i0 < 0 || i0 >= s.length - 1) {
        return 0.0f;
    }
    int i1 = loop ? ((i0 + 1) % s.length) : (i0 + 1);
    double frac = pos - std::floor(pos);
    float v = static_cast<float>(s.data[i0] * (1.0 - frac) + s.data[i1] * frac);
    return v / 32768.0f;
}

float AudioManager::softLimit(float x) {
    // Smooth saturation eliminates harsh digital clipping / crackle
    float ax = std::fabs(x);
    return x / (1.0f + ax * 0.45f);
}

void AudioManager::mixBuffer(int16_t* outStereo, const AudioSnapshot& s) {
    const float ramp = 0.0045f; // Smooth per-sample coefficient (~5ms)
    const double ambStep   = ambience_.loaded   ? (ambience_.sampleRate / OUT_RATE_F)   : 0.5;
    const double rainStep  = rainLoop_.loaded   ? (rainLoop_.sampleRate / OUT_RATE_F)   : 0.5;
    const double sirenStep = sirenLoop_.loaded  ? (sirenLoop_.sampleRate / OUT_RATE_F)  : 0.5;
    const double voiceStep = voiceClip_.loaded  ? (voiceClip_.sampleRate / OUT_RATE_F)  : 0.5;
    const double idleBase  = engineIdle_.loaded ? (engineIdle_.sampleRate / OUT_RATE_F) : 0.5;
    const double revBase   = engineRev_.loaded  ? (engineRev_.sampleRate / OUT_RATE_F)  : 0.5;

    for (int i = 0; i < AUDIO_SAMPLES; ++i) {
        bool speakingNow = voiceWavActive_ || tts_.isSpeaking();
        float targetDuck = speakingNow ? 0.28f : 1.0f;

        curDuck_      += (targetDuck - curDuck_) * 0.0028f;
        curTaxiAtten_ += (s.taxiAtten - curTaxiAtten_) * ramp;
        curRpm_       += (s.rpmMix - curRpm_) * ramp;
        curThrottle_  += (s.throttle - curThrottle_) * ramp;
        curSirenVol_  += (s.sirenVol - curSirenVol_) * ramp;
        curRainVol_   += (s.rainVol - curRainVol_) * ramp;

        // Dual-layer engine crossfade
        float eng = 0.0f;
        if (engineIdle_.loaded) {
            eng += sampleAt(engineIdle_, engIdlePos_, true) * (1.0f - curRpm_ * 0.62f);
            engIdlePos_ += idleBase * (0.86 + curRpm_ * 0.58);
            if (engIdlePos_ >= engineIdle_.length) engIdlePos_ -= engineIdle_.length;
        }
        if (engineRev_.loaded) {
            eng += sampleAt(engineRev_, engRevPos_, true) * (curRpm_ * 0.78f);
            engRevPos_ += revBase * (0.74 + curRpm_ * 0.86);
            if (engRevPos_ >= engineRev_.length) engRevPos_ -= engineRev_.length;
        }
        float monoBed = eng * (0.14f + curThrottle_ * 0.12f) * curTaxiAtten_ * curDuck_;

        // City ambience bed
        if (ambience_.loaded) {
            monoBed += sampleAt(ambience_, ambPos_, true) * 0.16f * curDuck_;
            ambPos_ += ambStep;
            if (ambPos_ >= ambience_.length) ambPos_ -= ambience_.length;
        }

        // Rain loop
        if (rainLoop_.loaded && curRainVol_ > 0.005f) {
            monoBed += sampleAt(rainLoop_, rainPos_, true) * curRainVol_ * curDuck_;
            rainPos_ += rainStep;
            if (rainPos_ >= rainLoop_.length) rainPos_ -= rainLoop_.length;
        }

        // Spatial siren
        float sirenS = 0.0f;
        if (sirenLoop_.loaded && curSirenVol_ > 0.005f) {
            sirenS = sampleAt(sirenLoop_, sirenPos_, true) * curSirenVol_ * curDuck_;
            sirenPos_ += sirenStep;
            if (sirenPos_ >= sirenLoop_.length) sirenPos_ -= sirenLoop_.length;
        }

        // One-shot SFX channels
        float sfx = 0.0f;
        for (int k = 0; k < MAX_ONESHOTS; ++k) {
            OneShot& sh = shots_[k];
            if (!sh.active || !sh.sample) continue;
            sfx += sampleAt(*sh.sample, sh.pos, false) * sh.gain * 0.48f;
            sh.pos += sh.sample->sampleRate / OUT_RATE_F;
            if (sh.pos >= sh.sample->length - 1) sh.active = false;
        }

        // Voice / neural WAV channel (clean, loud, zero crackle above ducked ambience)
        float voice = 0.0f;
        if (voiceWavActive_) {
            voice = sampleAt(voiceClip_, voicePos_, false) * 0.92f;
            voicePos_ += voiceStep;
            if (voicePos_ >= voiceClip_.length - 1) {
                voiceWavActive_ = false;
            }
        } else if (tts_.isSpeaking()) {
            voice = tts_.nextSample() * 0.65f;
        }

        // Gentle stereo width on siren & mix + soft limiter
        float mixL = softLimit((monoBed + sfx + voice + sirenS * 0.90f) * 0.92f);
        float mixR = softLimit((monoBed + sfx + voice + sirenS * 1.10f) * 0.92f);

        outStereo[i * 2]     = static_cast<int16_t>(clampf(mixL, -0.98f, 0.98f) * 32000.0f);
        outStereo[i * 2 + 1] = static_cast<int16_t>(clampf(mixR, -0.98f, 0.98f) * 32000.0f);
    }

    bool stillSpeaking = voiceWavActive_ || tts_.isSpeaking();
    if (wasSpeaking_ && !stillSpeaking) {
        if (wasRadioSpeech_) triggerOneShot(sfxRadioClose_, 0.42f);
        wasSpeaking_ = false;
    }
}

void AudioManager::shutdown() {
    running_ = false;
    if (threadId_ >= 0) {
        SceUInt timeout = 250000;
        sceKernelWaitThreadEnd(threadId_, &timeout);
        sceKernelDeleteThread(threadId_);
        threadId_ = -1;
    }
    if (semaId_ >= 0) {
        sceKernelDeleteSema(semaId_);
        semaId_ = -1;
    }
    if (initialized_ && channel_ >= 0) {
        sceAudioChRelease(channel_);
        channel_ = -1;
        initialized_ = false;
    }
    freeWav(engineIdle_); freeWav(engineRev_); freeWav(ambience_); freeWav(rainLoop_);
    freeWav(sirenLoop_); freeWav(sfxHorn_); freeWav(sfxDoor_); freeWav(sfxFare_);
    freeWav(sfxCrash_); freeWav(sfxThunder_); freeWav(sfxRadioOpen_); freeWav(sfxRadioClose_);
    freeWav(voiceClip_);
}

} // namespace ac
