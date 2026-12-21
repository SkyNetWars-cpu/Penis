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

    // Pass vramBase (e.g. sceGeEdramGetAddr() + 0x154000) to store all textures in fast 2MB PSP VRAM!
    void init(uint8_t* vramBase = nullptr);
};

} // namespace ac
