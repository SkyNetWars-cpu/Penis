#include "CityRenderer.h"
#include "MathUtil.h"
#include <pspdisplay.h>
#include <pspge.h>
#include <pspgu.h>
#include <pspgum.h>
#include <pspkernel.h>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace ac {

constexpr int SCR_W = 480;
constexpr int SCR_H = 272;
constexpr int BUF_W = 512;

// VRAM layout inside 2 MB PSP eDRAM:
// 0x000000..0x087FFF : Draw Buffer   (512x272x4 = 557,056 B)
// 0x088000..0x10FFFF : Disp Buffer   (512x272x4 = 557,056 B)
// 0x110000..0x153FFF : Depth Buffer  (512x272x2 = 278,528 B, hardware 16-bit)
// 0x154000..0x16FFFF : All 6 Textures (114,688 B)
constexpr uint32_t VRAM_TEX_OFFSET = BUF_W * SCR_H * 8 + BUF_W * SCR_H * 2;

static unsigned int __attribute__((aligned(16))) s_list[65536];

struct Vtx3C {
    uint32_t color;
    float x, y, z;
};

struct Vtx3T {
    float u, v;
    uint32_t color;
    float x, y, z;
};

struct Vtx2C {
    uint32_t color;
    float x, y, z;
};

struct Vtx2T {
    float u, v;
    uint32_t color;
    float x, y, z;
};

// Pre-allocated CPU batch buffers (zero per-frame allocations, ~10 GE draw calls/frame!)
constexpr int CAP_ASPHALT = 4096;
constexpr int CAP_COBBLE  = 2048;
constexpr int CAP_GRASS   = 2048;
constexpr int CAP_FACADE  = 12288;
constexpr int CAP_SOLID   = 32768;
constexpr int CAP_ALPHA3C = 6144;
constexpr int CAP_GLOW    = 3072;
constexpr int CAP_LINE    = 2048;
constexpr int CAP_UI      = 256;
constexpr int CAP_FONT    = 4096;

static Vtx3T __attribute__((aligned(16))) s_asphalt[CAP_ASPHALT];
static Vtx3T __attribute__((aligned(16))) s_cobble[CAP_COBBLE];
static Vtx3T __attribute__((aligned(16))) s_grass[CAP_GRASS];
static Vtx3T __attribute__((aligned(16))) s_facade[CAP_FACADE];
static Vtx3C __attribute__((aligned(16))) s_solid[CAP_SOLID];
static Vtx3C __attribute__((aligned(16))) s_alpha3C[CAP_ALPHA3C];
static Vtx3T __attribute__((aligned(16))) s_glow[CAP_GLOW];
static Vtx3C __attribute__((aligned(16))) s_lines[CAP_LINE];
static Vtx2C __attribute__((aligned(16))) s_ui[CAP_UI];
static Vtx2T __attribute__((aligned(16))) s_font[CAP_FONT];

static int n_asphalt = 0, n_cobble = 0, n_grass = 0, n_facade = 0;
static int n_solid = 0, n_alpha3C = 0, n_glow = 0, n_lines = 0, n_ui = 0, n_font = 0;

static uint32_t shadeABGR(uint32_t col, float f) {
    uint8_t r = static_cast<uint8_t>(clampf((col & 0xFFu) * f, 0.0f, 255.0f));
    uint8_t g = static_cast<uint8_t>(clampf(((col >> 8) & 0xFFu) * f, 0.0f, 255.0f));
    uint8_t b = static_cast<uint8_t>(clampf(((col >> 16) & 0xFFu) * f, 0.0f, 255.0f));
    uint8_t a = static_cast<uint8_t>((col >> 24) & 0xFFu);
    return abgr(r, g, b, a);
}

static uint32_t decodeUtf8(const char*& p) {
    unsigned char c0 = static_cast<unsigned char>(*p);
    if (c0 == 0) return 0;
    if (c0 < 0x80) { p++; return c0; }
    if ((c0 & 0xE0) == 0xC0 && p[1] != 0) {
        uint32_t cp = ((c0 & 0x1Fu) << 6) | (static_cast<unsigned char>(p[1]) & 0x3Fu);
        p += 2;
        return cp;
    }
    if ((c0 & 0xF0) == 0xE0 && p[1] != 0 && p[2] != 0) {
        uint32_t cp = ((c0 & 0x0Fu) << 12) | ((static_cast<unsigned char>(p[1]) & 0x3Fu) << 6) |
                      (static_cast<unsigned char>(p[2]) & 0x3Fu);
        p += 3;
        return cp;
    }
    p++;
    return '?';
}

static int codepointToSlot(uint32_t cp) {
    if (cp >= 'a' && cp <= 'z') cp -= 32;
    if (cp >= 32 && cp <= 95) return static_cast<int>(cp - 32);
    if (cp >= 0x0430 && cp <= 0x044F) cp -= 0x20;
    if (cp >= 0x0410 && cp <= 0x042F) return 64 + static_cast<int>(cp - 0x0410);
    if (cp == 0x0401 || cp == 0x0451) return 96; // Ё
    return 0;
}

// ---------- Fast Zero-Draw-Call Geometry Builders ----------

static inline void pushTri3C(float x0, float y0, float z0, float x1, float y1, float z1,
                             float x2, float y2, float z2, uint32_t col) {
    if (n_solid + 3 > CAP_SOLID) return;
    s_solid[n_solid++] = {col, x0, y0, z0};
    s_solid[n_solid++] = {col, x1, y1, z1};
    s_solid[n_solid++] = {col, x2, y2, z2};
}

static inline void pushTriAlpha3C(float x0, float y0, float z0, float x1, float y1, float z1,
                                  float x2, float y2, float z2, uint32_t col) {
    if (n_alpha3C + 3 > CAP_ALPHA3C) return;
    s_alpha3C[n_alpha3C++] = {col, x0, y0, z0};
    s_alpha3C[n_alpha3C++] = {col, x1, y1, z1};
    s_alpha3C[n_alpha3C++] = {col, x2, y2, z2};
}

static inline void pushQuad3T(Vtx3T* buf, int& cnt, int cap,
                              float x0, float y0, float z0, float u0, float v0,
                              float x1, float y1, float z1, float u1, float v1,
                              float x2, float y2, float z2, float u2, float v2,
                              float x3, float y3, float z3, float u3, float v3,
                              uint32_t col) {
    if (cnt + 6 > cap) return;
    buf[cnt++] = {u0, v0, col, x0, y0, z0};
    buf[cnt++] = {u1, v1, col, x1, y1, z1};
    buf[cnt++] = {u2, v2, col, x2, y2, z2};
    buf[cnt++] = {u0, v0, col, x0, y0, z0};
    buf[cnt++] = {u2, v2, col, x2, y2, z2};
    buf[cnt++] = {u3, v3, col, x3, y3, z3};
}

static inline void pushFlatQuadC(float cx, float y, float cz, float len, float wid, float angleY, uint32_t col, bool alpha = false) {
    float c = std::cos(angleY), s = std::sin(angleY);
    float hl = len * 0.5f, hw = wid * 0.5f;
    float x0 = cx - hl * c + hw * s, z0 = cz - hl * s - hw * c;
    float x1 = cx + hl * c + hw * s, z1 = cz + hl * s - hw * c;
    float x2 = cx + hl * c - hw * s, z2 = cz + hl * s + hw * c;
    float x3 = cx - hl * c - hw * s, z3 = cz - hl * s + hw * c;
    if (alpha) {
        pushTriAlpha3C(x0, y, z0, x1, y, z1, x2, y, z2, col);
        pushTriAlpha3C(x0, y, z0, x2, y, z2, x3, y, z3, col);
    } else {
        pushTri3C(x0, y, z0, x1, y, z1, x2, y, z2, col);
        pushTri3C(x0, y, z0, x2, y, z2, x3, y, z3, col);
    }
}

static inline void pushBoxAlphaFront(float cx, float y0, float z, float sx, float sy, uint32_t col) {
    float hx = sx * 0.5f;
    float x0 = cx - hx, x1 = cx + hx;
    float y1 = y0 + sy;
    pushTriAlpha3C(x0, y0, z, x1, y0, z, x1, y1, z, col);
    pushTriAlpha3C(x0, y0, z, x1, y1, z, x0, y1, z, col);
}

static inline void pushFlatQuadT(Vtx3T* buf, int& cnt, int cap,
                                 float cx, float y, float cz, float len, float wid, float angleY,
                                 float uScale, float vScale, uint32_t col) {
    float c = std::cos(angleY), s = std::sin(angleY);
    float hl = len * 0.5f, hw = wid * 0.5f;
    float x0 = cx - hl * c + hw * s, z0 = cz - hl * s - hw * c;
    float x1 = cx + hl * c + hw * s, z1 = cz + hl * s - hw * c;
    float x2 = cx + hl * c - hw * s, z2 = cz + hl * s + hw * c;
    float x3 = cx - hl * c - hw * s, z3 = cz - hl * s + hw * c;
    pushQuad3T(buf, cnt, cap,
               x0, y, z0, 0.0f,   0.0f,
               x1, y, z1, uScale, 0.0f,
               x2, y, z2, uScale, vScale,
               x3, y, z3, 0.0f,   vScale,
               col);
}

