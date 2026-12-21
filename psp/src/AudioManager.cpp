#include "AudioManager.h"
#include "MathUtil.h"
#include <pspaudio.h>
#include <pspiofilemgr.h>
#include <cmath>
#include <cstdlib>
#include <cstdio>
#include <cstring>

namespace ac {

static int16_t __attribute__((aligned(64))) s_audioBuf[PSP_AUDIO_SAMPLE_ALIGN(512) * 2];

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
    out = {nullptr, 0, false};
    SceUID fd = sceIoOpen(path, PSP_O_RDONLY, 0777);
    if (fd < 0) return false;

    uint8_t hdr[12];
    if (!readAll(fd, hdr, 12) || std::memcmp(hdr, "RIFF", 4) != 0 || std::memcmp(hdr + 8, "WAVE", 4) != 0) {
        sceIoClose(fd);
        return false;
    }

    uint16_t channels = 1, bits = 16;
    uint32_t dataBytes = 0;
    bool gotFmt = false, gotData = false;

    while (!gotData) {
        uint8_t ch[8];
        if (!readAll(fd, ch, 8)) break;
        uint32_t sz = static_cast<uint32_t>(ch[4]) | (static_cast<uint32_t>(ch[5]) << 8) |
                      (static_cast<uint32_t>(ch[6]) << 16) | (static_cast<uint32_t>(ch[7]) << 24);
        if (std::memcmp(ch, "fmt ", 4) == 0 && sz >= 16) {
            uint8_t fmt[16];
            if (!readAll(fd, fmt, 16)) break;
            channels = static_cast<uint16_t>(fmt[2] | (fmt[3] << 8));
            bits = static_cast<uint16_t>(fmt[14] | (fmt[15] << 8));
            if (sz > 16) sceIoLseek32(fd, sz - 16, PSP_SEEK_CUR);
            gotFmt = true;
        } else if (std::memcmp(ch, "data", 4) == 0) {
            dataBytes = sz;
            gotData = true;
        } else {
            sceIoLseek32(fd, sz, PSP_SEEK_CUR);
        }
    }

    if (!gotFmt || !gotData || bits != 16 || channels < 1 || dataBytes < 64 || dataBytes > 2 * 1024 * 1024) {
        sceIoClose(fd);
        return false;
    }

    int totalFrames = static_cast<int>(dataBytes / (2 * channels));
    int16_t* pcm = static_cast<int16_t*>(std::malloc(totalFrames * sizeof(int16_t)));
    if (!pcm) { sceIoClose(fd); return false; }

    if (channels == 1) {
        if (!readAll(fd, pcm, totalFrames * 2)) { std::free(pcm); sceIoClose(fd); return false; }
    } else {
        int16_t tmp[256];
        int done = 0;
        while (done < totalFrames) {
            int batch = (totalFrames - done > 128) ? 128 : (totalFrames - done);
            if (!readAll(fd, tmp, batch * 4)) break;
            for (int i = 0; i < batch; ++i) pcm[done + i] = static_cast<int16_t>((tmp[i * 2] + tmp[i * 2 + 1]) / 2);
            done += batch;
        }
        totalFrames = done;
    }
    sceIoClose(fd);
    out = {pcm, totalFrames, totalFrames > 0};
    return out.loaded;
}

void AudioManager::freeWav(WavSample& s) {
    if (s.data) std::free(s.data);
    s = {nullptr, 0, false};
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
                float s = std::sin(TWO_PI_F * 28 * t) * 0.5f + std::sin(TWO_PI_F * 56 * t) * 0.35f + std::sin(TWO_PI_F * 84 * t) * 0.2f;
                p[i] = static_cast<int16_t>(clampf(s * 0.45f, -1.0f, 1.0f) * 32000.0f);
            }
            engineIdle_ = {p, n, true};
        }
    }
    if (!sfxRadioOpen_.loaded) {
        const int n = 2000;
        int16_t* p = allocLoop(n);
        if (p) {
            for (int i = 0; i < n; ++i) {
                float t = i / 22050.0f;
                p[i] = static_cast<int16_t>(std::sin(TWO_PI_F * (1200 + t * 2400) * t) * std::exp(-t * 20.0f) * 12000.0f);
            }
            sfxRadioOpen_ = {p, n, true};
        }
    }
}

