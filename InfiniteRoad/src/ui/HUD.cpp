#include "HUD.h"
#include "../core/Math.h"
#include <pspgu.h>
#include <cstdio>

namespace ir {

static uint32_t nextUtf8(const char*& p) {
    uint8_t c = static_cast<uint8_t>(*p);
    if (c == 0) return 0;
    if ((c & 0x80u) == 0) { ++p; return c; }
    if ((c & 0xE0u) == 0xC0u && p[1] != 0) {
        uint32_t cp = ((c & 0x1Fu) << 6) | (static_cast<uint8_t>(p[1]) & 0x3Fu);
        p += 2;
        return cp;
    }
    if ((c & 0xF0u) == 0xE0u && p[1] != 0 && p[2] != 0) {
        uint32_t cp = ((c & 0x0Fu) << 12) |
                      ((static_cast<uint8_t>(p[1]) & 0x3Fu) << 6) |
                      (static_cast<uint8_t>(p[2]) & 0x3Fu);
        p += 3;
        return cp;
    }
    ++p;
    return '?';
}

void HUD::drawText(const TextureManager& tex, float x, float y, float scale,
                   uint32_t color, const char* utf8) const {
    if (!utf8 || !utf8[0]) return;
    sceGuEnable(GU_TEXTURE_2D);
    tex.bind(TEX_FONT);

    struct Vert2D { float u, v; uint32_t c; float x, y, z; };
    Vert2D tmp[6 * 64];
    int n = 0;

    const char* p = utf8;
    float cx = x;
    float adv = 6.5f * scale;
    float gw = 6.0f * scale;
    float gh = 7.5f * scale;

    while (*p && n + 6 <= 6 * 64) {
        uint32_t cp = nextUtf8(p);
        if (cp == ' ') { cx += adv * 0.85f; continue; }
        float u0, v0, u1, v1;
        TextureManager::glyphUV(cp, u0, v0, u1, v1);

        tmp[n++] = {u0, v0, color, cx,      y,      0.0f};
        tmp[n++] = {u1, v0, color, cx + gw, y,      0.0f};
        tmp[n++] = {u1, v1, color, cx + gw, y + gh, 0.0f};
        tmp[n++] = {u0, v0, color, cx,      y,      0.0f};
        tmp[n++] = {u1, v1, color, cx + gw, y + gh, 0.0f};
        tmp[n++] = {u0, v1, color, cx,      y + gh, 0.0f};
        cx += adv;
    }

    if (n > 0) {
        Vert2D* gpu = static_cast<Vert2D*>(sceGuGetMemory(static_cast<int>(n * sizeof(Vert2D))));
        for (int i = 0; i < n; ++i) gpu[i] = tmp[i];
        sceGuDrawArray(GU_TRIANGLES, GU_TEXTURE_32BITF | GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_2D,
                       n, nullptr, gpu);
    }
}

void HUD::render(PSPGU& gu, const TextureManager& tex,
                 const VehicleState& v, float totalTripMeters,
                 float hour, const char* biomeNameRu, const char* weatherNameRu,
                 const char* camModeRu, bool autopilot, const PerfStats& perf,
                 const char* eventBannerRu) const {
    gu.begin2D();

    char buf[96];
    const uint32_t panel = abgr(12, 16, 22, 165);
    const uint32_t accent = abgr(238, 178, 56);
    const uint32_t white = abgr(244, 246, 248);
    const uint32_t muted = abgr(182, 192, 204);

    // Top-left: Biome, Weather, Clock
    gu.drawRect2D(8, 8, 196, 36, panel);
    drawText(tex, 14, 13, 1.0f, white, biomeNameRu ? biomeNameRu : "Трасса");
    int hh = static_cast<int>(hour) % 24;
    int mm = static_cast<int>((hour - static_cast<int>(hour)) * 60.0f) % 60;
    std::snprintf(buf, sizeof(buf), "%02d:%02d  %s", hh, mm, weatherNameRu ? weatherNameRu : "Ясно");
    drawText(tex, 14, 28, 0.9f, muted, buf);

    // Top-right: Trip distance, mode, FPS
    gu.drawRect2D(312, 8, 160, 36, panel);
    std::snprintf(buf, sizeof(buf), "%.1f KM  %d FPS", totalTripMeters * 0.001f, perf.fps);
    drawText(tex, 318, 13, 1.0f, accent, buf);
    std::snprintf(buf, sizeof(buf), "%s  %s", autopilot ? "БОТ" : "РУЧН", camModeRu ? camModeRu : "");
    drawText(tex, 318, 28, 0.85f, white, buf);

    // Event banner (if active near player)
    if (eventBannerRu && eventBannerRu[0]) {
        gu.drawRect2D(130, 50, 220, 20, abgr(168, 52, 32, 190));
        drawText(tex, 142, 56, 0.95f, white, eventBannerRu);
    }

    // Bottom-right: Speedometer + Gear + RPM bar
    gu.drawRect2D(348, 212, 124, 52, panel);
    int kmh = static_cast<int>(std::fabs(v.speed) * 3.6f + 0.5f);
    std::snprintf(buf, sizeof(buf), "%3d", kmh);
    drawText(tex, 356, 220, 2.0f, white, buf);
    drawText(tex, 404, 228, 0.85f, muted, "KM/H");

    std::snprintf(buf, sizeof(buf), "G:%s", (v.gear < 0) ? "R" :
                  (v.gear == 1 ? "1" : v.gear == 2 ? "2" : v.gear == 3 ? "3" :
                   v.gear == 4 ? "4" : v.gear == 5 ? "5" : "6"));
    drawText(tex, 438, 218, 0.95f, accent, buf);

    float rpmBar = clampf(v.rpm, 0.0f, 1.0f) * 108.0f;
    gu.drawRect2D(356, 248, 108, 6, abgr(42, 46, 52, 220));
    uint32_t rpmCol = (v.rpm > 0.82f) ? abgr(236, 68, 52) : abgr(92, 198, 118);
    gu.drawRect2D(356, 248, rpmBar, 6, rpmCol);

    // Bottom-left: Compact controls + damage indicator
    gu.drawRect2D(8, 238, 222, 26, panel);
    std::snprintf(buf, sizeof(buf), "SQ:БОТ TR:КАМ ST:МЕНЮ SL:ВЫХ  DMG:%d%%", static_cast<int>(v.damage));
    drawText(tex, 13, 247, 0.72f, muted, buf);

    gu.end2D();
}

} // namespace ir