static inline void pushBox(float cx, float y0, float cz, float sx, float sy, float sz,
                           uint32_t colTop, uint32_t colSide, uint32_t colFront, bool texSides = false) {
    float hx = sx * 0.5f, hz = sz * 0.5f;
    float x0 = cx - hx, x1 = cx + hx;
    float z0 = cz - hz, z1 = cz + hz;
    float y1 = y0 + sy;

    // Top (+Y)
    pushTri3C(x0, y1, z1, x1, y1, z1, x1, y1, z0, colTop);
    pushTri3C(x0, y1, z1, x1, y1, z0, x0, y1, z0, colTop);

    if (texSides) {
        float uW = sx / 64.0f;
        float uD = sz / 64.0f;
        float vH = sy / 64.0f;
        // Front (+Z)
        pushQuad3T(s_facade, n_facade, CAP_FACADE,
                   x0, y0, z1, 0.0f, vH,  x1, y0, z1, uW, vH,  x1, y1, z1, uW, 0.0f,  x0, y1, z1, 0.0f, 0.0f, colFront);
        // Back (-Z)
        pushQuad3T(s_facade, n_facade, CAP_FACADE,
                   x1, y0, z0, 0.0f, vH,  x0, y0, z0, uW, vH,  x0, y1, z0, uW, 0.0f,  x1, y1, z0, 0.0f, 0.0f, colSide);
        // Right (+X)
        pushQuad3T(s_facade, n_facade, CAP_FACADE,
                   x1, y0, z1, 0.0f, vH,  x1, y0, z0, uD, vH,  x1, y1, z0, uD, 0.0f,  x1, y1, z1, 0.0f, 0.0f, colSide);
        // Left (-X)
        pushQuad3T(s_facade, n_facade, CAP_FACADE,
                   x0, y0, z0, 0.0f, vH,  x0, y0, z1, uD, vH,  x0, y1, z1, uD, 0.0f,  x0, y1, z0, 0.0f, 0.0f, colSide);
    } else {
        // Front (+Z)
        pushTri3C(x0, y0, z1, x1, y0, z1, x1, y1, z1, colFront);
        pushTri3C(x0, y0, z1, x1, y1, z1, x0, y1, z1, colFront);
        // Back (-Z)
        pushTri3C(x1, y0, z0, x0, y0, z0, x0, y1, z0, colSide);
        pushTri3C(x1, y0, z0, x0, y1, z0, x1, y1, z0, colSide);
        // Right (+X)
        pushTri3C(x1, y0, z1, x1, y0, z0, x1, y1, z0, colSide);
        pushTri3C(x1, y0, z1, x1, y1, z0, x1, y1, z1, colSide);
        // Left (-X)
        pushTri3C(x0, y0, z0, x0, y0, z1, x0, y1, z1, colSide);
        pushTri3C(x0, y0, z0, x0, y1, z1, x0, y1, z0, colSide);
    }
}

// Fast CPU-rotated 3D box (replaces slow sceGumPushMatrix/PopMatrix/DrawArray!)
static inline void pushBoxYaw(float ox, float oy, float oz, float cx, float yBase, float cz,
                              float cosA, float sinA, float sx, float sy, float sz,
                              uint32_t colTop, uint32_t colSide, uint32_t colFront) {
    float hx = sx * 0.5f, hz = sz * 0.5f;
    float lx0 = ox - hx, lx1 = ox + hx;
    float lz0 = oz - hz, lz1 = oz + hz;
    float y0 = yBase + oy, y1 = y0 + sy;

    float px0 = cx + lx0 * cosA - lz0 * sinA, pz0 = cz + lx0 * sinA + lz0 * cosA;
    float px1 = cx + lx1 * cosA - lz0 * sinA, pz1 = cz + lx1 * sinA + lz0 * cosA;
    float px2 = cx + lx1 * cosA - lz1 * sinA, pz2 = cz + lx1 * sinA + lz1 * cosA;
    float px3 = cx + lx0 * cosA - lz1 * sinA, pz3 = cz + lx0 * sinA + lz1 * cosA;

    // Top (+Y)
    pushTri3C(px3, y1, pz3, px2, y1, pz2, px1, y1, pz1, colTop);
    pushTri3C(px3, y1, pz3, px1, y1, pz1, px0, y1, pz0, colTop);
    // Front (+Z local)
    pushTri3C(px3, y0, pz3, px2, y0, pz2, px2, y1, pz2, colFront);
    pushTri3C(px3, y0, pz3, px2, y1, pz2, px3, y1, pz3, colFront);
    // Back (-Z local)
    pushTri3C(px1, y0, pz1, px0, y0, pz0, px0, y1, pz0, colSide);
    pushTri3C(px1, y0, pz1, px0, y1, pz0, px1, y1, pz1, colSide);
    // Right (+X local)
    pushTri3C(px2, y0, pz2, px1, y0, pz1, px1, y1, pz1, colSide);
    pushTri3C(px2, y0, pz2, px1, y1, pz1, px2, y1, pz2, colSide);
    // Left (-X local)
    pushTri3C(px0, y0, pz0, px3, y0, pz3, px3, y1, pz3, colSide);
    pushTri3C(px0, y0, pz0, px3, y1, pz3, px0, y1, pz0, colSide);
}

static inline void pushGableRoof(float cx, float y0, float cz, float sx, float sy, float sz,
                                 uint32_t colLight, uint32_t colDark, uint32_t colGable) {
    float hx = sx * 0.5f + 1.5f, hz = sz * 0.5f + 1.5f;
    float x0 = cx - hx, x1 = cx + hx;
    float z0 = cz - hz, z1 = cz + hz;
    float y1 = y0 + sy;
    if (sx >= sz) {
        // Ridge along X axis
        pushTri3C(x0, y0, z1, x1, y0, z1, x1, y1, cz, colLight);
        pushTri3C(x0, y0, z1, x1, y1, cz, x0, y1, cz, colLight);
        pushTri3C(x1, y0, z0, x0, y0, z0, x0, y1, cz, colDark);
        pushTri3C(x1, y0, z0, x0, y1, cz, x1, y1, cz, colDark);
        pushTri3C(x0, y0, z0, x0, y0, z1, x0, y1, cz, colGable);
        pushTri3C(x1, y0, z1, x1, y0, z0, x1, y1, cz, colGable);
    } else {
        // Ridge along Z axis
        pushTri3C(x0, y0, z0, x0, y0, z1, cx, y1, z1, colLight);
        pushTri3C(x0, y0, z0, cx, y1, z1, cx, y1, z0, colLight);
        pushTri3C(x1, y0, z1, x1, y0, z0, cx, y1, z0, colDark);
        pushTri3C(x1, y0, z1, cx, y1, z0, cx, y1, z1, colDark);
        pushTri3C(x0, y0, z1, x1, y0, z1, cx, y1, z1, colGable);
        pushTri3C(x1, y0, z0, x0, y0, z0, cx, y1, z0, colGable);
    }
}

static inline void pushCylinder(float cx, float y0, float cz, float r, float h,
                                uint32_t colTop, uint32_t colLight, uint32_t colDark, int segs = 8) {
    float y1 = y0 + h;
    for (int i = 0; i < segs; ++i) {
        float a0 = i * (TWO_PI_F / segs);
        float a1 = (i + 1) * (TWO_PI_F / segs);
        float x0 = cx + std::cos(a0) * r, z0 = cz + std::sin(a0) * r;
        float x1 = cx + std::cos(a1) * r, z1 = cz + std::sin(a1) * r;
        uint32_t sc = (i & 1) ? colDark : colLight;
        pushTri3C(cx, y1, cz, x0, y1, z0, x1, y1, z1, colTop);
        pushTri3C(x0, y0, z0, x1, y0, z1, x1, y1, z1, sc);
        pushTri3C(x0, y0, z0, x1, y1, z1, x0, y1, z0, sc);
    }
}

static inline void pushDisc(float cx, float y, float cz, float r, uint32_t col, int segs = 12, bool alpha = false) {
    for (int i = 0; i < segs; ++i) {
        float a0 = i * (TWO_PI_F / segs);
        float a1 = (i + 1) * (TWO_PI_F / segs);
        if (alpha) {
            pushTriAlpha3C(cx, y, cz,
                           cx + std::cos(a0) * r, y, cz + std::sin(a0) * r,
                           cx + std::cos(a1) * r, y, cz + std::sin(a1) * r, col);
        } else {
            pushTri3C(cx, y, cz,
                      cx + std::cos(a0) * r, y, cz + std::sin(a0) * r,
                      cx + std::cos(a1) * r, y, cz + std::sin(a1) * r, col);
        }
    }
}

static inline void pushPyramid(float cx, float y0, float cz, float r, float h,
                               uint32_t colLight, uint32_t colDark, int segs = 6) {
    for (int i = 0; i < segs; ++i) {
        float a0 = i * (TWO_PI_F / segs);
        float a1 = (i + 1) * (TWO_PI_F / segs);
        uint32_t c = (i & 1) ? colDark : colLight;
        pushTri3C(cx, y0 + h, cz,
                  cx + std::cos(a0) * r, y0, cz + std::sin(a0) * r,
                  cx + std::cos(a1) * r, y0, cz + std::sin(a1) * r, c);
    }
}

static inline void pushGlow(float cx, float y, float cz, float r, uint32_t col) {
    pushQuad3T(s_glow, n_glow, CAP_GLOW,
               cx - r, y, cz - r, 0.0f, 0.0f,
               cx + r, y, cz - r, 1.0f, 0.0f,
               cx + r, y, cz + r, 1.0f, 1.0f,
               cx - r, y, cz + r, 0.0f, 1.0f, col);
}

static inline void pushLine(float x1, float y1, float z1, float x2, float y2, float z2, uint32_t col) {
    if (n_lines + 2 > CAP_LINE) return;
    s_lines[n_lines++] = {col, x1, y1, z1};
    s_lines[n_lines++] = {col, x2, y2, z2};
}

static inline void pushUI(float x, float y, float w, float h, uint32_t col) {
    if (n_ui + 2 > CAP_UI) return;
    s_ui[n_ui++] = {col, x, y, 0.0f};
    s_ui[n_ui++] = {col, x + w, y + h, 0.0f};
}

static void pushTextUTF8(float x, float y, float scale, uint32_t col, const char* text) {
    if (!text || !text[0]) return;
    float cx = x, cy = y;
    float adv = 6.2f * scale;
    float sz = 8.0f * scale;
    const char* p = text;
    while (*p) {
        uint32_t cp = decodeUtf8(p);
        if (cp == '\n') { cx = x; cy += 10.0f * scale; continue; }
        int slot = codepointToSlot(cp);
        float u0 = static_cast<float>((slot % 16) * 8);
        float v0 = static_cast<float>((slot / 16) * 8);
        if (n_font + 2 <= CAP_FONT) {
            s_font[n_font++] = {u0, v0, col, cx, cy, 0.0f};
            s_font[n_font++] = {u0 + 8.0f, v0 + 8.0f, col, cx + sz, cy + sz, 0.0f};
        }
        cx += adv;
    }
}

// ---------- Renderer Lifecycle ----------

