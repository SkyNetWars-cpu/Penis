#include "CityRenderer.h"
#include "MathUtil.h"
#include <pspdisplay.h>
#include <pspgu.h>
#include <pspgum.h>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace ac {

constexpr int SCR_W = 480;
constexpr int SCR_H = 272;
constexpr int BUF_W = 512;

static unsigned int __attribute__((aligned(16))) s_list[262144];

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

void CityRenderer::init() {
    if (initialized_) return;
    tex_.init();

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

void CityRenderer::bindTexture(const ProcTexture& t, bool repeat, bool nearest) {
    sceGuEnable(GU_TEXTURE_2D);
    sceGuTexMode(GU_PSM_8888, 0, 0, 0);
    sceGuTexImage(0, t.w, t.h, t.w, t.pixels);
    sceGuTexWrap(repeat ? GU_REPEAT : GU_CLAMP, repeat ? GU_REPEAT : GU_CLAMP);
    sceGuTexFilter(nearest ? GU_NEAREST : GU_LINEAR, nearest ? GU_NEAREST : GU_LINEAR);
}

void CityRenderer::drawFlatQuad3D(float cx, float y, float cz, float len, float wid, float angleY,
                                  float uScale, float vScale, uint32_t color, bool textured) {
    float c = std::cos(angleY), s = std::sin(angleY);
    float hl = len * 0.5f, hw = wid * 0.5f;
    float lx[4] = {-hl, hl, hl, -hl};
    float lz[4] = {-hw, -hw, hw, hw};
    if (textured) {
        float us[4] = {0.0f, uScale, uScale, 0.0f};
        float vs[4] = {0.0f, 0.0f, vScale, vScale};
        Vtx3T* v = static_cast<Vtx3T*>(sceGuGetMemory(4 * sizeof(Vtx3T)));
        for (int i = 0; i < 4; ++i) {
            v[i] = {us[i], vs[i], color, cx + lx[i] * c - lz[i] * s, y, cz + lx[i] * s + lz[i] * c};
        }
        sceGumDrawArray(GU_TRIANGLE_FAN, GU_TEXTURE_32BITF | GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_3D, 4, nullptr, v);
    } else {
        sceGuDisable(GU_TEXTURE_2D);
        Vtx3C* v = static_cast<Vtx3C*>(sceGuGetMemory(4 * sizeof(Vtx3C)));
        for (int i = 0; i < 4; ++i) {
            v[i] = {color, cx + lx[i] * c - lz[i] * s, y, cz + lx[i] * s + lz[i] * c};
        }
        sceGumDrawArray(GU_TRIANGLE_FAN, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_3D, 4, nullptr, v);
    }
}

void CityRenderer::drawBox3D(float cx, float y0, float cz, float sx, float sy, float sz,
                             uint32_t colTop, uint32_t colSide, uint32_t colFront, bool texSides) {
    float hx = sx * 0.5f, hz = sz * 0.5f;
    float x0 = cx - hx, x1 = cx + hx;
    float z0 = cz - hz, z1 = cz + hz;
    float y1 = y0 + sy;

    if (texSides) {
        float uW = sx / 64.0f;
        float uD = sz / 64.0f;
        float vH = sy / 64.0f;
        bindTexture(tex_.facade, true);
        Vtx3T* v = static_cast<Vtx3T*>(sceGuGetMemory(24 * sizeof(Vtx3T)));
        // Front (+Z)
        v[0]={0,vH,colFront,x0,y0,z1}; v[1]={uW,vH,colFront,x1,y0,z1}; v[2]={uW,0,colFront,x1,y1,z1};
        v[3]={0,vH,colFront,x0,y0,z1}; v[4]={uW,0,colFront,x1,y1,z1};  v[5]={0,0,colFront,x0,y1,z1};
        // Back (-Z)
        v[6]={0,vH,colSide,x1,y0,z0};  v[7]={uW,vH,colSide,x0,y0,z0};  v[8]={uW,0,colSide,x0,y1,z0};
        v[9]={0,vH,colSide,x1,y0,z0};  v[10]={uW,0,colSide,x0,y1,z0};  v[11]={0,0,colSide,x1,y1,z0};
        // Right (+X)
        v[12]={0,vH,colSide,x1,y0,z1}; v[13]={uD,vH,colSide,x1,y0,z0}; v[14]={uD,0,colSide,x1,y1,z0};
        v[15]={0,vH,colSide,x1,y0,z1}; v[16]={uD,0,colSide,x1,y1,z0};  v[17]={0,0,colSide,x1,y1,z1};
        // Left (-X)
        v[18]={0,vH,colSide,x0,y0,z0}; v[19]={uD,vH,colSide,x0,y0,z1}; v[20]={uD,0,colSide,x0,y1,z1};
        v[21]={0,vH,colSide,x0,y0,z0}; v[22]={uD,0,colSide,x0,y1,z1};  v[23]={0,0,colSide,x0,y1,z0};
        sceGumDrawArray(GU_TRIANGLES, GU_TEXTURE_32BITF | GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_3D, 24, nullptr, v);

        sceGuDisable(GU_TEXTURE_2D);
        Vtx3C* r = static_cast<Vtx3C*>(sceGuGetMemory(6 * sizeof(Vtx3C)));
        r[0]={colTop,x0,y1,z1}; r[1]={colTop,x1,y1,z1}; r[2]={colTop,x1,y1,z0};
        r[3]={colTop,x0,y1,z1}; r[4]={colTop,x1,y1,z0}; r[5]={colTop,x0,y1,z0};
        sceGumDrawArray(GU_TRIANGLES, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_3D, 6, nullptr, r);
    } else {
        sceGuDisable(GU_TEXTURE_2D);
        Vtx3C* v = static_cast<Vtx3C*>(sceGuGetMemory(30 * sizeof(Vtx3C)));
        // Top (+Y)
        v[0]={colTop,x0,y1,z1}; v[1]={colTop,x1,y1,z1}; v[2]={colTop,x1,y1,z0};
        v[3]={colTop,x0,y1,z1}; v[4]={colTop,x1,y1,z0}; v[5]={colTop,x0,y1,z0};
        // Front (+Z)
        v[6]={colFront,x0,y0,z1}; v[7]={colFront,x1,y0,z1}; v[8]={colFront,x1,y1,z1};
        v[9]={colFront,x0,y0,z1}; v[10]={colFront,x1,y1,z1}; v[11]={colFront,x0,y1,z1};
        // Back (-Z)
        v[12]={colSide,x1,y0,z0}; v[13]={colSide,x0,y0,z0}; v[14]={colSide,x0,y1,z0};
        v[15]={colSide,x1,y0,z0}; v[16]={colSide,x0,y1,z0}; v[17]={colSide,x1,y1,z0};
        // Right (+X)
        v[18]={colSide,x1,y0,z1}; v[19]={colSide,x1,y0,z0}; v[20]={colSide,x1,y1,z0};
        v[21]={colSide,x1,y0,z1}; v[22]={colSide,x1,y1,z0}; v[23]={colSide,x1,y1,z1};
        // Left (-X)
        v[24]={colSide,x0,y0,z0}; v[25]={colSide,x0,y0,z1}; v[26]={colSide,x0,y1,z1};
        v[27]={colSide,x0,y0,z0}; v[28]={colSide,x0,y1,z1}; v[29]={colSide,x0,y1,z0};
        sceGumDrawArray(GU_TRIANGLES, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_3D, 30, nullptr, v);
    }
}

void CityRenderer::drawDisc3D(float cx, float y, float cz, float r, uint32_t color, int segs) {
    sceGuDisable(GU_TEXTURE_2D);
    Vtx3C* v = static_cast<Vtx3C*>(sceGuGetMemory((segs + 2) * sizeof(Vtx3C)));
    v[0] = {color, cx, y, cz};
    for (int i = 0; i <= segs; ++i) {
        float a = static_cast<float>(i) * (TWO_PI_F / static_cast<float>(segs));
        v[i + 1] = {color, cx + std::cos(a) * r, y, cz + std::sin(a) * r};
    }
    sceGumDrawArray(GU_TRIANGLE_FAN, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_3D, segs + 2, nullptr, v);
}

void CityRenderer::drawGlow3D(float cx, float y, float cz, float r, uint32_t color) {
    Vtx3T* v = static_cast<Vtx3T*>(sceGuGetMemory(4 * sizeof(Vtx3T)));
    v[0] = {0.0f, 0.0f, color, cx - r, y, cz - r};
    v[1] = {1.0f, 0.0f, color, cx + r, y, cz - r};
    v[2] = {1.0f, 1.0f, color, cx + r, y, cz + r};
    v[3] = {0.0f, 1.0f, color, cx - r, y, cz + r};
    sceGumDrawArray(GU_TRIANGLE_FAN, GU_TEXTURE_32BITF | GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_3D, 4, nullptr, v);
}

void CityRenderer::drawPyramid3D(float cx, float y0, float cz, float r, float h, uint32_t colLight, uint32_t colDark) {
    sceGuDisable(GU_TEXTURE_2D);
    const int segs = 6;
    Vtx3C* v = static_cast<Vtx3C*>(sceGuGetMemory(segs * 3 * sizeof(Vtx3C)));
    for (int i = 0; i < segs; ++i) {
        float a0 = i * (TWO_PI_F / segs);
        float a1 = (i + 1) * (TWO_PI_F / segs);
        uint32_t c = (i & 1) ? colDark : colLight;
        v[i * 3 + 0] = {shadeABGR(c, 1.12f), cx, y0 + h, cz};
        v[i * 3 + 1] = {c, cx + std::cos(a0) * r, y0, cz + std::sin(a0) * r};
        v[i * 3 + 2] = {c, cx + std::cos(a1) * r, y0, cz + std::sin(a1) * r};
    }
    sceGumDrawArray(GU_TRIANGLES, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_3D, segs * 3, nullptr, v);
}

void CityRenderer::drawLine3D(float x1, float y1, float z1, float x2, float y2, float z2, uint32_t color) {
    sceGuDisable(GU_TEXTURE_2D);
    Vtx3C* v = static_cast<Vtx3C*>(sceGuGetMemory(2 * sizeof(Vtx3C)));
    v[0] = {color, x1, y1, z1};
    v[1] = {color, x2, y2, z2};
    sceGumDrawArray(GU_LINES, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_3D, 2, nullptr, v);
}

void CityRenderer::drawQuad2D(float x, float y, float w, float h, uint32_t color) {
    sceGuDisable(GU_TEXTURE_2D);
    Vtx2C* v = static_cast<Vtx2C*>(sceGuGetMemory(2 * sizeof(Vtx2C)));
    v[0] = {color, x, y, 0.0f};
    v[1] = {color, x + w, y + h, 0.0f};
    sceGuDrawArray(GU_SPRITES, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_2D, 2, nullptr, v);
}

void CityRenderer::drawTexQuad2D(float x, float y, float w, float h, float u0, float v0, float u1, float v1, uint32_t color) {
    Vtx2T* v = static_cast<Vtx2T*>(sceGuGetMemory(2 * sizeof(Vtx2T)));
    v[0] = {u0, v0, color, x, y, 0.0f};
    v[1] = {u1, v1, color, x + w, y + h, 0.0f};
    sceGuDrawArray(GU_SPRITES, GU_TEXTURE_32BITF | GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_2D, 2, nullptr, v);
}

void CityRenderer::drawTextUTF8(float x, float y, float scale, uint32_t color, const char* text) {
    if (!text || !text[0]) return;
    bindTexture(tex_.font, false, true);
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
        drawTexQuad2D(cx, cy, sz, sz, u0, v0, u0 + 8.0f, v0 + 8.0f, color);
        cx += adv;
    }
}

