#pragma once
#include <cstdint>

namespace ac {

struct ProcTexture {
    int w, h;
    uint32_t* pixels;
};

class ProceduralTextures {
public:
    ProcTexture asphalt{};
    ProcTexture cobble{};
    ProcTexture grass{};
    ProcTexture facade{};
    ProcTexture glow{};
    ProcTexture font{}; // 128x64 ASCII (32..95) + Cyrillic (А..Я, Ё) bitmap atlas

    void init();
};

} // namespace ac