void CityRenderer::init() {
    if (initialized_) return;

    uint8_t* vramTexBase = static_cast<uint8_t*>(sceGeEdramGetAddr()) + VRAM_TEX_OFFSET;
    tex_.init(vramTexBase);

    sceGuInit();
    sceGuStart(GU_DIRECT, s_list);
    sceGuDrawBuffer(GU_PSM_8888, reinterpret_cast<void*>(0), BUF_W);
    sceGuDispBuffer(SCR_W, SCR_H, reinterpret_cast<void*>(BUF_W * SCR_H * 4), BUF_W);
    sceGuDepthBuffer(reinterpret_cast<void*>(BUF_W * SCR_H * 8), BUF_W);

    sceGuOffset(2048 - (SCR_W / 2), 2048 - (SCR_H / 2));
    sceGuViewport(2048, 2048, SCR_W, SCR_H);
    sceGuDepthRange(65535, 0);
    sceGuDepthFunc(GU_GEQUAL);
    sceGuClearDepth(0);
    sceGuScissor(0, 0, SCR_W, SCR_H);
    sceGuEnable(GU_SCISSOR_TEST);
    sceGuDisable(GU_CULL_FACE);
    sceGuEnable(GU_BLEND);
    sceGuBlendFunc(GU_ADD, GU_SRC_ALPHA, GU_ONE_MINUS_SRC_ALPHA, 0, 0);
    sceGuShadeModel(GU_SMOOTH);
    sceGuTexFunc(GU_TFX_MODULATE, GU_TCC_RGBA);
    sceGuTexFilter(GU_LINEAR, GU_LINEAR);

    sceGuFinish();
    sceGuSync(0, 0);
    sceDisplayWaitVblankStart();
    sceGuDisplay(GU_TRUE);
    initialized_ = true;
}

void CityRenderer::shutdown() {
    if (!initialized_) return;
    sceGuTerm();
    initialized_ = false;
}

bool CityRenderer::inView(float x, float z, float pad) const {
    float dx = x - camX_;
    if (dx > cullX_ + pad || dx < -(cullX_ + pad)) return false;
    float dz = z - camZ_;
    return (dz > -(cullFrontZ_ + pad) && dz < (cullBackZ_ + pad));
}

void CityRenderer::bindTexture(const ProcTexture& t, bool repeat, bool nearest) {
    sceGuEnable(GU_TEXTURE_2D);
    sceGuTexMode(GU_PSM_8888, 0, 0, 0);
    sceGuTexImage(0, t.w, t.h, t.w, t.pixels);
    sceGuTexWrap(repeat ? GU_REPEAT : GU_CLAMP, repeat ? GU_REPEAT : GU_CLAMP);
    sceGuTexFilter(nearest ? GU_NEAREST : GU_LINEAR, nearest ? GU_NEAREST : GU_LINEAR);
}

// ---------- Batched Scene Passes ----------

void CityRenderer::buildGroundAndRiver(const GameCore& core, const LightingPalette& light) {
    // Base city terrain slab
    pushFlatQuadC(WORLD_W * 0.5f, -0.8f, WORLD_H * 0.5f, WORLD_W + 700.0f, WORLD_H + 700.0f, 0.0f, abgr(38, 46, 56));

    float rw = RIVER_X1 - RIVER_X0;
    float rx = (RIVER_X0 + RIVER_X1) * 0.5f;
    if (std::fabs(rx - camX_) < cullX_ + 220.0f) {
        // Stone quay embankments + river promenade strip
        pushBox(RIVER_X0 - 10.0f, -12.0f, WORLD_H * 0.5f, 20.0f, 12.6f, WORLD_H,
                abgr(138, 144, 152), abgr(86, 92, 100), abgr(100, 106, 114));
        pushBox(RIVER_X1 + 10.0f, -12.0f, WORLD_H * 0.5f, 20.0f, 12.6f, WORLD_H,
                abgr(138, 144, 152), abgr(86, 92, 100), abgr(100, 106, 114));
        pushFlatQuadC(rx, -9.5f, WORLD_H * 0.5f, rw, WORLD_H, 0.0f, abgr(20, 62, 92));

        uint32_t rip = light.lampsOn ? abgr(255, 205, 130, 110) : abgr(195, 232, 250, 95);
        for (int i = 0; i < 24; ++i) {
            float rz = std::fmod(i * 106.0f + core.simTime * 28.0f, WORLD_H);
            if (!inView(rx, rz, 60.0f)) continue;
            float rxOff = std::sin(i * 1.9f + core.simTime * 0.8f) * 34.0f;
            pushLine(rx + rxOff - 20.0f, -9.0f, rz, rx + rxOff + 20.0f, -9.0f, rz, rip);
        }
    }

    // 3D Bridges with concrete deck, raised parapet railings, stone piers & bridge lamps
    for (int i = 0; i < 3; ++i) {
        const Bridge& b = core.city.bridges[i];
        float bx = (b.x0 + b.x1) * 0.5f;
        float bw = b.x1 - b.x0;
        if (!inView(bx, b.y, bw * 0.55f + 40.0f)) continue;

        pushBox(bx, -2.0f, b.y, bw, 3.0f, b.width + 10.0f,
                abgr(156, 164, 174), abgr(92, 98, 106), abgr(112, 118, 126));
        pushBox(bx, 1.0f, b.y - b.width * 0.5f - 2.5f, bw, 7.5f, 4.5f,
                abgr(186, 192, 200), abgr(122, 128, 136), abgr(142, 148, 156));
        pushBox(bx, 1.0f, b.y + b.width * 0.5f + 2.5f, bw, 7.5f, 4.5f,
                abgr(186, 192, 200), abgr(122, 128, 136), abgr(142, 148, 156));
        pushBox(bx - 42.0f, -12.0f, b.y, 16.0f, 10.0f, b.width - 10.0f,
                abgr(90, 96, 104), abgr(66, 72, 80), abgr(74, 80, 88));
        pushBox(bx + 42.0f, -12.0f, b.y, 16.0f, 10.0f, b.width - 10.0f,
                abgr(90, 96, 104), abgr(66, 72, 80), abgr(74, 80, 88));
        pushFlatQuadT(s_asphalt, n_asphalt, CAP_ASPHALT, bx, 1.15f, b.y, bw, b.width, 0.0f,
                      bw / 64.0f, b.width / 64.0f, abgr(255, 255, 255));
        // Dashed center line on bridge
        for (float lx = b.x0 + 18.0f; lx < b.x1 - 18.0f; lx += 28.0f) {
            pushLine(lx, 1.38f, b.y, lx + 14.0f, 1.38f, b.y, abgr(244, 210, 120, 185));
        }
        // Decorative bridge lamps
        uint32_t bulb = light.lampsOn ? abgr(255, 224, 150) : abgr(182, 192, 204);
        for (int p = -1; p <= 1; p += 2) {
            for (int side = -1; side <= 1; side += 2) {
                float px = bx + p * 54.0f;
                float pz = b.y + side * (b.width * 0.5f + 2.5f);
                pushBox(px, 8.5f, pz, 2.2f, 16.0f, 2.2f, abgr(76, 82, 92), abgr(58, 64, 72), abgr(66, 72, 82));
                pushBox(px, 24.5f, pz, 4.6f, 2.6f, 4.6f, bulb, bulb, bulb);
                if (light.lampsOn) {
                    pushGlow(px, 1.6f, pz + (side > 0 ? -10.0f : 10.0f), 32.0f, abgr(255, 205, 120, 80));
                }
            }
        }
    }
}

void CityRenderer::buildRiverBoats(const GameCore& core, const LightingPalette& light) {
    float rx = (RIVER_X0 + RIVER_X1) * 0.5f;
    if (std::fabs(rx - camX_) > cullX_ + 180.0f) return;

    for (int i = 0; i < 3; ++i) {
        float dir = (i == 1) ? -1.0f : 1.0f;
        float spd = 28.0f + i * 7.0f;
        float rawZ = i * 820.0f + core.simTime * spd * dir;
        float bz = std::fmod(rawZ + WORLD_H * 4.0f, WORLD_H);
        float bx = rx + (dir > 0.0f ? -36.0f : 36.0f);
        if (!inView(bx, bz, 80.0f)) continue;

        float bob = std::sin(core.simTime * 2.4f + i * 2.1f) * 0.6f;
        float y = -9.2f + bob;
        uint32_t hull = (i == 0) ? abgr(156, 52, 48) : (i == 1) ? abgr(48, 86, 124) : abgr(64, 96, 82);
        // Hull + bow wedge
        pushBox(bx, y, bz, 20.0f, 5.5f, 64.0f, abgr(212, 218, 224), shadeABGR(hull, 0.80f), hull);
        pushBox(bx, y + 5.5f, bz - dir * 18.0f, 15.0f, 9.0f, 16.0f, abgr(240, 244, 248), abgr(192, 202, 212), abgr(212, 220, 228));
        // Colorful cargo containers
        uint32_t c1 = (i == 0) ? abgr(234, 158, 42) : (i == 1) ? abgr(58, 166, 146) : abgr(196, 68, 56);
        uint32_t c2 = (i == 0) ? abgr(52, 132, 198) : (i == 1) ? abgr(212, 84, 62) : abgr(230, 188, 64);
        pushBox(bx - 3.6f, y + 5.5f, bz + dir * 10.0f, 6.5f, 5.5f, 22.0f, c1, shadeABGR(c1, 0.72f), c1);
        pushBox(bx + 3.6f, y + 5.5f, bz + dir * 10.0f, 6.5f, 5.5f, 22.0f, c2, shadeABGR(c2, 0.72f), c2);

        // V-shaped water wake lines behind stern
        uint32_t wake = abgr(220, 240, 255, 135);
        pushLine(bx - 7.0f, -9.0f, bz - dir * 32.0f, bx - 18.0f, -9.0f, bz - dir * 68.0f, wake);
        pushLine(bx + 7.0f, -9.0f, bz - dir * 32.0f, bx + 18.0f, -9.0f, bz - dir * 68.0f, wake);

        if (light.lampsOn) {
            pushGlow(bx, y + 14.5f, bz - dir * 18.0f, 22.0f, abgr(255, 232, 175, 110));
        }
    }
}

