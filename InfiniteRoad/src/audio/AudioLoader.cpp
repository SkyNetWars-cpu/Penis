#include "AudioLoader.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace ir {

static uint16_t readU16(const uint8_t* p) {
    return static_cast<uint16_t>(p[0] | (static_cast<uint16_t>(p[1]) << 8));
}

static uint32_t readU32(const uint8_t* p) {
    return static_cast<uint32_t>(p[0]) |
           (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) |
           (static_cast<uint32_t>(p[3]) << 24);
}

bool AudioLoader::loadMonoWav(const char* path, WavClip& outClip) {
    outClip = WavClip{};
    std::FILE* f = std::fopen(path, "rb");
    if (!f) return false;

    uint8_t hdr[12];
    if (std::fread(hdr, 1, 12, f) != 12 ||
        std::memcmp(hdr, "RIFF", 4) != 0 ||
        std::memcmp(hdr + 8, "WAVE", 4) != 0) {
        std::fclose(f);
        return false;
    }

    uint16_t audioFmt = 0, channels = 0, bits = 0;
    uint32_t sampleRate = 0;
    uint32_t dataSize = 0;
    long dataOffset = 0;

    uint8_t chunkHdr[8];
    while (std::fread(chunkHdr, 1, 8, f) == 8) {
        uint32_t sz = readU32(chunkHdr + 4);
        if (std::memcmp(chunkHdr, "fmt ", 4) == 0 && sz >= 16) {
            uint8_t fmt[16];
            if (std::fread(fmt, 1, 16, f) != 16) break;
            audioFmt = readU16(fmt);
            channels = readU16(fmt + 2);
            sampleRate = readU32(fmt + 4);
            bits = readU16(fmt + 14);
            if (sz > 16) std::fseek(f, static_cast<long>(sz - 16), SEEK_CUR);
        } else if (std::memcmp(chunkHdr, "data", 4) == 0) {
            dataSize = sz;
            dataOffset = std::ftell(f);
            break;
        } else {
            std::fseek(f, static_cast<long>(sz + (sz & 1u)), SEEK_CUR);
        }
    }

    if (audioFmt != 1 || bits != 16 || (channels != 1 && channels != 2) ||
        sampleRate == 0 || dataSize == 0 || dataOffset == 0) {
        std::fclose(f);
        return false;
    }

    uint32_t frameBytes = static_cast<uint32_t>(channels * 2);
    uint32_t frames = dataSize / frameBytes;
    if (frames == 0 || frames > 22050u * 12u) {
        std::fclose(f);
        return false;
    }

    int16_t* dst = static_cast<int16_t*>(std::malloc(frames * sizeof(int16_t)));
    if (!dst) {
        std::fclose(f);
        return false;
    }

    std::fseek(f, dataOffset, SEEK_SET);
    if (channels == 1) {
        if (std::fread(dst, sizeof(int16_t), frames, f) != frames) {
            std::free(dst);
            std::fclose(f);
            return false;
        }
    } else {
        // Downmix stereo chunk-by-chunk into mono (minimal stack usage!)
        int16_t tmp[512 * 2];
        uint32_t done = 0;
        while (done < frames) {
            uint32_t batch = frames - done;
            if (batch > 512) batch = 512;
            size_t got = std::fread(tmp, sizeof(int16_t) * 2, batch, f);
            if (got == 0) break;
            for (size_t i = 0; i < got; ++i) {
                dst[done + i] = static_cast<int16_t>((tmp[i * 2] + tmp[i * 2 + 1]) / 2);
            }
            done += static_cast<uint32_t>(got);
        }
        frames = done;
    }

    std::fclose(f);
    outClip.samples = dst;
    outClip.frameCount = frames;
    outClip.sampleRate = sampleRate;
    outClip.loaded = true;
    return true;
}

void AudioLoader::freeClip(WavClip& clip) {
    if (clip.samples) std::free(clip.samples);
    clip = WavClip{};
}

} // namespace ir
