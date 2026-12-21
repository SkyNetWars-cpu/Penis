#include "Textures.h"
#include "MathUtil.h"
#include <pspkernel.h>
#include <cmath>
#include <cstring>

namespace ac {

static uint32_t __attribute__((aligned(16))) s_asphalt[64 * 64];
static uint32_t __attribute__((aligned(16))) s_cobble[64 * 64];
static uint32_t __attribute__((aligned(16))) s_grass[64 * 64];
static uint32_t __attribute__((aligned(16))) s_facade[64 * 64];
static uint32_t __attribute__((aligned(16))) s_glow[64 * 64];
static uint32_t __attribute__((aligned(16))) s_font[128 * 64];

// Rows 0..3: ASCII 32..95 (64 glyphs, 8x8 cell each, 16 cols x 4 rows)
static const uint8_t FONT_ASCII[64][7] = {
    {0,0,0,0,0,0,0}, {4,4,4,4,4,0,4}, {10,10,0,0,0,0,0}, {10,31,10,10,31,10,0},
    {4,15,20,14,5,30,4}, {24,25,2,4,8,19,3}, {12,18,20,8,21,18,13}, {4,4,8,0,0,0,0},
    {2,4,8,8,8,4,2}, {8,4,2,2,2,4,8}, {0,4,21,14,21,4,0}, {0,4,4,31,4,4,0},
    {0,0,0,0,4,4,8}, {0,0,0,31,0,0,0}, {0,0,0,0,0,0,4}, {1,2,2,4,8,8,16},
    {14,17,19,21,25,17,14}, {4,12,4,4,4,4,14}, {14,17,1,2,4,8,31}, {31,2,4,2,1,17,14},
    {2,6,10,18,31,2,2}, {31,16,30,1,1,17,14}, {6,8,16,30,17,17,14}, {31,1,2,4,8,8,8},
    {14,17,17,14,17,17,14}, {14,17,17,15,1,2,12}, {0,4,0,0,0,4,0}, {0,4,0,0,4,4,8},
    {2,4,8,16,8,4,2}, {0,0,31,0,31,0,0}, {8,4,2,1,2,4,8}, {14,17,1,2,4,0,4},
    {14,17,23,21,23,16,14}, {14,17,17,31,17,17,17}, {30,17,17,30,17,17,30}, {14,17,16,16,16,17,14},
    {28,18,17,17,17,18,28}, {31,16,16,30,16,16,31}, {31,16,16,30,16,16,16}, {14,17,16,23,17,17,15},
    {17,17,17,31,17,17,17}, {14,4,4,4,4,4,14}, {7,2,2,2,18,18,12}, {17,18,20,24,20,18,17},
    {16,16,16,16,16,16,31}, {17,27,21,21,17,17,17}, {17,25,21,19,17,17,17}, {14,17,17,17,17,17,14},
    {30,17,17,30,16,16,16}, {14,17,17,17,21,18,13}, {30,17,17,30,20,18,17}, {14,17,16,14,1,17,14},
    {31,4,4,4,4,4,4}, {17,17,17,17,17,17,14}, {17,17,17,17,17,10,4}, {17,17,17,21,21,27,17},
    {17,17,10,4,10,17,17}, {17,17,10,4,4,4,4}, {31,1,2,4,8,16,31}, {14,8,8,8,8,8,14},
    {16,8,8,4,2,2,1}, {14,2,2,2,2,2,14}, {4,10,17,0,0,0,0}, {0,0,0,0,0,0,31},
};

// Rows 4..6: Cyrillic uppercase А..Я (32 glyphs) + Ё (slot 96)
static const uint8_t FONT_CYR[33][7] = {
    {14,17,17,31,17,17,17}, // А
    {31,16,16,30,17,17,30}, // Б
    {30,17,17,30,17,17,30}, // В
    {31,16,16,16,16,16,16}, // Г
    {6,10,10,10,10,31,17},  // Д
    {31,16,16,30,16,16,31}, // Е
    {17,21,14,14,14,21,17}, // Ж
    {14,17,1,6,1,17,14},    // З
    {17,17,19,21,25,17,17}, // И
    {10,4,17,19,21,25,17},  // Й
    {17,18,20,24,20,18,17}, // К
    {7,9,9,9,9,17,17},      // Л
    {17,27,21,21,17,17,17}, // М
    {17,17,17,31,17,17,17}, // Н
    {14,17,17,17,17,17,14}, // О
    {31,17,17,17,17,17,17}, // П
    {30,17,17,30,16,16,16}, // Р
    {14,17,16,16,16,17,14}, // С
    {31,4,4,4,4,4,4},       // Т
    {17,17,17,15,1,2,12},   // У
    {4,14,21,21,14,4,4},    // Ф
    {17,17,10,4,10,17,17},  // Х
    {17,17,17,17,17,31,1},  // Ц
    {17,17,17,15,1,1,1},    // Ч
    {17,17,17,21,21,21,31}, // Ш
    {17,17,21,21,21,31,1},  // Щ
    {24,8,8,14,9,9,14},     // Ъ
    {17,17,29,19,19,19,29}, // Ы
    {16,16,16,30,17,17,30}, // Ь
    {14,17,1,7,1,17,14},    // Э
    {18,21,21,29,21,21,18}, // Ю
    {15,17,17,15,5,9,17},   // Я
    {10,0,31,16,30,16,31},  // Ё
};

static uint32_t* uploadTex(uint8_t*& vramCursor, uint32_t* src, int w, int h) {
    if (!vramCursor) return src;
    size_t bytes = static_cast<size_t>(w) * static_cast<size_t>(h) * sizeof(uint32_t);
    uint32_t* dst = reinterpret_cast<uint32_t*>(vramCursor);
    std::memcpy(dst, src, bytes);
    vramCursor += (bytes + 15u) & ~15u;
    return dst;
}

void ProceduralTextures::init(uint8_t* vramBase) {
    FastRng rng(404);

    // 1. Rich asphalt grain with subtle tire wear bands (64x64)
    for (int y = 0; y < 64; ++y) {
        int wear = ((y >= 12 && y <= 22) || (y >= 42 && y <= 52)) ? -4 : 0;
        for (int x = 0; x < 64; ++x) {
            int n = rng.rangeInt(-10, 10) + wear;
            s_asphalt[y * 64 + x] = abgr(
                static_cast<uint8_t>(clampf(50 + n, 28, 76)),
                static_cast<uint8_t>(clampf(55 + n, 32, 82)),
                static_cast<uint8_t>(clampf(66 + n, 40, 96)));
        }
    }

    // 2. Old Town warm cobblestone (64x64)
    for (int y = 0; y < 64; ++y) {
        int row = y / 8;
        int off = (row & 1) ? 8 : 0;
        for (int x = 0; x < 64; ++x) {
            bool mortar = (y % 8 == 0) || ((x + off) % 16 == 0);
            if (mortar) {
                s_cobble[y * 64 + x] = abgr(52, 44, 38);
            } else {
                int bevel = (y % 8 == 1 || (x + off) % 16 == 1) ? 10 : 0;
                int v = ((row * 7 + ((x + off) / 16) * 13) % 16) - 8 + bevel;
                s_cobble[y * 64 + x] = abgr(
                    static_cast<uint8_t>(clampf(114 + v, 72, 160)),
                    static_cast<uint8_t>(clampf(98 + v, 62, 144)),
                    static_cast<uint8_t>(clampf(86 + v, 54, 132)));
            }
        }
    }

    // 3. Layered park grass (64x64)
    for (int y = 0; y < 64; ++y) {
        int stripe = ((y / 16) & 1) ? 5 : -3;
        for (int x = 0; x < 64; ++x) {
            int n = rng.rangeInt(-12, 12) + stripe;
            s_grass[y * 64 + x] = abgr(
                static_cast<uint8_t>(clampf(58 + n, 36, 92)),
                static_cast<uint8_t>(clampf(104 + n, 68, 142)),
                static_cast<uint8_t>(clampf(56 + n, 34, 88)));
        }
    }

    // 4. Architectural building facade with window mullions & floor cornices (64x64)
    for (int y = 0; y < 64; ++y) {
        int gy = y % 16;
        bool cornice = (gy == 0 || gy == 15);
        for (int x = 0; x < 64; ++x) {
            int gx = x % 16;
            bool win = (gx >= 3 && gx <= 12 && gy >= 3 && gy <= 11);
            bool mullion = (gx == 7 || gy == 7);
            if (win && !mullion) {
                bool shine = (gx <= 6 && gy <= 6);
                s_facade[y * 64 + x] = shine ? abgr(186, 212, 232) : abgr(104, 128, 150);
            } else if (win && mullion) {
                s_facade[y * 64 + x] = abgr(170, 178, 186);
            } else if (cornice) {
                s_facade[y * 64 + x] = abgr(192, 190, 184);
            } else {
                int n = rng.rangeInt(-7, 7);
                s_facade[y * 64 + x] = abgr(
                    static_cast<uint8_t>(clampf(228 + n, 200, 245)),
                    static_cast<uint8_t>(clampf(225 + n, 198, 242)),
                    static_cast<uint8_t>(clampf(218 + n, 192, 236)));
            }
        }
    }

    // 5. Soft radial glow (64x64)
    for (int y = 0; y < 64; ++y) {
        for (int x = 0; x < 64; ++x) {
            float dx = (x - 31.5f) / 31.5f;
            float dy = (y - 31.5f) / 31.5f;
            float a = clampf(1.0f - std::sqrt(dx * dx + dy * dy), 0.0f, 1.0f);
            a = a * a * (1.25f - 0.25f * a);
            s_glow[y * 64 + x] = abgr(255, 255, 255, static_cast<uint8_t>(clampf(a, 0.0f, 1.0f) * 255.0f));
        }
    }

    // 6. Combined ASCII + Cyrillic 8x8 atlas (128x64: 16 cols x 8 rows)
    std::memset(s_font, 0, sizeof(s_font));
    auto blit = [](int slot, const uint8_t glyph[7]) {
        int cx = (slot % 16) * 8;
        int cy = (slot / 16) * 8;
        for (int r = 0; r < 7; ++r) {
            uint8_t bits = glyph[r];
            for (int c = 0; c < 5; ++c) {
                if (bits & (1 << (4 - c))) {
                    s_font[(cy + r) * 128 + (cx + c + 1)] = abgr(255, 255, 255, 255);
                }
            }
        }
    };
    for (int i = 0; i < 64; ++i) blit(i, FONT_ASCII[i]);
    for (int i = 0; i < 33; ++i) blit(64 + i, FONT_CYR[i]);

    // Upload all 6 textures contiguously into fast PSP eDRAM (total = 114 KB)
    uint8_t* cursor = vramBase;
    asphalt = {64, 64, uploadTex(cursor, s_asphalt, 64, 64)};
    cobble  = {64, 64, uploadTex(cursor, s_cobble,  64, 64)};
    grass   = {64, 64, uploadTex(cursor, s_grass,   64, 64)};
    facade  = {64, 64, uploadTex(cursor, s_facade,  64, 64)};
    glow    = {64, 64, uploadTex(cursor, s_glow,    64, 64)};
    font    = {128, 64, uploadTex(cursor, s_font,  128, 64)};

    sceKernelDcacheWritebackInvalidateAll();
}

} // namespace ac