void CityRenderer::buildRoadsAndRoundabout(const GameCore& core) {
    const RoadNetwork& net = core.city.network;
    for (int i = 0; i < net.edgeCount; ++i) {
        const RoadEdge& e = net.edges[i];
        if (e.isRoundabout || e.isBridge) continue;
        if (e.from > e.to && !e.oneWay) continue;
        float mx = (e.cx1 + e.cx2) * 0.5f;
        float mz = (e.cy1 + e.cy2) * 0.5f;
        if (!inView(mx, mz, e.length * 0.55f + 40.0f)) continue;

        float len = e.length + e.roadWidth * 0.58f;
        if (e.surface == SURF_COBBLE) {
            pushFlatQuadT(s_cobble, n_cobble, CAP_COBBLE, mx, 0.22f, mz, len, e.roadWidth, e.heading,
                          len / 64.0f, e.roadWidth / 64.0f, abgr(234, 220, 200));
        } else {
            pushFlatQuadT(s_asphalt, n_asphalt, CAP_ASPHALT, mx, 0.22f, mz, len, e.roadWidth, e.heading,
                          len / 64.0f, e.roadWidth / 64.0f, abgr(255, 255, 255));
            // Crisp dashed center divider
            if (!e.oneWay) {
                float segs = e.length / 32.0f;
                int count = static_cast<int>(segs);
                for (int k = 0; k < count; ++k) {
                    float t0 = (k + 0.15f) / segs;
                    float t1 = (k + 0.65f) / segs;
                    pushLine(e.cx1 + (e.cx2 - e.cx1) * t0, 0.45f, e.cy1 + (e.cy2 - e.cy1) * t0,
                             e.cx1 + (e.cx2 - e.cx1) * t1, 0.45f, e.cy1 + (e.cy2 - e.cy1) * t1,
                             abgr(240, 206, 120, 165));
                }
            }
            // Subtle directional lane chevron in right lane
            if (e.length > 160.0f) {
                float nx = -e.dirY, ny = e.dirX;
                float ax = mx + nx * (e.roadWidth * 0.24f);
                float az = mz + ny * (e.roadWidth * 0.24f);
                uint32_t arrow = abgr(230, 236, 242, 110);
                pushLine(ax + e.dirX * 10.0f, 0.44f, az + e.dirY * 10.0f,
                         ax - e.dirX * 5.0f + nx * 6.0f, 0.44f, az - e.dirY * 5.0f + ny * 6.0f, arrow);
                pushLine(ax + e.dirX * 10.0f, 0.44f, az + e.dirY * 10.0f,
                         ax - e.dirX * 5.0f - nx * 6.0f, 0.44f, az - e.dirY * 5.0f - ny * 6.0f, arrow);
            }
        }
    }

    // 3D Roundabout island + tiered central fountain + flower ring
    if (inView(RB_CX, RB_CY, RB_R + RB_W)) {
        pushDisc(RB_CX, 0.26f, RB_CY, RB_R + RB_W * 0.54f, abgr(54, 60, 70), 20);
        pushDisc(RB_CX, 3.2f, RB_CY, RB_R - RB_W * 0.48f, abgr(156, 164, 174), 18);
        pushDisc(RB_CX, 3.6f, RB_CY, RB_R - RB_W * 0.56f, abgr(62, 108, 58), 16);
        // Flower bed dots around monument
        for (int i = 0; i < 8; ++i) {
            float a = i * (TWO_PI_F / 8.0f);
            uint32_t fc = (i & 1) ? abgr(244, 114, 182) : abgr(251, 191, 36);
            pushDisc(RB_CX + std::cos(a) * 44.0f, 3.85f, RB_CY + std::sin(a) * 44.0f, 7.0f, fc, 6);
        }
        pushBox(RB_CX, 3.6f, RB_CY, 56.0f, 6.0f, 56.0f, abgr(206, 214, 224), abgr(142, 150, 160), abgr(162, 170, 180));
        pushDisc(RB_CX, 9.8f, RB_CY, 22.0f, abgr(56, 189, 248), 12);
        float jetH = 14.0f + std::sin(core.simTime * 6.0f) * 3.2f;
        pushCylinder(RB_CX, 9.8f, RB_CY, 3.8f, jetH, abgr(215, 248, 255), abgr(100, 212, 252), abgr(140, 228, 255), 6);
    }
}

void CityRenderer::buildSidewalksAndParks(const GameCore& core) {
    for (int i = 0; i < core.city.sidewalkCount; ++i) {
        const Sidewalk& sw = core.city.sidewalks[i];
        float cx = sw.x + sw.w * 0.5f, cz = sw.y + sw.h * 0.5f;
        if (!inView(cx, cz, (sw.w > sw.h ? sw.w : sw.h) * 0.55f + 20.0f)) continue;
        uint32_t top = sw.isCobble ? abgr(178, 162, 142) : abgr(132, 138, 146);
        uint32_t side = sw.isCobble ? abgr(122, 108, 92) : abgr(92, 98, 106);
        pushBox(cx, 0.0f, cz, sw.w, 3.2f, sw.h, top, side, shadeABGR(side, 1.08f));
    }
    for (int i = 0; i < core.city.parkCount; ++i) {
        const ParkArea& pk = core.city.parks[i];
        float cx = pk.x + pk.w * 0.5f, cz = pk.y + pk.h * 0.5f;
        if (!inView(cx, cz, (pk.w > pk.h ? pk.w : pk.h) * 0.55f + 20.0f)) continue;
        if (pk.isPlaza) {
            pushFlatQuadT(s_cobble, n_cobble, CAP_COBBLE, cx, 3.4f, cz, pk.w, pk.h, 0.0f,
                          pk.w / 48.0f, pk.h / 48.0f, abgr(218, 206, 188));
        } else {
            pushFlatQuadT(s_grass, n_grass, CAP_GRASS, cx, 3.4f, cz, pk.w, pk.h, 0.0f,
                          pk.w / 56.0f, pk.h / 56.0f, abgr(255, 255, 255));
            // Stone walkways
            pushFlatQuadC(cx, 3.6f, cz, 16.0f, pk.h, 0.0f, abgr(182, 170, 152));
            pushFlatQuadC(cx, 3.6f, cz, pk.w, 16.0f, 0.0f, abgr(182, 170, 152));
            // Trimmed park hedges & flower beds
            pushBox(pk.x + 12.0f, 3.4f, pk.y + 12.0f, 22.0f, 5.5f, 8.0f, abgr(62, 126, 62), abgr(42, 92, 42), abgr(52, 108, 52));
            pushBox(pk.x + pk.w - 14.0f, 3.4f, pk.y + pk.h - 14.0f, 22.0f, 5.5f, 8.0f, abgr(62, 126, 62), abgr(42, 92, 42), abgr(52, 108, 52));
            pushDisc(cx - 28.0f, 3.72f, cz - 24.0f, 10.0f, abgr(244, 114, 182), 6);
            pushDisc(cx + 28.0f, 3.72f, cz + 24.0f, 10.0f, abgr(251, 191, 36), 6);
        }
    }
    for (int i = 0; i < core.city.parkingLotCount; ++i) {
        const Rect& r = core.city.parkingLots[i];
        float cx = r.x + r.w * 0.5f, cz = r.y + r.h * 0.5f;
        if (!inView(cx, cz, (r.w > r.h ? r.w : r.h) * 0.55f + 20.0f)) continue;
        pushFlatQuadT(s_asphalt, n_asphalt, CAP_ASPHALT, cx, 3.4f, cz, r.w, r.h, 0.0f,
                      r.w / 56.0f, r.h / 56.0f, abgr(218, 222, 230));
        // Painted parking bay lines
        for (float px = r.x + 22.0f; px < r.x + r.w - 14.0f; px += 24.0f) {
            pushLine(px, 3.55f, r.y + 8.0f, px, 3.55f, r.y + 34.0f, abgr(236, 240, 244, 155));
        }
    }
}

void CityRenderer::buildSkidsAndCrosswalks(const GameCore& core) {
    for (int i = 0; i < MAX_SKIDS; ++i) {
        const SkidMark& s = core.skids[i];
        if (s.alpha <= 0.02f) continue;
        if (!inView(s.x1, s.y1, 24.0f)) continue;
        pushLine(s.x1, 0.48f, s.y1, s.x2, 0.48f, s.y2, abgr(14, 14, 16, static_cast<uint8_t>(s.alpha * 145)));
    }
    const RoadNetwork& net = core.city.network;
    for (int i = 0; i < net.crosswalkCount; ++i) {
        const Crosswalk& cw = net.crosswalks[i];
        if (!inView(cw.cx, cw.cy, 44.0f)) continue;
        float ang = std::atan2(cw.ny, cw.nx);
        for (int s = 0; s < 5; ++s) {
            float t = (s + 0.5f) / 5.0f - 0.5f;
            float px = cw.cx + cw.nx * (t * cw.width);
            float pz = cw.cy + cw.ny * (t * cw.width);
            pushFlatQuadC(px, 0.42f, pz, 5.2f, 15.0f, ang, abgr(238, 242, 246, 185), true);
        }
        // White stop line just before crosswalk
        float dx = -cw.ny, dz = cw.nx;
        pushFlatQuadC(cw.cx + dx * 12.0f, 0.43f, cw.cy + dz * 12.0f, cw.width * 0.96f, 2.8f, ang, abgr(244, 246, 250, 175), true);
    }
}