void CityRenderer::drawGroundAndRiver3D(const GameCore& core, const LightingPalette& light) {
    // Base city ground slab
    drawFlatQuad3D(WORLD_W * 0.5f, -0.8f, WORLD_H * 0.5f, WORLD_W + 600.0f, WORLD_H + 600.0f, 0.0f, 1, 1, abgr(36, 44, 54), false);

    // River channel recessed below banks
    float rw = RIVER_X1 - RIVER_X0;
    float rx = (RIVER_X0 + RIVER_X1) * 0.5f;
    if (std::fabs(rx - camX_) < 950.0f) {
        drawBox3D(RIVER_X0 - 8.0f, -12.0f, WORLD_H * 0.5f, 16.0f, 12.2f, WORLD_H, abgr(120, 126, 134), abgr(82, 88, 96), abgr(94, 100, 108));
        drawBox3D(RIVER_X1 + 8.0f, -12.0f, WORLD_H * 0.5f, 16.0f, 12.2f, WORLD_H, abgr(120, 126, 134), abgr(82, 88, 96), abgr(94, 100, 108));
        drawFlatQuad3D(rx, -9.5f, WORLD_H * 0.5f, rw, WORLD_H, 0.0f, 1, 1, abgr(24, 66, 92), false);

        uint32_t rip = light.lampsOn ? abgr(255, 200, 125, 110) : abgr(195, 232, 250, 95);
        for (int i = 0; i < 20; ++i) {
            float rz = std::fmod(i * 120.0f + core.simTime * 28.0f, WORLD_H);
            if (std::fabs(rz - camZ_) > 700.0f) continue;
            float rxOff = std::sin(i * 1.9f + core.simTime * 0.8f) * 28.0f;
            drawLine3D(rx + rxOff - 22.0f, -9.0f, rz, rx + rxOff + 22.0f, -9.0f, rz, rip);
        }
    }

    // 3D Bridges with concrete deck, parapets & piers
    for (int i = 0; i < 3; ++i) {
        const Bridge& b = core.city.bridges[i];
        float bx = (b.x0 + b.x1) * 0.5f;
        float bw = b.x1 - b.x0;
        if (distf(bx, b.y, camX_, camZ_) > 850.0f) continue;
        drawBox3D(bx, -2.0f, b.y, bw, 3.0f, b.width + 8.0f, abgr(156, 164, 174), abgr(92, 98, 106), abgr(112, 118, 126));
        // Concrete parapet railings
        drawBox3D(bx, 1.0f, b.y - b.width * 0.5f - 2.0f, bw, 7.5f, 4.0f, abgr(182, 188, 196), abgr(120, 126, 134), abgr(140, 146, 154));
        drawBox3D(bx, 1.0f, b.y + b.width * 0.5f + 2.0f, bw, 7.5f, 4.0f, abgr(182, 188, 196), abgr(120, 126, 134), abgr(140, 146, 154));
        // Bridge piers in river
        drawBox3D(bx - 42.0f, -12.0f, b.y, 16.0f, 10.0f, b.width - 10.0f, abgr(90, 96, 104), abgr(66, 72, 80), abgr(74, 80, 88));
        drawBox3D(bx + 42.0f, -12.0f, b.y, 16.0f, 10.0f, b.width - 10.0f, abgr(90, 96, 104), abgr(66, 72, 80), abgr(74, 80, 88));
        bindTexture(tex_.asphalt, true);
        drawFlatQuad3D(bx, 1.15f, b.y, bw, b.width, 0.0f, bw / 64.0f, b.width / 64.0f, abgr(255, 255, 255), true);
    }
}

