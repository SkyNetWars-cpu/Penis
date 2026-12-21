#include "TextureManager.h"
#include "../core/Math.h"
#include <pspgu.h>
#include <pspge.h>
#include <pspkernel.h>
#include <cstring>

namespace ir {

static inline uint16_t pack565(uint8_t r, uint8_t g, uint8_t b) {
    // PSP GU_PSM_5650 is BGR565 in little-endian memory
    return static_cast<uint16_t>(((r >> 3) & 0x1Fu) |
                                 (((g >> 2) & 0x3Fu) << 5) |
                                 (((b >> 3) & 0x1Fu) << 11));
}

static inline uint16_t pack4444(uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    return static_cast<uint16_t>(((r >> 4) & 0xFu) |
                                 (((g >> 4) & 0xFu) << 4) |
                                 (((b >> 4) & 0xFu) << 8) |
                                 (((a >> 4) & 0xFu) << 12));
}

void* TextureManager::allocVram(uint32_t bytes) {
    uint32_t aligned = (bytes + 15u) & ~15u;
    uint8_t* base = static_cast<uint8_t*>(sceGeEdramGetAddr());
    void* ptr = base + VRAM_TEX_OFFSET + vramUsed_;
    vramUsed_ += aligned;
    return ptr;
}

void TextureManager::init() {
    vramUsed_ = 0;

    // 1. Asphalt 128x128 (32 KB)
    tex_[TEX_ASPHALT] = {allocVram(128 * 128 * 2), 128, 128, GU_PSM_5650};
    buildAsphalt(static_cast<uint16_t*>(tex_[TEX_ASPHALT].vramPtr), 128, 128);

    // 2. Shoulder 64x64 (8 KB)
    tex_[TEX_SHOULDER] = {allocVram(64 * 64 * 2), 64, 64, GU_PSM_5650};
    buildShoulder(static_cast<uint16_t*>(tex_[TEX_SHOULDER].vramPtr), 64, 64);

    // 3. Terrain 64x64 (8 KB)
    tex_[TEX_TERRAIN] = {allocVram(64 * 64 * 2), 64, 64, GU_PSM_5650};
    buildTerrain(static_cast<uint16_t*>(tex_[TEX_TERRAIN].vramPtr), 64, 64);

    // 4. Foliage 64x64 (8 KB)
    tex_[TEX_FOLIAGE] = {allocVram(64 * 64 * 2), 64, 64, GU_PSM_5650};
    buildFoliage(static_cast<uint16_t*>(tex_[TEX_FOLIAGE].vramPtr), 64, 64);

    // 5. Building facade 64x64 (8 KB)
    tex_[TEX_BUILDING] = {allocVram(64 * 64 * 2), 64, 64, GU_PSM_5650};
    buildBuilding(static_cast<uint16_t*>(tex_[TEX_BUILDING].vramPtr), 64, 64);

    // 6. Soft glow / shadow 64x64 (8 KB, 4444)
    tex_[TEX_GLOW] = {allocVram(64 * 64 * 2), 64, 64, GU_PSM_4444};
    buildGlow(static_cast<uint16_t*>(tex_[TEX_GLOW].vramPtr), 64, 64);

    // 7. Crisp ASCII + Cyrillic font atlas 128x128 (32 KB, 4444)
    tex_[TEX_FONT] = {allocVram(128 * 128 * 2), 128, 128, GU_PSM_4444};
    buildFont(static_cast<uint16_t*>(tex_[TEX_FONT].vramPtr), 128, 128);

    sceKernelDcacheWritebackInvalidateAll();
}

void TextureManager::bind(TexId id) const {
    const GpuTexture& t = tex_[id];
    sceGuTexMode(t.psm, 0, 0, 0);
    sceGuTexImage(0, t.width, t.height, t.width, t.vramPtr);
    if (id == TEX_FONT) {
        sceGuTexFilter(GU_NEAREST, GU_NEAREST);
        sceGuTexWrap(GU_CLAMP, GU_CLAMP);
    } else if (id == TEX_GLOW) {
        sceGuTexFilter(GU_LINEAR, GU_LINEAR);
        sceGuTexWrap(GU_CLAMP, GU_CLAMP);
    } else {
        sceGuTexFilter(GU_LINEAR, GU_LINEAR);
        sceGuTexWrap(GU_REPEAT, GU_REPEAT);
    }
}

void TextureManager::buildAsphalt(uint16_t* dst, int w, int h) {
    Rng r(101u);
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            int grain = r.rangeInt(-12, 12);
            int base = 66 + grain;
            // Subtle worn tire tracks near lanes
            if ((x >= 18 && x <= 32) || (x >= 46 && x <= 58) ||
                (x >= 70 && x <= 82) || (x >= 96 && x <= 110)) {
                base -= 7;
            }
            // Crisp painted edge lines
            if (x <= 3 || x >= w - 4) {
                dst[y * w + x] = pack565(225, 224, 214);
                continue;
            }
            // Dashed center line
            if (x >= w / 2 - 2 && x <= w / 2 + 1 && (y % 64) < 34) {
                dst[y * w + x] = pack565(236, 198, 72);
                continue;
            }
            uint8_t c = static_cast<uint8_t>(clampf(static_cast<float>(base), 38.0f, 108.0f));
            dst[y * w + x] = pack565(c, c, static_cast<uint8_t>(c + 2));
        }
    }
}