void CityRenderer::buildBuildings(const GameCore& core, const LightingPalette& light) {
    bool blinkOn = (static_cast<int>(core.simTime * 2.0f) & 1) != 0;

    for (int i = 0; i < core.city.buildingCount; ++i) {
        const Building& b = core.city.buildings[i];
        float cx = b.x + b.w * 0.5f, cz = b.y + b.h * 0.5f;
        float pad = (b.w > b.h ? b.w : b.h) * 0.6f + 40.0f;
        if (!inView(cx, cz, pad)) continue;

        float h = b.height * 1.15f;
        float ry = 3.2f + h;
        uint32_t frontC = shadeABGR(b.facadeColor, light.lampsOn ? 0.86f : 1.0f);
        uint32_t sideC  = shadeABGR(b.facadeColor, light.lampsOn ? 0.64f : 0.78f);
        uint32_t roofC  = shadeABGR(b.roofColor, light.lampsOn ? 0.78f : 1.0f);

        // Main extruded 3D textured building volume
        pushBox(cx, 3.2f, cz, b.w, h, b.h, roofC, sideC, frontC, true);

        // Lit night/evening window accent strips (up to 4 floors, ultra-fast batched)
        if (light.windowsLitRatio > 0.25f) {
            int floors = static_cast<int>(h / 22.0f);
            if (floors > 4) floors = 4;
            uint32_t winCol = abgr(255, 224, 146, static_cast<uint8_t>(clampf(light.windowsLitRatio * 235.0f, 64.0f, 235.0f)));
            int cols = b.windowCols < 4 ? b.windowCols : 4;
            for (int f = 0; f < floors; ++f) {
                float wy = 12.0f + f * 20.0f;
                for (int c = 0; c < cols; ++c) {
                    if (((b.windowSeed + f * 7 + c * 13) % 100) / 100.0f < light.windowsLitRatio) {
                        float wx = b.x + (c + 0.5f) * (b.w / cols);
                        pushBoxAlphaFront(wx, wy, b.y + b.h + 0.65f, 8.5f, 6.2f, winCol);
                    }
                }
            }
        }

        // District-specific rich 3D architectural silhouettes!
        if (b.style == BS_OLDTOWN) {
            // Sloped pitched terracotta/slate gable roof + striped warm cafe awning
            uint32_t awn = b.signColor ? b.signColor : abgr(188, 72, 54);
            pushGableRoof(cx, ry, cz, b.w, 16.0f, b.h,
                          shadeABGR(b.roofColor, 1.15f), shadeABGR(b.roofColor, 0.78f), sideC);
            pushBox(cx, 12.5f, b.y + b.h + 4.2f, b.w * 0.76f, 2.4f, 8.5f,
                    awn, shadeABGR(awn, 0.78f), awn);
        } else if (b.style == BS_TOWER && (b.district == DIST_BUSINESS || b.district == DIST_DOWNTOWN)) {
            // Stepped skyscraper setback tier + penthouse + antenna spire with aviation beacon
            float tw = b.w * 0.64f, td = b.h * 0.64f, th = h * 0.28f;
            pushBox(cx, ry, cz, tw, th, td, roofC, sideC, frontC, true);
            pushBox(cx, ry + th, cz, tw * 0.50f, 9.0f, td * 0.50f,
                    abgr(164, 174, 186), abgr(112, 122, 134), abgr(132, 142, 154));
            if (b.height > 78.0f) {
                pushBox(cx, ry + th + 9.0f, cz, 2.2f, 34.0f, 2.2f,
                        abgr(212, 220, 228), abgr(140, 148, 158), abgr(170, 178, 188));
                if (blinkOn && light.lampsOn) {
                    pushGlow(cx, ry + th + 43.0f, cz, 14.0f, abgr(255, 52, 52, 220));
                }
            }
        } else if (b.style == BS_CLUB || b.district == DIST_NIGHTLIFE) {
            // Glowing vertical neon sign + marquee overhang
            uint32_t neon = b.signColor ? b.signColor : abgr(236, 72, 153);
            pushBox(cx, 12.0f, b.y + b.h + 3.0f, b.w * 0.86f, 4.2f, 6.2f,
                    neon, shadeABGR(neon, 0.85f), neon);
            pushBox(b.x + b.w + 2.5f, 16.0f, b.y + b.h - 4.0f, 2.8f, h * 0.62f, 6.5f,
                    neon, neon, neon);
            if (light.lampsOn) {
                pushGlow(cx, 4.0f, b.y + b.h + 14.0f, 42.0f, (shadeABGR(neon, 1.0f) & 0x00FFFFFFu) | (95u << 24));
            }
        } else if (b.style == BS_SILO || (b.district == DIST_INDUSTRIAL && (b.windowSeed & 3) == 0)) {
            // Industrial smokestack + cylindrical storage tank
            pushCylinder(cx - b.w * 0.24f, ry, cz - b.h * 0.16f, 6.5f, 34.0f,
                         abgr(72, 76, 84), abgr(158, 92, 68), abgr(118, 66, 48), 8);
            pushCylinder(cx + b.w * 0.22f, ry, cz + b.h * 0.14f, 13.0f, 14.0f,
                         abgr(188, 194, 200), abgr(132, 138, 146), abgr(108, 114, 122), 8);
        } else if (b.style == BS_HOSPITAL) {
            // Bold red cross roof emblem
            pushBox(cx, ry + 0.5f, cz, 22.0f, 2.2f, 6.5f, abgr(239, 68, 68), abgr(185, 28, 28), abgr(220, 38, 38));
            pushBox(cx, ry + 0.5f, cz, 6.5f, 2.2f, 22.0f, abgr(239, 68, 68), abgr(185, 28, 28), abgr(220, 38, 38));
        } else if (b.style == BS_STATION) {
            // Arched glass canopy ridge + clock tower peak
            pushBox(cx, ry, cz, b.w * 0.85f, 9.0f, b.h * 0.42f,
                    abgr(126, 192, 224), abgr(84, 138, 168), abgr(104, 164, 196));
            pushBox(cx - b.w * 0.3f, ry, cz, 14.0f, 28.0f, 14.0f, roofC, sideC, frontC);
            pushPyramid(cx - b.w * 0.3f, ry + 28.0f, cz, 10.5f, 14.0f, abgr(64, 128, 134), abgr(44, 96, 102), 4);
        } else {
            // Rooftop parapet trim + residential water tower on stilts
            pushBox(cx, ry, b.y + b.h - 1.5f, b.w + 2.0f, 3.0f, 3.0f, b.trimColor, shadeABGR(b.trimColor, 0.8f), b.trimColor);
            if (b.district == DIST_RESIDENTIAL && (b.windowSeed % 5 == 0)) {
                pushBox(cx + b.w * 0.22f, ry, cz - b.h * 0.2f, 2.0f, 8.0f, 2.0f, abgr(90, 96, 104), abgr(68, 74, 82), abgr(78, 84, 92));
                pushCylinder(cx + b.w * 0.22f, ry + 8.0f, cz - b.h * 0.2f, 6.2f, 9.0f,
                             abgr(138, 104, 76), abgr(118, 82, 54), abgr(96, 66, 42), 6);
            }
        }

        if (b.hasACUnits) {
            pushBox(cx - b.w * 0.22f, ry, cz - b.h * 0.16f, 12.0f, 6.5f, 10.0f,
                    abgr(175, 182, 190), abgr(120, 128, 136), abgr(145, 152, 160));
        }
        if (b.hasSkylight) {
            pushBox(cx + b.w * 0.10f, ry, cz, b.w * 0.34f, 4.0f, b.h * 0.30f,
                    abgr(116, 196, 236), abgr(70, 130, 165), abgr(90, 160, 195));
        }
        if (b.hasHelipad) {
            pushDisc(cx, ry + 0.5f, cz, 22.0f, abgr(220, 38, 38), 12);
            pushDisc(cx, ry + 0.8f, cz, 16.0f, abgr(96, 104, 114), 12);
            pushBox(cx - 5.0f, ry + 0.9f, cz, 3.0f, 1.0f, 16.0f, abgr(250, 250, 250), abgr(220, 220, 220), abgr(230, 230, 230));
            pushBox(cx + 5.0f, ry + 0.9f, cz, 3.0f, 1.0f, 16.0f, abgr(250, 250, 250), abgr(220, 220, 220), abgr(230, 230, 230));
            pushBox(cx, ry + 0.9f, cz, 10.0f, 1.0f, 3.0f, abgr(250, 250, 250), abgr(220, 220, 220), abgr(230, 230, 230));
        }
    }
}

void CityRenderer::buildProps(const GameCore& core, const LightingPalette& light) {
    for (int i = 0; i < core.city.propCount; ++i) {
        const PropObject& p = core.city.props[i];
        if (!inView(p.x, p.y, 48.0f)) continue;

        if (p.kind == PR_TREE) {
            pushBox(p.x, 3.2f, p.y, 4.5f, 14.0f, 4.5f, abgr(96, 62, 38), abgr(76, 48, 28), abgr(88, 56, 34));
            pushPyramid(p.x, 15.0f, p.y, p.radius * 0.95f, 20.0f, abgr(62, 122, 56), abgr(38, 86, 40), 6);
            pushPyramid(p.x, 26.0f, p.y, p.radius * 0.65f, 16.0f, abgr(84, 146, 68), abgr(52, 104, 48), 6);
        } else if (p.kind == PR_LAMP) {
            pushBox(p.x, 3.2f, p.y, 2.2f, 28.0f, 2.2f, abgr(88, 96, 106), abgr(62, 68, 76), abgr(72, 78, 86));
            uint32_t bulb = light.lampsOn ? abgr(255, 220, 140) : abgr(170, 180, 192);
            pushBox(p.x, 31.2f, p.y, 5.5f, 2.5f, 5.5f, bulb, bulb, bulb);
        } else if (p.kind == PR_FOUNTAIN) {
            pushDisc(p.x, 3.6f, p.y, p.radius, abgr(206, 214, 224), 12);
            pushDisc(p.x, 4.4f, p.y, p.radius - 5.0f, abgr(24, 168, 232), 10);
            pushCylinder(p.x, 4.4f, p.y, 3.2f, 14.0f + std::sin(core.simTime * 5.0f) * 2.5f,
                         abgr(195, 240, 255), abgr(100, 205, 250), abgr(140, 225, 255), 6);
        } else if (p.kind == PR_STATUE) {
            pushBox(p.x, 3.2f, p.y, 18.0f, 8.0f, 18.0f, abgr(162, 170, 180), abgr(118, 124, 134), abgr(138, 144, 154));
            pushBox(p.x, 11.2f, p.y, 7.0f, 20.0f, 7.0f, abgr(192, 168, 122), abgr(138, 118, 82), abgr(164, 142, 98));
        } else if (p.kind == PR_BUS_SHELTER) {
            pushBox(p.x, 3.2f, p.y, 32.0f, 1.5f, 12.0f, abgr(100, 112, 124), abgr(80, 90, 100), abgr(90, 100, 110));
            pushBox(p.x - 13.0f, 4.7f, p.y, 2.0f, 13.0f, 2.0f, abgr(40, 66, 98), abgr(30, 50, 78), abgr(36, 58, 88));
            pushBox(p.x + 13.0f, 4.7f, p.y, 2.0f, 13.0f, 2.0f, abgr(40, 66, 98), abgr(30, 50, 78), abgr(36, 58, 88));
            pushBox(p.x, 17.5f, p.y, 34.0f, 2.8f, 14.0f, abgr(34, 68, 112), abgr(24, 48, 82), abgr(28, 56, 94));
        } else if (p.kind == PR_PUMP) {
            pushBox(p.x, 3.2f, p.y, 8.0f, 10.0f, 5.0f, abgr(251, 191, 36), abgr(180, 110, 10), abgr(245, 158, 11));
        } else if (p.kind == PR_BENCH) {
            pushBox(p.x, 3.2f, p.y, 18.0f, 4.0f, 6.0f, abgr(132, 82, 48), abgr(88, 54, 30), abgr(108, 66, 38));
        } else if (p.kind == PR_UMBRELLA_TABLE) {
            pushBox(p.x, 3.2f, p.y, 4.0f, 10.0f, 4.0f, abgr(200, 190, 176), abgr(140, 130, 118), abgr(160, 150, 136));
            pushPyramid(p.x, 13.0f, p.y, p.radius, 7.0f, p.color, shadeABGR(p.color, 0.78f), 6);
        } else if (p.kind == PR_CRANE) {
            pushBox(p.x, 3.2f, p.y, 10.0f, 84.0f, 10.0f, abgr(217, 119, 6), abgr(160, 82, 4), abgr(195, 102, 5));
            float ang = p.angle + std::sin(core.simTime * 0.25f) * 0.16f;
            float ca = std::cos(ang), sa = std::sin(ang);
            pushBoxYaw(24.0f, 0.0f, 0.0f, p.x, 86.0f, p.y, ca, sa, 108.0f, 5.0f, 5.0f,
                       abgr(245, 158, 11), abgr(180, 100, 6), abgr(217, 119, 6));
        } else if (p.kind == PR_PARKED_CAR) {
            float ca = std::cos(p.angle), sa = std::sin(p.angle);
            pushBoxYaw(0.0f, 2.0f, 0.0f, p.x, 3.4f, p.y, ca, sa, 34.0f, 7.0f, 17.0f,
                       p.color, shadeABGR(p.color, 0.72f), shadeABGR(p.color, 0.85f));
            pushBoxYaw(-2.0f, 9.0f, 0.0f, p.x, 3.4f, p.y, ca, sa, 18.0f, 6.0f, 14.0f,
                       shadeABGR(p.color, 0.95f), abgr(24, 38, 56), abgr(24, 38, 56));
        }
    }
}