void CityRenderer::drawRoadsAndRoundabout3D(const GameCore& core) {
    const RoadNetwork& net = core.city.network;
    // Pass 1: Textured asphalt / cobblestone road surface
    int lastSurf = -1;
    for (int i = 0; i < net.edgeCount; ++i) {
        const RoadEdge& e = net.edges[i];
        if (e.isRoundabout || e.isBridge) continue;
        if (e.from > e.to && !e.oneWay) continue;
        float mx = (e.cx1 + e.cx2) * 0.5f;
        float mz = (e.cy1 + e.cy2) * 0.5f;
        if (distf(mx, mz, camX_, camZ_) > 880.0f) continue;

        int surf = (e.surface == SURF_COBBLE) ? 1 : 0;
        if (surf != lastSurf) {
            bindTexture(surf ? tex_.cobble : tex_.asphalt, true);
            lastSurf = surf;
        }
        float len = e.length + e.roadWidth * 0.58f;
        uint32_t tint = surf ? abgr(234, 220, 200) : abgr(255, 255, 255);
        drawFlatQuad3D(mx, 0.2f, mz, len, e.roadWidth, e.heading, len / 64.0f, e.roadWidth / 64.0f, tint, true);
    }

    // Pass 2: Center dividers
    for (int i = 0; i < net.edgeCount; ++i) {
        const RoadEdge& e = net.edges[i];
        if (e.isRoundabout || e.oneWay || e.surface == SURF_COBBLE || e.from > e.to) continue;
        float mx = (e.cx1 + e.cx2) * 0.5f, mz = (e.cy1 + e.cy2) * 0.5f;
        if (distf(mx, mz, camX_, camZ_) > 820.0f) continue;
        drawLine3D(e.cx1, 0.45f, e.cy1, e.cx2, 0.45f, e.cy2, abgr(240, 206, 120, 150));
    }

    // 3D Roundabout island + tiered central fountain
    if (distf(RB_CX, RB_CY, camX_, camZ_) < 880.0f) {
        drawDisc3D(RB_CX, 0.25f, RB_CY, RB_R + RB_W * 0.52f, abgr(58, 63, 72), 24);
        drawDisc3D(RB_CX, 3.2f, RB_CY, RB_R - RB_W * 0.48f, abgr(156, 164, 174), 20);
        drawDisc3D(RB_CX, 3.6f, RB_CY, RB_R - RB_W * 0.56f, abgr(62, 102, 58), 18);
        drawBox3D(RB_CX, 3.6f, RB_CY, 56.0f, 6.0f, 56.0f, abgr(206, 214, 224), abgr(142, 150, 160), abgr(162, 170, 180));
        drawDisc3D(RB_CX, 9.8f, RB_CY, 22.0f, abgr(56, 189, 248), 14);
        float jetH = 14.0f + std::sin(core.simTime * 6.0f) * 3.0f;
        drawBox3D(RB_CX, 9.8f, RB_CY, 6.0f, jetH, 6.0f, abgr(195, 240, 255), abgr(90, 200, 250), abgr(120, 220, 255));
    }
}

void CityRenderer::drawSidewalksAndParks3D(const GameCore& core) {
    for (int i = 0; i < core.city.sidewalkCount; ++i) {
        const Sidewalk& sw = core.city.sidewalks[i];
        float cx = sw.x + sw.w * 0.5f, cz = sw.y + sw.h * 0.5f;
        if (distf(cx, cz, camX_, camZ_) > 880.0f) continue;
        uint32_t top = sw.isCobble ? abgr(178, 162, 142) : abgr(132, 138, 146);
        uint32_t side = sw.isCobble ? abgr(122, 108, 92) : abgr(92, 98, 106);
        drawBox3D(cx, 0.0f, cz, sw.w, 3.2f, sw.h, top, side, shadeABGR(side, 1.08f));
    }
    for (int i = 0; i < core.city.parkCount; ++i) {
        const ParkArea& pk = core.city.parks[i];
        float cx = pk.x + pk.w * 0.5f, cz = pk.y + pk.h * 0.5f;
        if (distf(cx, cz, camX_, camZ_) > 850.0f) continue;
        if (pk.isPlaza) {
            bindTexture(tex_.cobble, true);
            drawFlatQuad3D(cx, 3.4f, cz, pk.w, pk.h, 0.0f, pk.w / 48.0f, pk.h / 48.0f, abgr(218, 206, 188), true);
        } else {
            bindTexture(tex_.grass, true);
            drawFlatQuad3D(cx, 3.4f, cz, pk.w, pk.h, 0.0f, pk.w / 56.0f, pk.h / 56.0f, abgr(255, 255, 255), true);
            drawFlatQuad3D(cx, 3.6f, cz, 16.0f, pk.h, 0.0f, 1, 1, abgr(182, 170, 152), false);
            drawFlatQuad3D(cx, 3.6f, cz, pk.w, 16.0f, 0.0f, 1, 1, abgr(182, 170, 152), false);
        }
    }
    for (int i = 0; i < core.city.parkingLotCount; ++i) {
        const Rect& r = core.city.parkingLots[i];
        float cx = r.x + r.w * 0.5f, cz = r.y + r.h * 0.5f;
        if (distf(cx, cz, camX_, camZ_) > 850.0f) continue;
        bindTexture(tex_.asphalt, true);
        drawFlatQuad3D(cx, 3.4f, cz, r.w, r.h, 0.0f, r.w / 56.0f, r.h / 56.0f, abgr(220, 224, 232), true);
    }
}