void AudioManager::init() {
    if (initialized_) return;
    channel_ = sceAudioChReserve(PSP_AUDIO_NEXT_CHANNEL, 512, PSP_AUDIO_FORMAT_STEREO);
    initialized_ = (channel_ >= 0);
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
}

void AudioManager::triggerOneShot(const WavSample& s, float gain) {
    if (!s.loaded || s.length <= 0) return;
    for (int i = 0; i < MAX_ONESHOTS; ++i) {
        if (!shots_[i].active) {
            shots_[i] = {&s, 0.0f, clampf(gain, 0.05f, 1.3f), true};
            return;
        }
    }
}

float AudioManager::sampleAt(const WavSample& s, float pos, bool loop) {
    if (!s.loaded || s.length <= 1) return 0.0f;
    int i0 = static_cast<int>(pos);
    if (loop) {
        i0 %= s.length;
        if (i0 < 0) i0 += s.length;
    } else if (i0 < 0 || i0 >= s.length - 1) {
        return 0.0f;
    }
    int i1 = loop ? ((i0 + 1) % s.length) : (i0 + 1);
    float frac = pos - std::floor(pos);
    float v = s.data[i0] * (1.0f - frac) + s.data[i1] * frac;
    return v / 32768.0f;
}

void AudioManager::update(GameCore& core, float dt) {
    (void)dt;
    if (!initialized_ || channel_ < 0 || !enabled) return;

    // 1. Trigger SFX from simulation flags
    const AudioEventFlags& f = core.audioFlags;
    if (f.doorLatch) triggerOneShot(sfxDoor_, 0.90f);
    if (f.fareChime) triggerOneShot(sfxFare_, 0.72f);
    if (f.thunder)   triggerOneShot(sfxThunder_, 0.95f);
    if (f.hornDist < 720.0f) triggerOneShot(sfxHorn_, clampf(1.0f - f.hornDist / 720.0f, 0.12f, 0.95f));
    if (f.crashDist < 880.0f) triggerOneShot(sfxCrash_, clampf(1.0f - f.crashDist / 880.0f, 0.18f, 1.0f));

    // 2. Trigger Dialogue Voice / TTS playback (prefers recorded WAV, falls back to built-in Russian TTS)
    if (ttsEnabled && core.dialogue.pendingSpeech.pending) {
        const SpeechRequest& req = core.dialogue.pendingSpeech;
        wasRadioSpeech_ = req.isRadio;
        if (req.isRadio) triggerOneShot(sfxRadioOpen_, 0.65f);

        freeWav(voiceClip_);
        char vp1[128], vp2[96];
        std::snprintf(vp1, sizeof(vp1), "ms0:/PSP/GAME/AutonomousCity/voice/%s.wav", req.clipId);
        std::snprintf(vp2, sizeof(vp2), "voice/%s.wav", req.clipId);
        if (loadWavFile(vp1, voiceClip_) || loadWavFile(vp2, voiceClip_)) {
            voicePos_ = 0.0f;
            voiceWavActive_ = true;
            tts_.stop();
        } else {
            voiceWavActive_ = false;
            tts_.speak(req.text, req.voicePitch, req.isRadio);
        }
        wasSpeaking_ = true;
        core.dialogue.clearPendingSpeech();
    }

    // Never block the GU render thread
    if (sceAudioGetChannelRestLength(channel_) > 256) return;

    const Vehicle& tx = core.traffic.getTaxi();
    float taxiDist = distf(tx.phys.x, tx.phys.y, core.camera.x, core.camera.y);
    float taxiAtten = clampf(1.0f - taxiDist / 920.0f, 0.10f, 1.0f);
    float rpmMix = clampf(tx.phys.rpm, 0.0f, 1.0f);
    float engIdleRate = 0.50f * (0.85f + rpmMix * 0.65f);
    float engRevRate  = 0.50f * (0.72f + rpmMix * 0.92f);

    float nearestSiren = 9999.0f;
    for (int i = 0; i < core.traffic.count; ++i) {
        const Vehicle& v = core.traffic.vehicles[i];
        if (!v.active || !v.sirenActive) continue;
        float d = distf(v.phys.x, v.phys.y, core.camera.x, core.camera.y);
        if (d < nearestSiren) nearestSiren = d;
    }
    float sirenVol = (nearestSiren < 950.0f) ? (1.0f - nearestSiren / 950.0f) * 0.42f : 0.0f;
    float rainVol = core.weather.rainIntensity * 0.48f;

    bool speakingNow = voiceWavActive_ || tts_.isSpeaking();
    float duck = speakingNow ? 0.36f : 1.0f;

    for (int i = 0; i < 512; ++i) {
        // Engine dual-layer crossfade
        float eng = 0.0f;
        if (engineIdle_.loaded) {
            eng += sampleAt(engineIdle_, engIdlePos_, true) * (1.0f - rpmMix * 0.65f);
            engIdlePos_ += engIdleRate;
            if (engIdlePos_ >= engineIdle_.length) engIdlePos_ -= engineIdle_.length;
        }
        if (engineRev_.loaded) {
            eng += sampleAt(engineRev_, engRevPos_, true) * (rpmMix * 0.85f);
            engRevPos_ += engRevRate;
            if (engRevPos_ >= engineRev_.length) engRevPos_ -= engineRev_.length;
        }
        float mix = eng * (0.20f + tx.phys.throttle * 0.16f) * taxiAtten * duck;

        // City ambience bed
        if (ambience_.loaded) {
            mix += sampleAt(ambience_, ambPos_, true) * 0.22f * duck;
            ambPos_ += 0.50f;
            if (ambPos_ >= ambience_.length) ambPos_ -= ambience_.length;
        }

        // Rain loop
        if (rainLoop_.loaded && rainVol > 0.01f) {
            mix += sampleAt(rainLoop_, rainPos_, true) * rainVol * duck;
            rainPos_ += 0.50f;
            if (rainPos_ >= rainLoop_.length) rainPos_ -= rainLoop_.length;
        }

        // Distant spatial siren
        if (sirenLoop_.loaded && sirenVol > 0.01f) {
            mix += sampleAt(sirenLoop_, sirenPos_, true) * sirenVol * duck;
            sirenPos_ += 0.50f;
            if (sirenPos_ >= sirenLoop_.length) sirenPos_ -= sirenLoop_.length;
        }

        // One-shot SFX channels
        for (int k = 0; k < MAX_ONESHOTS; ++k) {
            OneShot& sh = shots_[k];
            if (!sh.active || !sh.sample) continue;
            mix += sampleAt(*sh.sample, sh.pos, false) * sh.gain * 0.58f;
            sh.pos += 0.50f;
            if (sh.pos >= sh.sample->length - 1) sh.active = false;
        }

        // Voice / TTS channel (crystal clear above ducked mix)
        if (voiceWavActive_) {
            mix += sampleAt(voiceClip_, voicePos_, false) * 0.88f;
            voicePos_ += 0.50f;
            if (voicePos_ >= voiceClip_.length - 1) {
                voiceWavActive_ = false;
            }
        } else if (tts_.isSpeaking()) {
            mix += tts_.nextSample() * 0.78f;
        }

        int32_t s = static_cast<int32_t>(clampf(mix, -0.96f, 0.96f) * 32000.0f);
        s_audioBuf[i * 2] = static_cast<int16_t>(s);
        s_audioBuf[i * 2 + 1] = static_cast<int16_t>(s);
    }

    bool stillSpeaking = voiceWavActive_ || tts_.isSpeaking();
    if (wasSpeaking_ && !stillSpeaking) {
        if (wasRadioSpeech_) triggerOneShot(sfxRadioClose_, 0.55f);
        wasSpeaking_ = false;
    }

    sceAudioOutput(channel_, PSP_AUDIO_VOLUME_MAX, s_audioBuf);
}

void AudioManager::shutdown() {
    freeWav(engineIdle_); freeWav(engineRev_); freeWav(ambience_); freeWav(rainLoop_);
    freeWav(sirenLoop_); freeWav(sfxHorn_); freeWav(sfxDoor_); freeWav(sfxFare_);
    freeWav(sfxCrash_); freeWav(sfxThunder_); freeWav(sfxRadioOpen_); freeWav(sfxRadioClose_);
    freeWav(voiceClip_);
    if (initialized_ && channel_ >= 0) {
        sceAudioChRelease(channel_);
        channel_ = -1;
        initialized_ = false;
    }
}

} // namespace ac