void CityRenderer::buildTrafficLights(const GameCore& core) {
    for (int i = 0; i < core.city.network.nodeCount; ++i) {
        const RoadNode& n = core.city.network.nodes[i];
        if (!n.hasTrafficLight) continue;
        if (!inView(n.x, n.y, 60.0f)) continue;

        uint32_t ns = (n.lightPhase == 0) ? abgr(34, 197, 94) : (n.lightPhase == 1) ? abgr(250, 204, 21) : abgr(239, 68, 68);
        uint32_t ew = (n.lightPhase == 2) ? abgr(34, 197, 94) : (n.lightPhase == 3) ? abgr(250, 204, 21) : abgr(239, 68, 68);

        // Cantilever pole + arm extending over lanes
        pushBox(n.x - 42.0f, 3.2f, n.y - 42.0f, 3.0f, 25.0f, 3.0f, abgr(64, 70, 78), abgr(48, 52, 60), abgr(56, 62, 70));
        pushBox(n.x - 30.0f, 26.8f, n.y - 42.0f, 24.0f, 2.0f, 2.0f, abgr(72, 78, 88), abgr(54, 60, 68), abgr(64, 70, 78));
        pushBox(n.x - 24.0f, 24.0f, n.y - 42.0f, 5.5f, 8.0f, 5.5f, ew, ew, ew);

        pushBox(n.x + 42.0f, 3.2f, n.y - 42.0f, 3.0f, 25.0f, 3.0f, abgr(64, 70, 78), abgr(48, 52, 60), abgr(56, 62, 70));
        pushBox(n.x + 42.0f, 26.8f, n.y - 30.0f, 2.0f, 2.0f, 24.0f, abgr(72, 78, 88), abgr(54, 60, 68), abgr(64, 70, 78));
        pushBox(n.x + 42.0f, 24.0f, n.y - 24.0f, 5.5f, 8.0f, 5.5f, ns, ns, ns);

        // Sidewalk corner bollards for grounded street detail
        uint32_t bol = abgr(92, 98, 108);
        pushBox(n.x - 38.0f, 3.2f, n.y + 38.0f, 2.4f, 6.2f, 2.4f, abgr(236, 184, 52), bol, bol);
        pushBox(n.x + 38.0f, 3.2f, n.y + 38.0f, 2.4f, 6.2f, 2.4f, abgr(236, 184, 52), bol, bol);
    }
}

void CityRenderer::buildEventMarkers(const GameCore& core) {
    for (int i = 0; i < MAX_EVENTS; ++i) {
        const CityEvent& ev = core.eventSys.events[i];
        if (!ev.active) continue;
        if (!inView(ev.x, ev.y, 44.0f)) continue;
        if (ev.kind == EV_ROADWORKS) {
            bool bl = (static_cast<int>(core.simTime * 4.0f) & 1) != 0;
            for (int k = -2; k <= 2; ++k) {
                pushPyramid(ev.x + k * 11.0f, 0.4f, ev.y - 8.0f, 3.5f, 8.5f, abgr(249, 115, 22), abgr(194, 65, 12), 4);
            }
            uint32_t bar = bl ? abgr(251, 191, 36) : abgr(146, 64, 14);
            pushBox(ev.x, 4.0f, ev.y + 4.0f, 26.0f, 5.0f, 3.5f, bar, abgr(120, 52, 12), bar);
        } else if (ev.kind == EV_ACCIDENT) {
            float p = std::sin(core.simTime * 6.0f) * 0.5f + 0.5f;
            pushDisc(ev.x, 0.5f, ev.y, 18.0f + p * 8.0f, abgr(239, 68, 68, static_cast<uint8_t>(65 + p * 60)), 10, true);
        }
    }
}

void CityRenderer::buildVehicles(const GameCore& core, const LightingPalette& light) {
    (void)light;
    for (int i = 0; i < core.traffic.count; ++i) {
        const Vehicle& v = core.traffic.vehicles[i];
        if (!v.active) continue;
        if (!inView(v.phys.x, v.phys.y, v.length + 12.0f)) continue;

        float l = v.length, w = v.width;
        float ca = std::cos(v.phys.heading), sa = std::sin(v.phys.heading);
        float vx = v.phys.x, vz = v.phys.y;
        float bodyH = (v.kind == VK_BUS) ? 16.0f : (v.kind == VK_TRUCK || v.kind == VK_FIRE) ? 18.0f : (v.kind == VK_VAN || v.kind == VK_AMBULANCE) ? 13.0f : (v.kind == VK_MOTORCYCLE) ? 7.0f : 8.5f;
        float cabH  = (v.kind == VK_MOTORCYCLE) ? 4.0f : (v.kind == VK_BUS || v.kind == VK_TRUCK) ? 0.0f : 7.0f;

        // Ground contact shadow
        pushFlatQuadC(vx + 2.0f, 0.55f, vz + 2.0f, l + 4.0f, w + 4.0f, v.phys.heading, abgr(6, 10, 16, 112), true);

        // 4 3D Wheels (front wheels rotated by live steering angle)
        if (v.kind != VK_MOTORCYCLE) {
            float wx = l * 0.30f, wz = w * 0.48f;
            float fca = std::cos(v.phys.heading + v.phys.steerAngle);
            float fsa = std::sin(v.phys.heading + v.phys.steerAngle);
            for (int side = -1; side <= 1; side += 2) {
                pushBoxYaw(-wx, 0.0f, side * wz, vx, 0.6f, vz, ca, sa, 7.0f, 4.5f, 3.0f,
                           abgr(24, 26, 30), abgr(18, 20, 24), abgr(22, 24, 28));
                float fwx = vx + wx * ca - (side * wz) * sa;
                float fwz = vz + wx * sa + (side * wz) * ca;
                pushBoxYaw(0.0f, 0.0f, 0.0f, fwx, 0.6f, fwz, fca, fsa, 7.0f, 4.5f, 3.0f,
                           abgr(24, 26, 30), abgr(18, 20, 24), abgr(22, 24, 28));
            }
        }

        // Main chassis
        pushBoxYaw(0.0f, 2.6f, 0.0f, vx, 0.6f, vz, ca, sa, l, bodyH, w,
                   v.color, shadeABGR(v.color, 0.72f), shadeABGR(v.color, 0.88f));

        // Cabin / glasshouse / roof detail
        if (v.kind == VK_BUS) {
            pushBoxYaw(0.0f, 2.6f + bodyH, 0.0f, vx, 0.6f, vz, ca, sa, l * 0.90f, 2.5f, w * 0.88f,
                       v.color2, shadeABGR(v.color2, 0.8f), v.color2);
        } else if (v.kind == VK_TRUCK) {
            pushBoxYaw(l * 0.32f, 2.6f, 0.0f, vx, 0.6f, vz, ca, sa, l * 0.28f, bodyH * 0.92f, w * 0.92f,
                       v.color2, shadeABGR(v.color2, 0.72f), v.color2);
        } else if (v.kind == VK_MOTORCYCLE) {
            pushBoxYaw(0.0f, 2.6f + bodyH, 0.0f, vx, 0.6f, vz, ca, sa, 8.0f, 7.0f, 7.0f,
                       v.color2, v.color2, v.color2);
        } else {
            uint32_t roofC = (v.kind == VK_POLICE) ? v.color2 : v.color;
            pushBoxYaw(-l * 0.04f, 2.6f + bodyH, 0.0f, vx, 0.6f, vz, ca, sa, l * 0.54f, cabH, w * 0.84f,
                       roofC, abgr(34, 56, 82), abgr(24, 38, 56));
            if (v.isPlayerTaxi || v.kind == VK_TAXI) {
                uint32_t sign = (!v.isPlayerTaxi || v.passengerCount == 0) ? abgr(254, 240, 138) : abgr(58, 66, 80);
                pushBoxYaw(0.0f, 2.6f + bodyH + cabH, 0.0f, vx, 0.6f, vz, ca, sa, 6.2f, 3.2f, 10.5f,
                           sign, sign, sign);
            }
            if (v.sirenActive || v.kind == VK_POLICE) {
                bool fl = std::sin(core.simTime * 16.0f + v.sirenPhase) > 0.0f;
                uint32_t lC = fl ? abgr(239, 68, 68) : abgr(59, 130, 246);
                uint32_t rC = fl ? abgr(59, 130, 246) : abgr(239, 68, 68);
                pushBoxYaw(0.0f, 2.6f + bodyH + cabH, -3.5f, vx, 0.6f, vz, ca, sa, 4.0f, 3.0f, 5.5f, lC, lC, lC);
                pushBoxYaw(0.0f, 2.6f + bodyH + cabH,  3.5f, vx, 0.6f, vz, ca, sa, 4.0f, 3.0f, 5.5f, rC, rC, rC);
            }
        }

        // Swinging 3D right door on autonomous taxi
        if (v.doorOpenRight > 0.05f) {
            float hingeX = vx + 4.0f * ca - (w * 0.52f) * sa;
            float hingeZ = vz + 4.0f * sa + (w * 0.52f) * ca;
            float dca = std::cos(v.phys.heading + v.doorOpenRight * 1.05f);
            float dsa = std::sin(v.phys.heading + v.doorOpenRight * 1.05f);
            pushBoxYaw(-6.0f, 0.0f, 0.0f, hingeX, 3.6f, hingeZ, dca, dsa, 12.0f, 7.5f, 2.2f,
                       v.color, shadeABGR(v.color, 0.78f), v.color);
        }

        // Headlights & brake lights
        pushBoxYaw(l * 0.5f + 0.3f, 5.2f, -w * 0.30f, vx, 0.6f, vz, ca, sa, 1.4f, 2.2f, 4.0f,
                   abgr(255, 248, 200), abgr(255, 248, 200), abgr(255, 248, 200));
        pushBoxYaw(l * 0.5f + 0.3f, 5.2f,  w * 0.30f, vx, 0.6f, vz, ca, sa, 1.4f, 2.2f, 4.0f,
                   abgr(255, 248, 200), abgr(255, 248, 200), abgr(255, 248, 200));
        if (v.braking) {
            pushBoxYaw(-l * 0.5f - 0.3f, 5.4f, -w * 0.30f, vx, 0.6f, vz, ca, sa, 1.4f, 2.4f, 4.5f,
                       abgr(255, 42, 42), abgr(255, 42, 42), abgr(255, 42, 42));
            pushBoxYaw(-l * 0.5f - 0.3f, 5.4f,  w * 0.30f, vx, 0.6f, vz, ca, sa, 1.4f, 2.4f, 4.5f,
                       abgr(255, 42, 42), abgr(255, 42, 42), abgr(255, 42, 42));
        }
    }
}