void CityRenderer::drawSkidsAndCrosswalks3D(const GameCore& core) {
    for (int i = 0; i < MAX_SKIDS; ++i) {
        const SkidMark& s = core.skids[i];
        if (s.alpha <= 0.02f) continue;
        if (distf(s.x1, s.y1, camX_, camZ_) > 620.0f) continue;
        drawLine3D(s.x1, 0.48f, s.y1, s.x2, 0.48f, s.y2, abgr(14, 14, 16, static_cast<uint8_t>(s.alpha * 140)));
    }
    const RoadNetwork& net = core.city.network;
    for (int i = 0; i < net.crosswalkCount; ++i) {
        const Crosswalk& cw = net.crosswalks[i];
        if (distf(cw.cx, cw.cy, camX_, camZ_) > 720.0f) continue;
        float ang = std::atan2(cw.ny, cw.nx);
        for (int s = 0; s < 5; ++s) {
            float t = (s + 0.5f) / 5.0f - 0.5f;
            float px = cw.cx + cw.nx * (t * cw.width);
            float pz = cw.cy + cw.ny * (t * cw.width);
            drawFlatQuad3D(px, 0.42f, pz, 5.2f, 15.0f, ang, 1, 1, abgr(236, 240, 244, 175), false);
        }
    }
}

void CityRenderer::drawBuildings3D(const GameCore& core, const LightingPalette& light) {
    for (int i = 0; i < core.city.buildingCount; ++i) {
        const Building& b = core.city.buildings[i];
        float cx = b.x + b.w * 0.5f, cz = b.y + b.h * 0.5f;
        if (distf(cx, cz, camX_, camZ_) > 880.0f) continue;

        float h = b.height * 1.15f;
        uint32_t frontC = shadeABGR(b.facadeColor, light.lampsOn ? 0.85f : 1.0f);
        uint32_t sideC  = shadeABGR(b.facadeColor, light.lampsOn ? 0.65f : 0.78f);
        uint32_t roofC  = shadeABGR(b.roofColor, light.lampsOn ? 0.78f : 1.0f);

        // Main extruded 3D textured building volume
        drawBox3D(cx, 3.2f, cz, b.w, h, b.h, roofC, sideC, frontC, true);

        // Lit night/evening window accent strips along front facade
        if (light.windowsLitRatio > 0.25f) {
            int floors = static_cast<int>(h / 20.0f);
            if (floors > 5) floors = 5;
            uint32_t winCol = abgr(255, 224, 146, static_cast<uint8_t>(clampf(light.windowsLitRatio * 230.0f, 60.0f, 230.0f)));
            for (int f = 0; f < floors; ++f) {
                float wy = 12.0f + f * 18.0f;
                for (int c = 0; c < b.windowCols && c < 4; ++c) {
                    if (((b.windowSeed + f * 7 + c * 13) % 100) / 100.0f < light.windowsLitRatio) {
                        float wx = b.x + (c + 0.5f) * (b.w / (b.windowCols < 4 ? b.windowCols : 4));
                        drawBox3D(wx, wy, b.y + b.h + 0.4f, 8.0f, 6.0f, 1.0f, winCol, winCol, winCol, false);
                    }
                }
            }
        }

        // Raised 3D roof parapet & mechanical details
        float ry = 3.2f + h;
        drawBox3D(cx, ry, cz, b.w + 2.0f, 3.0f, 3.0f, b.trimColor, shadeABGR(b.trimColor, 0.8f), b.trimColor);
        if (b.hasACUnits) {
            drawBox3D(cx - b.w * 0.2f, ry, cz - b.h * 0.15f, 12.0f, 6.5f, 10.0f, abgr(175, 182, 190), abgr(120, 128, 136), abgr(145, 152, 160));
        }
        if (b.hasSkylight) {
            drawBox3D(cx + b.w * 0.1f, ry, cz, b.w * 0.36f, 4.0f, b.h * 0.32f, abgr(110, 190, 230), abgr(70, 130, 165), abgr(90, 160, 195));
        }
        if (b.hasHelipad) {
            drawDisc3D(cx, ry + 0.4f, cz, 22.0f, abgr(220, 38, 38), 14);
            drawDisc3D(cx, ry + 0.7f, cz, 16.0f, abgr(96, 104, 114), 14);
            drawBox3D(cx - 5.0f, ry + 0.8f, cz, 3.0f, 1.0f, 16.0f, abgr(250, 250, 250), abgr(220, 220, 220), abgr(230, 230, 230));
            drawBox3D(cx + 5.0f, ry + 0.8f, cz, 3.0f, 1.0f, 16.0f, abgr(250, 250, 250), abgr(220, 220, 220), abgr(230, 230, 230));
            drawBox3D(cx, ry + 0.8f, cz, 10.0f, 1.0f, 3.0f, abgr(250, 250, 250), abgr(220, 220, 220), abgr(230, 230, 230));
        }
    }
}