void TextureManager::buildShoulder(uint16_t* dst, int w, int h) {
    Rng r(202u);
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            int g = r.rangeInt(-22, 22);
            uint8_t rv = static_cast<uint8_t>(clampf(162.0f + g, 110.0f, 215.0f));
            uint8_t gv = static_cast<uint8_t>(clampf(152.0f + g, 102.0f, 205.0f));
            uint8_t bv = static_cast<uint8_t>(clampf(132.0f + g, 88.0f, 185.0f));
            dst[y * w + x] = pack565(rv, gv, bv);
        }
    }
}

void TextureManager::buildTerrain(uint16_t* dst, int w, int h) {
    Rng r(303u);
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            float n = valueNoise2D(x * 0.16f, y * 0.16f, 77u);
            int g = r.rangeInt(-14, 14);
            float b = 185.0f + (n - 0.5f) * 65.0f + g;
            uint8_t v = static_cast<uint8_t>(clampf(b, 125.0f, 245.0f));
            dst[y * w + x] = pack565(v, v, v);
        }
    }
}

void TextureManager::buildFoliage(uint16_t* dst, int w, int h) {
    Rng r(404u);
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            int patch = ((x / 4 + y / 4) & 1) ? 14 : -14;
            int v = static_cast<int>(clampf(192.0f + patch + r.rangeInt(-24, 24), 118.0f, 248.0f));
            dst[y * w + x] = pack565(static_cast<uint8_t>(v), static_cast<uint8_t>(v), static_cast<uint8_t>(v));
        }
    }
}

void TextureManager::buildBuilding(uint16_t* dst, int w, int h) {
    Rng r(505u);
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            int bx = x % 16;
            int by = y % 16;
            if (bx >= 3 && bx <= 12 && by >= 3 && by <= 10) {
                // Window pane
                uint8_t t = static_cast<uint8_t>(118 + ((x + y) & 7) * 4);
                dst[y * w + x] = pack565(t, static_cast<uint8_t>(t + 14), static_cast<uint8_t>(t + 26));
            } else {
                uint8_t wall = static_cast<uint8_t>(clampf(212.0f + r.rangeInt(-12, 12), 170.0f, 244.0f));
                dst[y * w + x] = pack565(wall, wall, wall);
            }
        }
    }
}