void CityRenderer::buildPedestrians(const GameCore& core) {
    for (int i = 0; i < MAX_PEDS; ++i) {
        const Pedestrian& p = core.pedMgr.peds[i];
        if (!p.active) continue;
        if (!inView(p.x, p.y, 18.0f)) continue;

        float stride = std::sin(p.walkCycle) * 2.2f;
        float ca = std::cos(p.heading), sa = std::sin(p.heading);
        // Legs
        pushBoxYaw( stride, 0.0f, -1.6f, p.x, 3.2f, p.y, ca, sa, 2.2f, 5.5f, 2.0f, abgr(40, 48, 60), abgr(32, 38, 48), abgr(36, 42, 54));
        pushBoxYaw(-stride, 0.0f,  1.6f, p.x, 3.2f, p.y, ca, sa, 2.2f, 5.5f, 2.0f, abgr(40, 48, 60), abgr(32, 38, 48), abgr(36, 42, 54));
        // Torso
        pushBoxYaw(0.0f, 5.5f, 0.0f, p.x, 3.2f, p.y, ca, sa, 3.8f, 6.8f, 5.2f,
                   p.shirtColor, shadeABGR(p.shirtColor, 0.78f), shadeABGR(p.shirtColor, 0.90f));
        // Head
        pushBoxYaw(0.0f, 12.3f, 0.0f, p.x, 3.2f, p.y, ca, sa, 3.4f, 3.6f, 3.4f,
                   p.hairColor, abgr(234, 198, 168), abgr(234, 198, 168));
        // Optional briefcase/bag
        if (p.hasBag) {
            pushBoxYaw(0.0f, 5.0f, 3.8f, p.x, 3.2f, p.y, ca, sa, 3.2f, 3.6f, 1.8f,
                       abgr(92, 60, 36), abgr(66, 42, 24), abgr(80, 52, 30));
        }
        // Umbrella in rain
        if (p.hasUmbrella) {
            pushPyramid(p.x, 19.0f, p.y, 8.2f, 5.0f, p.umbrellaColor, shadeABGR(p.umbrellaColor, 0.75f), 6);
        }
        // Subtle pulsing pickup ring beneath hailing passenger
        if (p.state == PS_HAILING_TAXI) {
            pushDisc(p.x, 3.6f, p.y, 11.0f + std::sin(core.simTime * 5.0f) * 2.0f, abgr(56, 189, 248, 130), 10, true);
        }
    }
}

void CityRenderer::buildGlowsAndParticles(const GameCore& core, const LightingPalette& light) {
    if (light.lampsOn && light.lampIntensity > 0.08f) {
        uint8_t a = static_cast<uint8_t>(light.lampIntensity * (75.0f + core.weather.wetness * 45.0f));
        uint32_t col = abgr(255, 200, 115, a);
        for (int i = 0; i < core.city.propCount; ++i) {
            const PropObject& p = core.city.props[i];
            if (p.kind != PR_LAMP) continue;
            if (!inView(p.x, p.y, 44.0f)) continue;
            pushGlow(p.x, 3.8f, p.y, 44.0f, col);
        }
    }
    if (light.headlightsOn) {
        uint8_t ha = static_cast<uint8_t>(clampf(light.lampIntensity * 95.0f + 28.0f, 32.0f, 125.0f));
        uint32_t hc = abgr(255, 242, 188, ha);
        for (int i = 0; i < core.traffic.count; ++i) {
            const Vehicle& v = core.traffic.vehicles[i];
            if (!v.active || v.lodZone > 1) continue;
            if (!inView(v.phys.x, v.phys.y, 50.0f)) continue;
            float hx = v.phys.x + std::cos(v.phys.heading) * (v.length * 1.15f);
            float hz = v.phys.y + std::sin(v.phys.heading) * (v.length * 1.15f);
            pushGlow(hx, 1.2f, hz, 34.0f, hc);
        }
    }
    for (int i = 0; i < MAX_PARTICLES; ++i) {
        const Particle& pt = core.particles[i];
        if (!pt.active) continue;
        if (!inView(pt.x, pt.y, 24.0f)) continue;
        float y = (pt.kind == 0) ? 14.0f + (pt.maxLife - pt.life) * 20.0f : 6.0f;
        pushGlow(pt.x, y, pt.y, pt.size * 2.2f, pt.color);
    }
}

void CityRenderer::buildRain(const GameCore& core) {
    if (core.weather.rainIntensity <= 0.05f) return;
    int n = static_cast<int>(MAX_RAIN * core.weather.rainIntensity);
    uint32_t col = abgr(212, 232, 252, 128);
    for (int i = 0; i < n; ++i) {
        float rx = camX_ + (core.weather.drops[i].x - 0.5f) * 680.0f;
        float rz = camZ_ + (core.weather.drops[i].y - 0.5f) * 460.0f;
        float ry = std::fmod(i * 19.0f + core.simTime * 290.0f, 180.0f);
        pushLine(rx, 180.0f - ry, rz, rx - 4.0f, 164.0f - ry, rz, col);
    }
}

// ---------- Batched 2D Overlays (NO route dashed line!) ----------

void CityRenderer::buildDialogueBox(const GameCore& core) {
    const DialogueLine& d = core.dialogue.current;
    if (!d.active || !d.text[0]) return;

    float bx = 18.0f, by = SCR_H - 64.0f, bw = SCR_W - 36.0f, bh = 38.0f;
    uint32_t accent = (d.speaker == SPK_DISPATCH) ? abgr(56, 189, 248) :
                      (d.speaker == SPK_TAXI)     ? abgr(245, 179, 26) :
                                                    abgr(110, 231, 183);

    pushUI(bx, by, bw, bh, abgr(8, 12, 20, 214));
    pushUI(bx, by, 4.0f, bh, accent);

    pushTextUTF8(bx + 10.0f, by + 5.0f, 0.85f, accent, d.speakerLabel);
    if (d.isRadio && ((static_cast<int>(core.simTime * 5.0f) & 1) == 0)) {
        pushUI(bx + bw - 16.0f, by + 7.0f, 6.0f, 6.0f, accent);
    }

    // UTF-8 safe word wrap (~64 visible characters per line)
    const char* s = d.text;
    char l1[128], l2[128];
    l1[0] = '\0'; l2[0] = '\0';
    int bytePos = 0, lastSpace = -1, chars = 0;
    while (s[bytePos] && chars < 64) {
        unsigned char c = static_cast<unsigned char>(s[bytePos]);
        int step = (c < 0x80) ? 1 : ((c & 0xE0) == 0xC0 ? 2 : ((c & 0xF0) == 0xE0 ? 3 : 1));
        if (c == ' ') lastSpace = bytePos;
        bytePos += step;
        chars++;
    }
    if (s[bytePos] != '\0' && lastSpace > 12) {
        std::memcpy(l1, s, lastSpace);
        l1[lastSpace] = '\0';
        size_t i = 0;
        const char* src = s + lastSpace + 1;
        while (i + 1 < sizeof(l2) && src[i] != '\0') { l2[i] = src[i]; ++i; }
        l2[i] = '\0';
        pushTextUTF8(bx + 10.0f, by + 16.0f, 0.78f, abgr(242, 244, 248), l1);
        pushTextUTF8(bx + 10.0f, by + 26.0f, 0.78f, abgr(242, 244, 248), l2);
    } else {
        size_t i = 0;
        while (i + 1 < sizeof(l1) && s[i] != '\0') { l1[i] = s[i]; ++i; }
        l1[i] = '\0';
        pushTextUTF8(bx + 10.0f, by + 19.0f, 0.80f, abgr(242, 244, 248), l1);
    }
}

void CityRenderer::buildGarageDrawer(const GameCore& core) {
    float dx = SCR_W - 210.0f, dy = 26.0f, dw = 202.0f, dh = 196.0f;
    pushUI(dx, dy, dw, dh, abgr(10, 15, 24, 236));
    pushTextUTF8(dx + 10.0f, dy + 8.0f, 0.95f, abgr(245, 179, 26), "ГАРАЖ УЛУЧШЕНИЙ");
    for (int i = 0; i < UPG_COUNT; ++i) {
        UpgradeKey k = static_cast<UpgradeKey>(i);
        float ry = dy + 28.0f + i * 19.0f;
        if (i == core.selectedUpgrade) pushUI(dx + 6.0f, ry - 2.0f, dw - 12.0f, 16.0f, abgr(245, 179, 26, 55));
        uint8_t lvl = core.economy.data.upgrades[i];
        uint8_t maxL = core.economy.getMaxLevel(k);
        int cost = core.economy.getUpgradeCost(k);
        char line[48];
        if (lvl >= maxL) std::snprintf(line, sizeof(line), "%s %d/%d MAX", core.economy.getUpgradeName(k), lvl, maxL);
        else std::snprintf(line, sizeof(line), "%s %d/%d $%d", core.economy.getUpgradeName(k), lvl, maxL, cost);
        pushTextUTF8(dx + 10.0f, ry, 0.82f, (i == core.selectedUpgrade) ? abgr(254, 240, 138) : abgr(220, 224, 232), line);
    }
    pushTextUTF8(dx + 10.0f, dy + dh - 14.0f, 0.78f, abgr(156, 163, 175), "UP/DN:SEL X:BUY TR:EXIT");
}