void CityRenderer::drawProps3D(const GameCore& core, const LightingPalette& light) {
    for (int i = 0; i < core.city.propCount; ++i) {
        const PropObject& p = core.city.props[i];
        if (distf(p.x, p.y, camX_, camZ_) > 780.0f) continue;

        if (p.kind == PR_TREE) {
            // 3D tree trunk + two-tier emerald crown pyramid
            drawBox3D(p.x, 3.2f, p.y, 4.5f, 14.0f, 4.5f, abgr(96, 62, 38), abgr(76, 48, 28), abgr(88, 56, 34));
            drawPyramid3D(p.x, 15.0f, p.y, p.radius * 0.95f, 20.0f, abgr(62, 118, 56), abgr(40, 86, 42));
            drawPyramid3D(p.x, 26.0f, p.y, p.radius * 0.65f, 16.0f, abgr(82, 142, 68), abgr(52, 102, 48));
        } else if (p.kind == PR_LAMP) {
            drawBox3D(p.x, 3.2f, p.y, 2.2f, 28.0f, 2.2f, abgr(88, 96, 106), abgr(62, 68, 76), abgr(72, 78, 86));
            uint32_t bulb = light.lampsOn ? abgr(255, 220, 140) : abgr(170, 180, 192);
            drawBox3D(p.x, 31.2f, p.y, 5.5f, 2.5f, 5.5f, bulb, bulb, bulb);
        } else if (p.kind == PR_FOUNTAIN) {
            drawDisc3D(p.x, 3.6f, p.y, p.radius, abgr(206, 214, 224), 14);
            drawDisc3D(p.x, 4.4f, p.y, p.radius - 5.0f, abgr(24, 168, 232), 12);
            drawBox3D(p.x, 4.4f, p.y, 6.0f, 14.0f + std::sin(core.simTime * 5.0f) * 2.5f, 6.0f, abgr(195, 240, 255), abgr(100, 205, 250), abgr(140, 225, 255));
        } else if (p.kind == PR_STATUE) {
            drawBox3D(p.x, 3.2f, p.y, 18.0f, 8.0f, 18.0f, abgr(162, 170, 180), abgr(118, 124, 134), abgr(138, 144, 154));
            drawBox3D(p.x, 11.2f, p.y, 7.0f, 20.0f, 7.0f, abgr(192, 168, 122), abgr(138, 118, 82), abgr(164, 142, 98));
        } else if (p.kind == PR_BUS_SHELTER) {
            drawBox3D(p.x, 3.2f, p.y, 32.0f, 1.5f, 12.0f, abgr(100, 112, 124), abgr(80, 90, 100), abgr(90, 100, 110));
            drawBox3D(p.x - 13.0f, 4.7f, p.y, 2.0f, 13.0f, 2.0f, abgr(40, 66, 98), abgr(30, 50, 78), abgr(36, 58, 88));
            drawBox3D(p.x + 13.0f, 4.7f, p.y, 2.0f, 13.0f, 2.0f, abgr(40, 66, 98), abgr(30, 50, 78), abgr(36, 58, 88));
            drawBox3D(p.x, 17.5f, p.y, 34.0f, 2.8f, 14.0f, abgr(34, 68, 112), abgr(24, 48, 82), abgr(28, 56, 94));
        } else if (p.kind == PR_PUMP) {
            drawBox3D(p.x, 3.2f, p.y, 8.0f, 10.0f, 5.0f, abgr(251, 191, 36), abgr(180, 110, 10), abgr(245, 158, 11));
        } else if (p.kind == PR_BENCH) {
            drawBox3D(p.x, 3.2f, p.y, 18.0f, 4.0f, 6.0f, abgr(132, 82, 48), abgr(88, 54, 30), abgr(108, 66, 38));
        } else if (p.kind == PR_UMBRELLA_TABLE) {
            drawBox3D(p.x, 3.2f, p.y, 4.0f, 10.0f, 4.0f, abgr(200, 190, 176), abgr(140, 130, 118), abgr(160, 150, 136));
            drawPyramid3D(p.x, 13.0f, p.y, p.radius, 7.0f, p.color, shadeABGR(p.color, 0.78f));
        } else if (p.kind == PR_CRANE) {
            drawBox3D(p.x, 3.2f, p.y, 10.0f, 84.0f, 10.0f, abgr(217, 119, 6), abgr(160, 82, 4), abgr(195, 102, 5));
            sceGumPushMatrix();
            ScePspFVector3 tr = {p.x, 86.0f, p.y};
            sceGumTranslate(&tr);
            sceGumRotateY(-(p.angle + std::sin(core.simTime * 0.25f) * 0.16f));
            drawBox3D(24.0f, 0.0f, 0.0f, 108.0f, 5.0f, 5.0f, abgr(245, 158, 11), abgr(180, 100, 6), abgr(217, 119, 6));
            sceGumPopMatrix();
        } else if (p.kind == PR_PARKED_CAR) {
            sceGumPushMatrix();
            ScePspFVector3 tr = {p.x, 3.4f, p.y};
            sceGumTranslate(&tr);
            sceGumRotateY(-p.angle);
            drawBox3D(0, 2.0f, 0, 34.0f, 7.0f, 17.0f, p.color, shadeABGR(p.color, 0.72f), shadeABGR(p.color, 0.85f));
            drawBox3D(-2.0f, 9.0f, 0, 18.0f, 6.0f, 14.0f, shadeABGR(p.color, 0.95f), abgr(24, 38, 56), abgr(24, 38, 56));
            sceGumPopMatrix();
        }
    }
}

void CityRenderer::drawTrafficLights3D(const GameCore& core, const LightingPalette& light) {
    (void)light;
    for (int i = 0; i < core.city.network.nodeCount; ++i) {
        const RoadNode& n = core.city.network.nodes[i];
        if (!n.hasTrafficLight) continue;
        if (distf(n.x, n.y, camX_, camZ_) > 720.0f) continue;

        uint32_t ns = (n.lightPhase == 0) ? abgr(34, 197, 94) : (n.lightPhase == 1) ? abgr(250, 204, 21) : abgr(239, 68, 68);
        uint32_t ew = (n.lightPhase == 2) ? abgr(34, 197, 94) : (n.lightPhase == 3) ? abgr(250, 204, 21) : abgr(239, 68, 68);

        drawBox3D(n.x - 42.0f, 3.2f, n.y - 42.0f, 3.0f, 24.0f, 3.0f, abgr(64, 70, 78), abgr(48, 52, 60), abgr(56, 62, 70));
        drawBox3D(n.x - 42.0f, 26.0f, n.y - 42.0f, 6.0f, 8.0f, 6.0f, ew, ew, ew);

        drawBox3D(n.x + 42.0f, 3.2f, n.y - 42.0f, 3.0f, 24.0f, 3.0f, abgr(64, 70, 78), abgr(48, 52, 60), abgr(56, 62, 70));
        drawBox3D(n.x + 42.0f, 26.0f, n.y - 42.0f, 6.0f, 8.0f, 6.0f, ns, ns, ns);
    }
}

void CityRenderer::drawEventMarkers3D(const GameCore& core) {
    for (int i = 0; i < MAX_EVENTS; ++i) {
        const CityEvent& ev = core.eventSys.events[i];
        if (!ev.active) continue;
        if (distf(ev.x, ev.y, camX_, camZ_) > 780.0f) continue;
        if (ev.kind == EV_ROADWORKS) {
            bool bl = (static_cast<int>(core.simTime * 4.0f) & 1) != 0;
            for (int k = -2; k <= 2; ++k) {
                drawPyramid3D(ev.x + k * 11.0f, 0.4f, ev.y - 8.0f, 3.5f, 8.5f, abgr(249, 115, 22), abgr(194, 65, 12));
            }
            drawBox3D(ev.x, 4.0f, ev.y + 4.0f, 26.0f, 5.0f, 3.5f, bl ? abgr(251, 191, 36) : abgr(146, 64, 14), abgr(120, 52, 12), bl ? abgr(251, 191, 36) : abgr(146, 64, 14));
        } else if (ev.kind == EV_ACCIDENT) {
            float p = std::sin(core.simTime * 6.0f) * 0.5f + 0.5f;
            drawDisc3D(ev.x, 0.5f, ev.y, 18.0f + p * 8.0f, abgr(239, 68, 68, static_cast<uint8_t>(65 + p * 60)), 14);
        }
    }
}