void TextureManager::buildGlow(uint16_t* dst, int w, int h) {
    float cx = (w - 1) * 0.5f;
    float cy = (h - 1) * 0.5f;
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            float dx = (x - cx) / cx;
            float dy = (y - cy) / cy;
            float d = std::sqrt(dx * dx + dy * dy);
            float a = clampf(1.0f - d, 0.0f, 1.0f);
            a = a * a;
            dst[y * w + x] = pack4444(255, 255, 255, static_cast<uint8_t>(a * 255.0f));
        }
    }
}

// Minimal crisp 5x7 glyph rows (bits 4..0) for ASCII 32..95 + Cyrillic А..Я (0x0410..0x042F)
static void getGlyph5x7(uint32_t cp, uint8_t out[7]) {
    // Uppercase Latin & digits & common punctuation
    static const uint8_t digits[10][7] = {
        {14,17,19,21,25,17,14},{4,12,4,4,4,4,14},{14,17,1,6,8,16,31},{30,1,1,14,1,1,30},
        {2,6,10,18,31,2,2},{31,16,30,1,1,17,14},{14,16,30,17,17,17,14},{31,1,2,4,8,8,8},
        {14,17,17,14,17,17,14},{14,17,17,15,1,2,12}
    };
    static const uint8_t latin[26][7] = {
        {14,17,17,31,17,17,17},{30,17,17,30,17,17,30},{14,17,16,16,16,17,14},{28,18,17,17,17,18,28},
        {31,16,16,30,16,16,31},{31,16,16,30,16,16,16},{14,17,16,23,17,17,14},{17,17,17,31,17,17,17},
        {14,4,4,4,4,4,14},{7,2,2,2,18,18,12},{17,18,20,24,20,18,17},{16,16,16,16,16,16,31},
        {17,27,21,21,17,17,17},{17,25,21,19,17,17,17},{14,17,17,17,17,17,14},{30,17,17,30,16,16,16},
        {14,17,17,17,21,18,13},{30,17,17,30,20,18,17},{15,16,16,14,1,1,30},{31,4,4,4,4,4,4},
        {17,17,17,17,17,17,14},{17,17,17,17,17,10,4},{17,17,17,21,21,27,17},{17,17,10,4,10,17,17},
        {17,17,10,4,4,4,4},{31,1,2,4,8,16,31}
    };
    static const uint8_t cyr[32][7] = {
        {14,17,17,31,17,17,17}, // А
        {31,16,16,30,17,17,30}, // Б
        {30,17,17,30,17,17,30}, // В
        {31,16,16,16,16,16,16}, // Г
        {6,10,10,10,10,31,17},  // Д
        {31,16,16,30,16,16,31}, // Е
        {21,21,14,4,14,21,21},  // Ж
        {14,17,1,6,1,17,14},    // З
        {17,17,19,21,25,17,17}, // И
        {14,17,19,21,25,17,17}, // Й (dot handled in glyph)
        {17,18,20,24,20,18,17}, // К
        {7,9,9,9,9,9,17},       // Л
        {17,27,21,21,17,17,17}, // М
        {17,17,17,31,17,17,17}, // Н
        {14,17,17,17,17,17,14}, // О
        {31,17,17,17,17,17,17}, // П
        {30,17,17,30,16,16,16}, // Р
        {14,17,16,16,16,17,14}, // С
        {31,4,4,4,4,4,4},       // Т
        {17,17,17,15,1,17,14},  // У
        {14,21,21,14,4,4,4},    // Ф
        {17,17,10,4,10,17,17},  // Х
        {17,17,17,17,17,31,1},  // Ц
        {17,17,17,15,1,1,1},    // Ч
        {21,21,21,21,21,21,31}, // Ш
        {21,21,21,21,21,31,1},  // Щ
        {24,8,8,14,9,9,14},     // Ъ
        {17,17,25,21,21,21,25}, // Ы
        {16,16,16,30,17,17,30}, // Ь
        {14,17,1,7,1,17,14},    // Э
        {18,21,21,29,21,21,18}, // Ю
        {15,17,17,15,5,9,17}    // Я
    };

    for (int i = 0; i < 7; ++i) out[i] = 0;
    if (cp >= 'a' && cp <= 'z') cp -= 32;
    if (cp >= 0x0430 && cp <= 0x044F) cp -= 32;
    if (cp == 0x0451 || cp == 0x0401) cp = 0x0415; // Ё/ё -> Е visual fallback

    if (cp >= '0' && cp <= '9') {
        std::memcpy(out, digits[cp - '0'], 7);
    } else if (cp >= 'A' && cp <= 'Z') {
        std::memcpy(out, latin[cp - 'A'], 7);
    } else if (cp >= 0x0410 && cp <= 0x042F) {
        std::memcpy(out, cyr[cp - 0x0410], 7);
    } else {
        switch (cp) {
            case ':': out[2] = 4; out[4] = 4; break;
            case '.': out[6] = 4; break;
            case ',': out[5] = 4; out[6] = 8; break;
            case '-': out[3] = 30; break;
            case '+': out[1] = 4; out[2] = 4; out[3] = 31; out[4] = 4; out[5] = 4; break;
            case '/': out[1]=1; out[2]=2; out[3]=4; out[4]=8; out[5]=16; break;
            case '%': out[0]=25; out[1]=25; out[2]=2; out[3]=4; out[4]=8; out[5]=19; out[6]=19; break;
            case '!': out[0]=4; out[1]=4; out[2]=4; out[3]=4; out[4]=4; out[6]=4; break;
            case '?': out[0]=14; out[1]=17; out[2]=2; out[3]=4; out[4]=4; out[6]=4; break;
            case '(': out[0]=2; out[1]=4; out[2]=8; out[3]=8; out[4]=8; out[5]=4; out[6]=2; break;
            case ')': out[0]=8; out[1]=4; out[2]=2; out[3]=2; out[4]=2; out[5]=4; out[6]=8; break;
            case '>': out[1]=16; out[2]=8; out[3]=4; out[4]=8; out[5]=16; break;
            case '<': out[1]=2; out[2]=4; out[3]=8; out[4]=4; out[5]=2; break;
            default: break;
        }
    }
}