void CityRenderer::buildHUD(const GameCore& core, const LightingPalette& light) {
    if (light.alpha > 0.02f) {
        pushUI(0, 0, SCR_W, SCR_H, abgr(light.r, light.g, light.b, static_cast<uint8_t>(light.alpha * 190.0f)));
    }
    if (core.weather.fogIntensity > 0.03f) {
        pushUI(0, 0, SCR_W, SCR_H, abgr(182, 194, 206, static_cast<uint8_t>(core.weather.fogIntensity * 82.0f)));
    }
    if (core.weather.lightningFlash > 0.02f) {
        pushUI(0, 0, SCR_W, SCR_H, abgr(225, 238, 255, static_cast<uint8_t>(core.weather.lightningFlash * 110.0f)));
    }

    pushUI(0, 0, SCR_W, 20, abgr(7, 10, 16, 168));
    pushUI(0, SCR_H - 22, SCR_W, 22, abgr(7, 10, 16, 172));

    char topL[64], topR[64], bot[72];
    std::snprintf(topL, sizeof(topL), "%02d:%02d %s  %s  %s",
                  core.time.getHour(), core.time.getMinute(), core.time.getDayName(),
                  core.weather.getLabel(), core.city.getDistrictName(core.city.getDistrictAt(core.camera.x, core.camera.y)));
    int kmh = static_cast<int>(core.traffic.getTaxi().phys.speed * 0.34f);
    std::snprintf(topR, sizeof(topR), "$%d %dKMH F:%d%%",
                  core.economy.data.balance, kmh, static_cast<int>(core.traffic.getTaxi().phys.fuel));

    pushTextUTF8(6, 6, 0.86f, abgr(245, 179, 26), topL);
    pushTextUTF8(SCR_W - 142, 6, 0.86f, abgr(240, 240, 240), topR);

    buildDialogueBox(core);

    std::snprintf(bot, sizeof(bot), "%s  CAM:%s  %dFPS  L/R:CAM TR:SHOP",
                  core.dispatch.getMissionLabel(), core.camera.getModeLabel(), core.perf.fps);
    pushTextUTF8(6, SCR_H - 14, 0.82f, abgr(220, 224, 232), bot);

    if (core.garageOpen) buildGarageDrawer(core);
}

// ---------- Single-Pass GE Batch Flush ----------

static void drawChunked3C(int prim, const Vtx3C* buf, int count, int stepMultiple) {
    const int maxChunk = (15000 / stepMultiple) * stepMultiple;
    int off = 0;
    while (off < count) {
        int n = count - off;
        if (n > maxChunk) n = maxChunk;
        sceGumDrawArray(prim, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_3D, n, nullptr, buf + off);
        off += n;
    }
}

static void drawChunked3T(const Vtx3T* buf, int count) {
    const int maxChunk = 15000;
    int off = 0;
    while (off < count) {
        int n = count - off;
        if (n > maxChunk) n = maxChunk;
        sceGumDrawArray(GU_TRIANGLES, GU_TEXTURE_32BITF | GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_3D, n, nullptr, buf + off);
        off += n;
    }
}

void CityRenderer::flushBatches(const LightingPalette& light) {
    (void)light;

    // Flush only populated CPU batch vertex ranges so GE reads coherent RAM
    if (n_asphalt > 0) sceKernelDcacheWritebackRange(s_asphalt, n_asphalt * sizeof(Vtx3T));
    if (n_cobble  > 0) sceKernelDcacheWritebackRange(s_cobble,  n_cobble  * sizeof(Vtx3T));
    if (n_grass   > 0) sceKernelDcacheWritebackRange(s_grass,   n_grass   * sizeof(Vtx3T));
    if (n_facade  > 0) sceKernelDcacheWritebackRange(s_facade,  n_facade  * sizeof(Vtx3T));
    if (n_solid   > 0) sceKernelDcacheWritebackRange(s_solid,   n_solid   * sizeof(Vtx3C));
    if (n_alpha3C > 0) sceKernelDcacheWritebackRange(s_alpha3C, n_alpha3C * sizeof(Vtx3C));
    if (n_glow    > 0) sceKernelDcacheWritebackRange(s_glow,    n_glow    * sizeof(Vtx3T));
    if (n_lines   > 0) sceKernelDcacheWritebackRange(s_lines,   n_lines   * sizeof(Vtx3C));
    if (n_ui      > 0) sceKernelDcacheWritebackRange(s_ui,      n_ui      * sizeof(Vtx2C));
    if (n_font    > 0) sceKernelDcacheWritebackRange(s_font,    n_font    * sizeof(Vtx2T));

    // 1. Opaque untextured 3D world + buildings + vehicles + pedestrians (~1-2 draw calls!)
    if (n_solid > 0) {
        sceGuDisable(GU_TEXTURE_2D);
        drawChunked3C(GU_TRIANGLES, s_solid, n_solid, 3);
    }

    // 2. Textured terrain & facade buckets (1 draw call per VRAM texture!)
    if (n_asphalt > 0) { bindTexture(tex_.asphalt, true); drawChunked3T(s_asphalt, n_asphalt); }
    if (n_cobble  > 0) { bindTexture(tex_.cobble,  true); drawChunked3T(s_cobble,  n_cobble);  }
    if (n_grass   > 0) { bindTexture(tex_.grass,   true); drawChunked3T(s_grass,   n_grass);   }
    if (n_facade  > 0) { bindTexture(tex_.facade,  true); drawChunked3T(s_facade,  n_facade);  }

    // 3. Lines (road markings, skid marks, river ripples, boat wakes, rain)
    if (n_lines > 0) {
        sceGuDisable(GU_TEXTURE_2D);
        drawChunked3C(GU_LINES, s_lines, n_lines, 2);
    }

    // 4. Translucent ground overlays (crosswalks, stop lines, car shadows, lit windows, rings)
    if (n_alpha3C > 0) {
        sceGuDepthMask(GU_TRUE);
        sceGuDisable(GU_TEXTURE_2D);
        drawChunked3C(GU_TRIANGLES, s_alpha3C, n_alpha3C, 3);
    }

    // 5. Translucent glows & particles (depth read-only!)
    if (n_glow > 0) {
        sceGuDepthMask(GU_TRUE);
        bindTexture(tex_.glow, false);
        drawChunked3T(s_glow, n_glow);
    }
    sceGuDepthMask(GU_FALSE);

    // 5. Crisp 2D HUD, Cyrillic subtitles & garage drawer (2 draw calls total!)
    sceGuDisable(GU_DEPTH_TEST);
    if (n_ui > 0) {
        sceGuDisable(GU_TEXTURE_2D);
        sceGuDrawArray(GU_SPRITES, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_2D, n_ui, nullptr, s_ui);
    }
    if (n_font > 0) {
        bindTexture(tex_.font, false, true);
        sceGuDrawArray(GU_SPRITES, GU_TEXTURE_32BITF | GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_2D, n_font, nullptr, s_font);
    }
}

void CityRenderer::render(const GameCore& core) {
    camX_ = core.camera.x;
    camZ_ = core.camera.y;
    zoom_ = core.camera.zoom;

    float camDist = clampf(310.0f / (zoom_ > 0.25f ? zoom_ : 0.25f), 220.0f, 760.0f);
    // Tighter directional frustum culling matching the perspective camera angle
    cullX_      = camDist * 1.15f + 120.0f;
    cullFrontZ_ = camDist * 1.18f + 140.0f;
    cullBackZ_  = camDist * 0.72f + 120.0f;

    float shakeX = (core.camera.shake > 0.1f) ? (std::sin(core.simTime * 57.0f) * core.camera.shake * 1.4f) : 0.0f;
    float shakeZ = (core.camera.shake > 0.1f) ? (std::cos(core.simTime * 63.0f) * core.camera.shake * 1.4f) : 0.0f;

    LightingPalette light = core.time.getLighting(core.weather.cloudiness);

    // Reset all batch counters
    n_asphalt = n_cobble = n_grass = n_facade = 0;
    n_solid = n_alpha3C = n_glow = n_lines = n_ui = n_font = 0;

    buildGroundAndRiver(core, light);
    buildRiverBoats(core, light);
    buildRoadsAndRoundabout(core);
    buildSidewalksAndParks(core);
    buildSkidsAndCrosswalks(core);
    buildBuildings(core, light);
    buildProps(core, light);
    buildTrafficLights(core);
    buildEventMarkers(core);
    buildVehicles(core, light);
    buildPedestrians(core);
    buildGlowsAndParticles(core, light);
    buildRain(core);
    buildHUD(core, light);

    sceGuStart(GU_DIRECT, s_list);
    uint32_t skyCol = light.lampsOn ? abgr(18, 24, 38) : abgr(94, 134, 172);
    sceGuClearColor(skyCol);
    sceGuClearDepth(0);
    sceGuClear(GU_COLOR_BUFFER_BIT | GU_DEPTH_BUFFER_BIT);

    sceGuEnable(GU_DEPTH_TEST);
    sceGuDepthMask(GU_FALSE);
    sceGumMatrixMode(GU_PROJECTION);
    sceGumLoadIdentity();
    sceGumPerspective(48.0f, 16.0f / 9.0f, 20.0f, 2200.0f);

    ScePspFVector3 eye    = {camX_ + shakeX, camDist * 0.82f, camZ_ + camDist * 0.62f + shakeZ};
    ScePspFVector3 center = {camX_ + shakeX, 8.0f, camZ_ + shakeZ};
    ScePspFVector3 up     = {0.0f, 1.0f, 0.0f};

    sceGumMatrixMode(GU_VIEW);
    sceGumLoadIdentity();
    sceGumLookAt(&eye, &center, &up);

    sceGumMatrixMode(GU_MODEL);
    sceGumLoadIdentity();

    flushBatches(light);

    sceGuFinish();
    sceGuSync(0, 0);
    sceDisplayWaitVblankStart();
    sceGuSwapBuffers();
}

} // namespace ac