void CityRenderer::drawVehicles3D(const GameCore& core, const LightingPalette& light) {
    (void)light;
    for (int i = 0; i < core.traffic.count; ++i) {
        const Vehicle& v = core.traffic.vehicles[i];
        if (!v.active) continue;
        if (distf(v.phys.x, v.phys.y, camX_, camZ_) > 820.0f) continue;

        float l = v.length, w = v.width;
        float bodyH = (v.kind == VK_BUS) ? 16.0f : (v.kind == VK_TRUCK || v.kind == VK_FIRE) ? 18.0f : (v.kind == VK_VAN || v.kind == VK_AMBULANCE) ? 13.0f : (v.kind == VK_MOTORCYCLE) ? 7.0f : 8.5f;
        float cabH  = (v.kind == VK_MOTORCYCLE) ? 4.0f : (v.kind == VK_BUS || v.kind == VK_TRUCK) ? 0.0f : 7.0f;

        sceGumPushMatrix();
        ScePspFVector3 tr = {v.phys.x, 0.6f, v.phys.y};
        sceGumTranslate(&tr);
        sceGumRotateY(-v.phys.heading);

        // Contact shadow
        drawFlatQuad3D(2.0f, 0.1f, 2.0f, l + 4.0f, w + 4.0f, 0.0f, 1, 1, abgr(6, 10, 16, 110), false);

        // Subtle physical suspension pitch & roll
        sceGumRotateZ(v.phys.pitch * 0.06f);
        sceGumRotateX(v.phys.roll * 0.07f);

        // 4 3D Wheels
        if (v.kind != VK_MOTORCYCLE) {
            float wx = l * 0.30f, wz = w * 0.48f;
            for (int side = -1; side <= 1; side += 2) {
                drawBox3D(-wx, 0.0f, side * wz, 7.0f, 4.5f, 3.0f, abgr(24, 26, 30), abgr(18, 20, 24), abgr(22, 24, 28));
                sceGumPushMatrix();
                ScePspFVector3 wt = {wx, 0.0f, side * wz};
                sceGumTranslate(&wt);
                sceGumRotateY(-v.phys.steerAngle);
                drawBox3D(0.0f, 0.0f, 0.0f, 7.0f, 4.5f, 3.0f, abgr(24, 26, 30), abgr(18, 20, 24), abgr(22, 24, 28));
                sceGumPopMatrix();
            }
        }

        // Main chassis
        drawBox3D(0.0f, 2.6f, 0.0f, l, bodyH, w, v.color, shadeABGR(v.color, 0.72f), shadeABGR(v.color, 0.88f));

        // Cabin / glasshouse / roof detail
        if (v.kind == VK_BUS) {
            drawBox3D(0.0f, 2.6f + bodyH, 0.0f, l * 0.90f, 2.5f, w * 0.88f, v.color2, shadeABGR(v.color2, 0.8f), v.color2);
        } else if (v.kind == VK_TRUCK) {
            drawBox3D(l * 0.32f, 2.6f, 0.0f, l * 0.28f, bodyH * 0.92f, w * 0.92f, v.color2, shadeABGR(v.color2, 0.72f), v.color2);
        } else if (v.kind == VK_MOTORCYCLE) {
            drawBox3D(0.0f, 2.6f + bodyH, 0.0f, 8.0f, 7.0f, 7.0f, v.color2, v.color2, v.color2);
        } else {
            uint32_t roofC = (v.kind == VK_POLICE) ? v.color2 : v.color;
            drawBox3D(-l * 0.04f, 2.6f + bodyH, 0.0f, l * 0.54f, cabH, w * 0.84f, roofC, abgr(24, 38, 56), abgr(24, 38, 56));
            if (v.isPlayerTaxi || v.kind == VK_TAXI) {
                uint32_t sign = (!v.isPlayerTaxi || v.passengerCount == 0) ? abgr(254, 240, 138) : abgr(58, 66, 80);
                drawBox3D(0.0f, 2.6f + bodyH + cabH, 0.0f, 6.0f, 3.2f, 10.0f, sign, sign, sign);
            }
            if (v.sirenActive || v.kind == VK_POLICE) {
                bool fl = std::sin(core.simTime * 16.0f + v.sirenPhase) > 0.0f;
                uint32_t lC = fl ? abgr(239, 68, 68) : abgr(59, 130, 246);
                uint32_t rC = fl ? abgr(59, 130, 246) : abgr(239, 68, 68);
                drawBox3D(0.0f, 2.6f + bodyH + cabH, -3.5f, 4.0f, 3.0f, 5.5f, lC, lC, lC);
                drawBox3D(0.0f, 2.6f + bodyH + cabH,  3.5f, 4.0f, 3.0f, 5.5f, rC, rC, rC);
            }
        }

        // Swinging 3D right door on autonomous taxi
        if (v.doorOpenRight > 0.05f) {
            sceGumPushMatrix();
            ScePspFVector3 dp = {4.0f, 3.0f, w * 0.52f};
            sceGumTranslate(&dp);
            sceGumRotateY(-v.doorOpenRight * 1.05f);
            drawBox3D(-6.0f, 0.0f, 0.0f, 12.0f, 7.5f, 2.2f, v.color, shadeABGR(v.color, 0.78f), v.color);
            sceGumPopMatrix();
        }

        // Headlights / Brake lights
        drawBox3D(l * 0.5f + 0.3f, 5.2f, -w * 0.30f, 1.4f, 2.2f, 4.0f, abgr(255, 248, 200), abgr(255, 248, 200), abgr(255, 248, 200));
        drawBox3D(l * 0.5f + 0.3f, 5.2f,  w * 0.30f, 1.4f, 2.2f, 4.0f, abgr(255, 248, 200), abgr(255, 248, 200), abgr(255, 248, 200));
        if (v.braking) {
            drawBox3D(-l * 0.5f - 0.3f, 5.4f, -w * 0.30f, 1.4f, 2.4f, 4.5f, abgr(255, 42, 42), abgr(255, 42, 42), abgr(255, 42, 42));
            drawBox3D(-l * 0.5f - 0.3f, 5.4f,  w * 0.30f, 1.4f, 2.4f, 4.5f, abgr(255, 42, 42), abgr(255, 42, 42), abgr(255, 42, 42));
        }

        sceGumPopMatrix();
    }
}

