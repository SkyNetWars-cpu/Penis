#pragma once
#include <cstdint>

namespace ir {

struct WavClip {
    int16_t* samples;
    uint32_t frameCount;
    uint32_t sampleRate;
    bool loaded;
};

class AudioLoader {
public:
    static bool loadMonoWav(const char* path, WavClip& outClip);
    static void freeClip(WavClip& clip);
};

} // namespace ir
