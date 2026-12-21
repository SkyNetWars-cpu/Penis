#pragma once
#include "../Types.h"
#include <cstdint>

namespace ir {

enum TexId : uint8_t {
    TEX_ASPHALT = 0,
    TEX_SHOULDER,
    TEX_TERRAIN,
    TEX_FOLIAGE,
    TEX_BUILDING,
    TEX_GLOW,
    TEX_FONT,
    TEX_COUNT
};

struct GpuTexture {
    void* vramPtr;
    int width;
    int height;
    int psm; // GU_PSM_5650 or GU_PSM_4444
};

class TextureManager {
public:
    void init();
    void bind(TexId id) const;
    const GpuTexture& get(TexId id) const { return tex_[id]; }
    uint32_t getVramUsedBytes() const { return vramUsed_; }

    // Look up UV rect in TEX_FONT (128x128 4444 atlas covering ASCII 32..127 + Cyrillic А-Я, а-я, Ё, ё)
    static void glyphUV(uint32_t codepoint, float& u0, float& v0, float& u1, float& v1);

private:
    GpuTexture tex_[TEX_COUNT]{};
    uint32_t vramUsed_ = 0;

    void* allocVram(uint32_t bytes);
    void buildAsphalt(uint16_t* dst, int w, int h);
    void buildShoulder(uint16_t* dst, int w, int h);
    void buildTerrain(uint16_t* dst, int w, int h);
    void buildFoliage(uint16_t* dst, int w, int h);
    void buildBuilding(uint16_t* dst, int w, int h);
    void buildGlow(uint16_t* dst, int w, int h);
    void buildFont(uint16_t* dst, int w, int h);
};

} // namespace ir