void CityRenderer::drawPedestrians3D(const GameCore& core) {
    for (int i = 0; i < MAX_PEDS; ++i) {
        const Pedestrian& p = core.pedMgr.peds[i];
        if (!p.active) continue;
        if (distf(p.x, p.y, camX_, camZ_) > 640.0f) continue;

        float stride = std::sin(p.walkCycle) * 2.2f;
        sceGumPushMatrix();
        ScePspFVector3 tr = {p.x, 3.2f, p.y};
        sceGumTranslate(&tr);
        sceGumRotateY(-p.heading);

        // Legs
        drawBox3D(stride, 0.0f, -1.6f, 2.2f, 5.5f, 2.0f, abgr(40, 48, 60), abgr(32, 38, 48), abgr(36, 42, 54));
        drawBox3D(-stride, 0.0f, 1.6f, 2.2f, 5.5f, 2.0f, abgr(40, 48, 60), abgr(32, 38, 48), abgr(36, 42, 54));
        // Torso
        drawBox3D(0.0f, 5.5f, 0.0f, 3.8f, 6.8f, 5.2f, p.shirtColor, shadeABGR(p.shirtColor, 0.78f), shadeABGR(p.shirtColor, 0.90f));
        // Head
        drawBox3D(0.0f, 12.3f, 0.0f, 3.4f, 3.6f, 3.4f, p.hairColor, abgr(234, 198, 168), abgr(234, 198, 168));
        // Umbrella in rain
        if (p.hasUmbrella) {
            drawPyramid3D(0.0f, 15.8f, 0.0f, 8.2f, 5.0f, p.umbrellaColor, shadeABGR(p.umbrellaColor, 0.75f));
        }
        sceGumPopMatrix();

        if (p.state == PS_HAILING_TAXI) {
            drawDisc3D(p.x, 3.6f, p.y, 11.0f + std::sin(core.simTime * 5.0f) * 2.0f, abgr(56, 189, 248, 120), 12);
        }
    }
}

void CityRenderer::drawGlowsAndParticles3D(const GameCore& core, const LightingPalette& light) {
    sceGuDepthMask(GU_TRUE); // read-only depth for clean translucent additive/alpha glows
    bindTexture(tex_.glow, false);

    if (light.lampsOn && light.lampIntensity > 0.08f) {
        uint8_t a = static_cast<uint8_t>(light.lampIntensity * (75.0f + core.weather.wetness * 45.0f));
        uint32_t col = abgr(255, 200, 115, a);
        for (int i = 0; i < core.city.propCount; ++i) {
            const PropObject& p = core.city.props[i];
            if (p.kind != PR_LAMP) continue;
            if (distf(p.x, p.y, camX_, camZ_) > 680.0f) continue;
            drawGlow3D(p.x, 3.8f, p.y, 44.0f, col);
        }
    }
    if (light.headlightsOn) {
        uint8_t ha = static_cast<uint8_t>(clampf(light.lampIntensity * 95.0f + 26.0f, 30.0f, 125.0f));
        uint32_t hc = abgr(255, 242, 188, ha);
        for (int i = 0; i < core.traffic.count; ++i) {
            const Vehicle& v = core.traffic.vehicles[i];
            if (!v.active || v.lodZone > 1) continue;
            if (distf(v.phys.x, v.phys.y, camX_, camZ_) > 640.0f) continue;
            float hx = v.phys.x + std::cos(v.phys.heading) * (v.length * 1.15f);
            float hz = v.phys.y + std::sin(v.phys.heading) * (v.length * 1.15f);
            drawGlow3D(hx, 1.2f, hz, 34.0f, hc);
        }
    }
    for (int i = 0; i < MAX_PARTICLES; ++i) {
        const Particle& pt = core.particles[i];
        if (!pt.active) continue;
        if (distf(pt.x, pt.y, camX_, camZ_) > 640.0f) continue;
        float y = (pt.kind == 0) ? 14.0f + (pt.maxLife - pt.life) * 20.0f : 6.0f;
        drawGlow3D(pt.x, y, pt.y, pt.size * 2.2f, pt.color);
    }

    sceGuDepthMask(GU_FALSE);
}

void CityRenderer::drawRain3D(const GameCore& core) {
    if (core.weather.rainIntensity <= 0.05f) return;
    int n = static_cast<int>(MAX_RAIN * core.weather.rainIntensity);
    uint32_t col = abgr(212, 232, 252, 125);
    for (int i = 0; i < n; ++i) {
        float rx = camX_ + (core.weather.drops[i].x - 0.5f) * 680.0f;
        float rz = camZ_ + (core.weather.drops[i].y - 0.5f) * 460.0f;
        float ry = std::fmod(i * 19.0f + core.simTime * 290.0f, 180.0f);
        drawLine3D(rx, 180.0f - ry, rz, rx - 4.0f, 164.0f - ry, rz, col);
    }
}

void CityRenderer::drawDialogueBox(const GameCore& core) {
    const DialogueLine& d = core.dialogue.current;
    if (!d.active || !d.text[0]) return;

    float bx = 18.0f, by = SCR_H - 64.0f, bw = SCR_W - 36.0f, bh = 38.0f;
    uint32_t accent = (d.speaker == SPK_DISPATCH) ? abgr(56, 189, 248) :
                      (d.speaker == SPK_TAXI)     ? abgr(245, 179, 26) :
                                                    abgr(110, 231, 183);

    drawQuad2D(bx, by, bw, bh, abgr(8, 12, 20, 212));
    drawQuad2D(bx, by, 4.0f, bh, accent);

    // Speaker header + animated radio dot
    drawTextUTF8(bx + 10.0f, by + 5.0f, 0.85f, accent, d.speakerLabel);
    if (d.isRadio && ((static_cast<int>(core.simTime * 5.0f) & 1) == 0)) {
        drawQuad2D(bx + bw - 16.0f, by + 7.0f, 6.0f, 6.0f, accent);
    }

    // UTF-8 safe word wrap (~66 visible characters per line)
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
        std::strncpy(l2, s + lastSpace + 1, sizeof(l2) - 1);
        l2[sizeof(l2) - 1] = '\0';
        drawTextUTF8(bx + 10.0f, by + 16.0f, 0.78f, abgr(242, 244, 248), l1);
        drawTextUTF8(bx + 10.0f, by + 26.0f, 0.78f, abgr(242, 244, 248), l2);
    } else {
        std::strncpy(l1, s, sizeof(l1) - 1);
        l1[sizeof(l1) - 1] = '\0';
        drawTextUTF8(bx + 10.0f, by + 19.0f, 0.80f, abgr(242, 244, 248), l1);
    }
}