// Atlas layout: 16 columns x 16 rows of 8x8 cells inside 128x128
// Cell 0..95 = ASCII 32..127, Cell 96..127 = Cyrillic 0x0410..0x042F
static int glyphCell(uint32_t cp) {
    if (cp >= 'a' && cp <= 'z') cp -= 32;
    if (cp >= 0x0430 && cp <= 0x044F) cp -= 32;
    if (cp == 0x0451 || cp == 0x0401) cp = 0x0415;
    if (cp >= 32 && cp <= 127) return static_cast<int>(cp - 32);
    if (cp >= 0x0410 && cp <= 0x042F) return 96 + static_cast<int>(cp - 0x0410);
    return 0;
}

void TextureManager::buildFont(uint16_t* dst, int w, int h) {
    std::memset(dst, 0, static_cast<size_t>(w * h * 2));
    uint8_t rows[7];
    for (int cell = 0; cell < 128; ++cell) {
        uint32_t cp = (cell < 96) ? static_cast<uint32_t>(32 + cell)
                                  : static_cast<uint32_t>(0x0410 + (cell - 96));
        getGlyph5x7(cp, rows);
        int cx = (cell & 15) * 8;
        int cy = (cell >> 4) * 8;
        for (int r = 0; r < 7; ++r) {
            for (int c = 0; c < 5; ++c) {
                if (rows[r] & (1u << (4 - c))) {
                    dst[(cy + r) * w + (cx + c)] = pack4444(255, 255, 255, 255);
                }
            }
        }
    }
}

void TextureManager::glyphUV(uint32_t codepoint, float& u0, float& v0, float& u1, float& v1) {
    int cell = glyphCell(codepoint);
    int cx = (cell & 15) * 8;
    int cy = (cell >> 4) * 8;
    u0 = cx / 128.0f;
    v0 = cy / 128.0f;
    u1 = (cx + 6.0f) / 128.0f;
    v1 = (cy + 7.5f) / 128.0f;
}

} // namespace ir