void CityRenderer::drawGarageDrawer(const GameCore& core) {
    float dx = SCR_W - 210.0f, dy = 26.0f, dw = 202.0f, dh = 196.0f;
    drawQuad2D(dx, dy, dw, dh, abgr(10, 15, 24, 236));
    drawTextUTF8(dx + 10.0f, dy + 8.0f, 0.95f, abgr(245, 179, 26), "ГАРАЖ УЛУЧШЕНИЙ");
    for (int i = 0; i < UPG_COUNT; ++i) {
        UpgradeKey k = static_cast<UpgradeKey>(i);
        float ry = dy + 28.0f + i * 19.0f;
        if (i == core.selectedUpgrade) drawQuad2D(dx + 6.0f, ry - 2.0f, dw - 12.0f, 16.0f, abgr(245, 179, 26, 55));
        uint8_t lvl = core.economy.data.upgrades[i];
        uint8_t maxL = core.economy.getMaxLevel(k);
        int cost = core.economy.getUpgradeCost(k);
        char line[48];
        if (lvl >= maxL) std::snprintf(line, sizeof(line), "%s %d/%d MAX", core.economy.getUpgradeName(k), lvl, maxL);
        else std::snprintf(line, sizeof(line), "%s %d/%d $%d", core.economy.getUpgradeName(k), lvl, maxL, cost);
        drawTextUTF8(dx + 10.0f, ry, 0.82f, (i == core.selectedUpgrade) ? abgr(254, 240, 138) : abgr(220, 224, 232), line);
    }
    drawTextUTF8(dx + 10.0f, dy + dh - 14.0f, 0.78f, abgr(156, 163, 175), "UP/DN:SEL X:BUY TR:EXIT");
}

void CityRenderer::drawHUD(const GameCore& core, const LightingPalette& light) {
    // Subtle atmospheric screen tint + lightning flash
    if (light.alpha > 0.02f) {
        drawQuad2D(0, 0, SCR_W, SCR_H, abgr(light.r, light.g, light.b, static_cast<uint8_t>(light.alpha * 195.0f)));
    }
    if (core.weather.fogIntensity > 0.03f) {
        drawQuad2D(0, 0, SCR_W, SCR_H, abgr(182, 194, 206, static_cast<uint8_t>(core.weather.fogIntensity * 85.0f)));
    }
    if (core.weather.lightningFlash > 0.02f) {
        drawQuad2D(0, 0, SCR_W, SCR_H, abgr(225, 238, 255, static_cast<uint8_t>(core.weather.lightningFlash * 110.0f)));
    }

    drawQuad2D(0, 0, SCR_W, 20, abgr(7, 10, 16, 168));
    drawQuad2D(0, SCR_H - 22, SCR_W, 22, abgr(7, 10, 16, 172));

    char topL[64], topR[64], bot[72];
    std::snprintf(topL, sizeof(topL), "%02d:%02d %s  %s  %s",
                  core.time.getHour(), core.time.getMinute(), core.time.getDayName(),
                  core.weather.getLabel(), core.city.getDistrictName(core.city.getDistrictAt(core.camera.x, core.camera.y)));
    int kmh = static_cast<int>(core.traffic.getTaxi().phys.speed * 0.34f);
    std::snprintf(topR, sizeof(topR), "$%d %dKMH F:%d%%",
                  core.economy.data.balance, kmh, static_cast<int>(core.traffic.getTaxi().phys.fuel));

    drawTextUTF8(6, 6, 0.86f, abgr(245, 179, 26), topL);
    drawTextUTF8(SCR_W - 142, 6, 0.86f, abgr(240, 240, 240), topR);

    drawDialogueBox(core);

    std::snprintf(bot, sizeof(bot), "%s  CAM:%s  %dFPS  L/R:CAM TR:SHOP",
                  core.dispatch.getMissionLabel(), core.camera.getModeLabel(), core.perf.fps);
    drawTextUTF8(6, SCR_H - 14, 0.82f, abgr(220, 224, 232), bot);

    if (core.garageOpen) drawGarageDrawer(core);
}

void CityRenderer::render(const GameCore& core) {
    camX_ = core.camera.x;
    camZ_ = core.camera.y;
    zoom_ = core.camera.zoom;

    float shakeX = (core.camera.shake > 0.1f) ? (std::sin(core.simTime * 57.0f) * core.camera.shake * 1.4f) : 0.0f;
    float shakeZ = (core.camera.shake > 0.1f) ? (std::cos(core.simTime * 63.0f) * core.camera.shake * 1.4f) : 0.0f;

    LightingPalette light = core.time.getLighting(core.weather.cloudiness);

    sceGuStart(GU_DIRECT, s_list);
    uint32_t skyCol = light.lampsOn ? abgr(18, 24, 38) : abgr(94, 134, 172);
    sceGuClearColor(skyCol);
    sceGuClearDepth(0);
    sceGuClear(GU_COLOR_BUFFER_BIT | GU_DEPTH_BUFFER_BIT);

    // True hardware 3D observer perspective camera via PSP GUM
    sceGuEnable(GU_DEPTH_TEST);
    sceGuDepthMask(GU_FALSE);
    sceGumMatrixMode(GU_PROJECTION);
    sceGumLoadIdentity();
    sceGumPerspective(48.0f, 16.0f / 9.0f, 20.0f, 2200.0f);

    float camDist = clampf(310.0f / (zoom_ > 0.25f ? zoom_ : 0.25f), 220.0f, 760.0f);
    ScePspFVector3 eye = {camX_ + shakeX, camDist * 0.82f, camZ_ + camDist * 0.62f + shakeZ};
    ScePspFVector3 center = {camX_ + shakeX, 8.0f, camZ_ + shakeZ};
    ScePspFVector3 up = {0.0f, 1.0f, 0.0f};

    sceGumMatrixMode(GU_VIEW);
    sceGumLoadIdentity();
    sceGumLookAt(&eye, &center, &up);

    sceGumMatrixMode(GU_MODEL);
    sceGumLoadIdentity();

    drawGroundAndRiver3D(core, light);
    drawRoadsAndRoundabout3D(core);
    drawSidewalksAndParks3D(core);
    drawSkidsAndCrosswalks3D(core);
    drawBuildings3D(core, light);
    drawProps3D(core, light);
    drawTrafficLights3D(core, light);
    drawEventMarkers3D(core);
    drawVehicles3D(core, light);
    drawPedestrians3D(core);
    drawGlowsAndParticles3D(core, light);
    drawRain3D(core);

    // Crisp 2D HUD, Cyrillic Dialogue Box & Garage Drawer (NO route line!)
    sceGuDisable(GU_DEPTH_TEST);
    drawHUD(core, light);

    sceGuFinish();
    sceGuSync(0, 0);
    sceDisplayWaitVblankStart();
    sceGuSwapBuffers();
}

} // namespace ac
