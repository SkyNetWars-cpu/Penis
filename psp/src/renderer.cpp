#include "renderer.h"
#include <pspdisplay.h>
#include <pspgu.h>
#include <pspdebug.h>
#include <cmath>
#include <cstdio>

namespace ac {

constexpr int SCR_WIDTH = 480;
constexpr int SCR_HEIGHT = 272;
constexpr int BUF_WIDTH = 512;

static unsigned int __attribute__((aligned(16))) displayList[262144];

struct Vertex2D {
    uint32_t color;
    float x, y, z;
};

static inline uint32_t abgr(uint8_t r, uint8_t g, uint8_t b, uint8_t a = 255) {
    return (static_cast<uint32_t>(a) << 24) |
           (static_cast<uint32_t>(b) << 16) |
           (static_cast<uint32_t>(g) << 8) |
           static_cast<uint32_t>(r);
}

void PspRenderer::init() {
    if (initialized_) return;
    sceGuInit();
    sceGuStart(GU_DIRECT, displayList);

    sceGuDrawBuffer(GU_PSM_8888, reinterpret_cast<void*>(0), BUF_WIDTH);
    sceGuDispBuffer(SCR_WIDTH, SCR_HEIGHT, reinterpret_cast<void*>(BUF_WIDTH * SCR_HEIGHT * 4), BUF_WIDTH);
    sceGuDepthBuffer(reinterpret_cast<void*>(BUF_WIDTH * SCR_HEIGHT * 8), BUF_WIDTH);

    sceGuOffset(2048 - (SCR_WIDTH / 2), 2048 - (SCR_HEIGHT / 2));
    sceGuViewport(2048, 2048, SCR_WIDTH, SCR_HEIGHT);
    sceGuDepthRange(65535, 0);
    sceGuScissor(0, 0, SCR_WIDTH, SCR_HEIGHT);
    sceGuEnable(GU_SCISSOR_TEST);
    sceGuDisable(GU_DEPTH_TEST);
    sceGuDisable(GU_TEXTURE_2D);
    sceGuEnable(GU_BLEND);
    sceGuBlendFunc(GU_ADD, GU_SRC_ALPHA, GU_ONE_MINUS_SRC_ALPHA, 0, 0);
    sceGuShadeModel(GU_SMOOTH);

    sceGuFinish();
    sceGuSync(0, 0);
    sceDisplayWaitVblankStart();
    sceGuDisplay(GU_TRUE);

    pspDebugScreenInit();
    initialized_ = true;
}

void PspRenderer::shutdown() {
    if (!initialized_) return;
    sceGuTerm();
    initialized_ = false;
}

void PspRenderer::drawQuad(float x, float y, float w, float h, uint32_t color) {
    Vertex2D* v = static_cast<Vertex2D*>(sceGuGetMemory(2 * sizeof(Vertex2D)));
    v[0].color = color;
    v[0].x = x;
    v[0].y = y;
    v[0].z = 0.0f;
    v[1].color = color;
    v[1].x = x + w;
    v[1].y = y + h;
    v[1].z = 0.0f;
    sceGuDrawArray(GU_SPRITES, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_2D, 2, nullptr, v);
}

void PspRenderer::drawRotatedQuad(float cx, float cy, float len, float wid, float angle, uint32_t color) {
    float c = std::cos(angle);
    float s = std::sin(angle);
    float hl = len * 0.5f;
    float hw = wid * 0.5f;

    float lx[4] = {-hl, hl, hl, -hl};
    float ly[4] = {-hw, -hw, hw, hw};

    Vertex2D* v = static_cast<Vertex2D*>(sceGuGetMemory(4 * sizeof(Vertex2D)));
    for (int i = 0; i < 4; ++i) {
        v[i].color = color;
        v[i].x = cx + lx[i] * c - ly[i] * s;
        v[i].y = cy + lx[i] * s + ly[i] * c;
        v[i].z = 0.0f;
    }
    sceGuDrawArray(GU_TRIANGLE_FAN, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_2D, 4, nullptr, v);
}

void PspRenderer::drawLine(float x1, float y1, float x2, float y2, uint32_t color) {
    Vertex2D* v = static_cast<Vertex2D*>(sceGuGetMemory(2 * sizeof(Vertex2D)));
    v[0].color = color; v[0].x = x1; v[0].y = y1; v[0].z = 0.0f;
    v[1].color = color; v[1].x = x2; v[1].y = y2; v[1].z = 0.0f;
    sceGuDrawArray(GU_LINES, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_2D, 2, nullptr, v);
}

void PspRenderer::drawCircle(float cx, float cy, float r, uint32_t color, int segs) {
    Vertex2D* v = static_cast<Vertex2D*>(sceGuGetMemory((segs + 2) * sizeof(Vertex2D)));
    v[0].color = color;
    v[0].x = cx;
    v[0].y = cy;
    v[0].z = 0.0f;
    for (int i = 0; i <= segs; ++i) {
        float a = static_cast<float>(i) * (6.2831853f / static_cast<float>(segs));
        v[i + 1].color = color;
        v[i + 1].x = cx + std::cos(a) * r;
        v[i + 1].y = cy + std::sin(a) * r;
        v[i + 1].z = 0.0f;
    }
    sceGuDrawArray(GU_TRIANGLE_FAN, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_2D, segs + 2, nullptr, v);
}

void PspRenderer::drawRiverAndBridges(const Simulation& sim) {
    float rx0 = sx(RIVER_X0);
    float rx1 = sx(RIVER_X1);
    if (rx1 >= -20 && rx0 <= SCR_WIDTH + 20) {
        drawQuad(rx0 - 6, 0, (rx1 - rx0) + 12, SCR_HEIGHT, abgr(90, 96, 104));
        drawQuad(rx0, 0, rx1 - rx0, SCR_HEIGHT, abgr(34, 78, 104));
        // Shimmer ripples
        uint32_t ripCol = sim.getLampIntensity() > 0.2f ? abgr(255, 198, 120, 60) : abgr(200, 232, 248, 55);
        for (int i = 0; i < 14; ++i) {
            float y = std::fmod(i * 22.0f + sim.simTime * 18.0f, static_cast<float>(SCR_HEIGHT));
            float x = rx0 + 10.0f + std::sin(i * 1.4f + sim.simTime * 0.8f) * 14.0f;
            drawLine(x, y, x + 20.0f, y, ripCol);
        }
    }

    for (int i = 0; i < 3; ++i) {
        const Bridge& b = sim.city.bridges[i];
        float bx = sx(b.x0);
        float bw = (b.x1 - b.x0) * zoom_;
        float by = sy(b.y - b.width * 0.5f);
        float bh = b.width * zoom_;
        drawQuad(bx, by - 3, bw, bh + 6, abgr(152, 162, 174));
        drawQuad(bx, by, bw, bh, abgr(58, 64, 72));
    }
}

void PspRenderer::drawRoads(const Simulation& sim) {
    uint32_t asphalt = abgr(52, 57, 66);
    uint32_t cobble = abgr(96, 84, 74);
    uint32_t dash = abgr(240, 206, 120, 140);

    for (int i = 0; i < sim.city.edgeCount; ++i) {
        const RoadEdge& e = sim.city.edges[i];
        if (e.isRoundabout) continue;
        float mx = sx((e.cx1 + e.cx2) * 0.5f);
        float my = sy((e.cy1 + e.cy2) * 0.5f);
        float len = e.length * zoom_;
        float wid = e.roadWidth * zoom_;
        if (mx + len < -40 || mx - len > SCR_WIDTH + 40) continue;
        if (my + len < -40 || my - len > SCR_HEIGHT + 40) continue;

        uint32_t col = (e.surface == SURF_COBBLE) ? cobble : asphalt;
        drawRotatedQuad(mx, my, len + wid * 0.5f, wid, e.heading, col);
        if (!e.oneWay) {
            drawLine(sx(e.cx1), sy(e.cy1), sx(e.cx2), sy(e.cy2), dash);
        }
        if (e.blockedUntil > sim.simTime) {
            drawCircle(mx, my, 10.0f * zoom_, abgr(239, 68, 68, 170), 10);
        }
    }

    // Roundabout ring + fountain island
    float rcx = sx(RB_CX);
    float rcy = sy(RB_CY);
    if (rcx > -140 && rcx < SCR_WIDTH + 140 && rcy > -140 && rcy < SCR_HEIGHT + 140) {
        drawCircle(rcx, rcy, (RB_R + RB_W * 0.5f) * zoom_, asphalt, 20);
        drawCircle(rcx, rcy, (RB_R - RB_W * 0.5f) * zoom_, abgr(66, 98, 60), 18);
        drawCircle(rcx, rcy, 34.0f * zoom_, abgr(203, 213, 225), 14);
        drawCircle(rcx, rcy, 27.0f * zoom_, abgr(56, 189, 248), 14);
    }

    // Active taxi GPS route preview
    const Vehicle& tx = sim.getTaxi();
    if (tx.routeLen > 0) {
        uint32_t gCol = (sim.taxiState == TS_TO_DROPOFF) ? abgr(245, 179, 26, 190) : abgr(56, 189, 248, 190);
        float px = sx(tx.x), py = sy(tx.y);
        for (int i = tx.routeIdx; i < tx.routeLen; ++i) {
            const RoadEdge& e = sim.city.edges[tx.route[i]];
            float nx = sx(e.bx), ny = sy(e.by);
            drawLine(px, py, nx, ny, gCol);
            px = nx; py = ny;
        }
    }
}

void PspRenderer::drawBuildings(const Simulation& sim) {
    float pScale = 0.0007f;
    for (int i = 0; i < sim.city.buildingCount; ++i) {
        const Building& b = sim.city.buildings[i];
        float x = sx(b.x);
        float y = sy(b.y);
        float w = b.w * zoom_;
        float h = b.h * zoom_;
        if (x + w < -30 || x > SCR_WIDTH + 30 || y + h < -30 || y > SCR_HEIGHT + 30) continue;

        // Cast ground shadow
        drawQuad(x + 4, y + 5, w, h, abgr(10, 14, 22, 100));

        // 2.5D parallax roof extrusion
        float bcx = b.x + b.w * 0.5f;
        float bcy = b.y + b.h * 0.5f;
        float ox = (bcx - sim.camX) * b.height * pScale * zoom_;
        float oy = (bcy - sim.camY) * b.height * pScale * zoom_ - b.height * 0.12f * zoom_;
        if (ox > 14) ox = 14;
        if (ox < -14) ox = -14;
        if (oy > 14) oy = 14;
        if (oy < -14) oy = -14;

        drawQuad(x, y, w, h, b.facadeColor);
        drawQuad(x + ox, y + oy, w, h, b.roofColor);
        if (b.hasHelipad) {
            drawCircle(x + ox + w * 0.5f, y + oy + h * 0.5f, 18.0f * zoom_, abgr(220, 38, 38), 12);
            drawCircle(x + ox + w * 0.5f, y + oy + h * 0.5f, 13.0f * zoom_, b.roofColor, 12);
        }
    }

    for (int i = 0; i < sim.city.treeCount; ++i) {
        const Prop& t = sim.city.trees[i];
        float tx = sx(t.x), ty = sy(t.y);
        if (tx < -20 || tx > SCR_WIDTH + 20 || ty < -20 || ty > SCR_HEIGHT + 20) continue;
        drawCircle(tx, ty, t.r * zoom_, abgr(48, 86, 44), 10);
    }
}

void PspRenderer::drawVehicles(const Simulation& sim) {
    float lamp = sim.getLampIntensity();
    for (int i = 0; i < MAX_VEHICLES; ++i) {
        const Vehicle& v = sim.vehicles[i];
        if (!v.active) continue;
        float vx = sx(v.x);
        float vy = sy(v.y);
        if (vx < -40 || vx > SCR_WIDTH + 40 || vy < -40 || vy > SCR_HEIGHT + 40) continue;

        float l = v.length * zoom_;
        float w = v.width * zoom_;

        // Headlight glow at dusk/night
        if (lamp > 0.15f) {
            float fx = v.x + std::cos(v.heading) * (v.length * 1.15f);
            float fy = v.y + std::sin(v.heading) * (v.length * 1.15f);
            drawCircle(sx(fx), sy(fy), 26.0f * zoom_, abgr(255, 236, 175, static_cast<uint8_t>(lamp * 65)), 8);
        }

        // Shadow + body
        drawRotatedQuad(vx + 2, vy + 2, l, w, v.heading, abgr(0, 0, 0, 120));
        drawRotatedQuad(vx, vy, l, w, v.heading, v.color);
        // Cabin roof window tint
        drawRotatedQuad(vx, vy, l * 0.45f, w * 0.72f, v.heading, abgr(20, 32, 46));

        if (v.kind == VK_PLAYER_TAXI || v.kind == VK_TAXI) {
            drawRotatedQuad(vx, vy, 5.0f * zoom_, 9.0f * zoom_, v.heading, abgr(254, 240, 138));
        }

        // Swinging taxi door animation
        if (v.doorOpen > 0.05f) {
            float dx = vx - std::sin(v.heading) * (w * 0.65f);
            float dy = vy + std::cos(v.heading) * (w * 0.65f);
            drawRotatedQuad(dx, dy, 10.0f * zoom_, 2.5f * zoom_, v.heading + v.doorOpen * 0.9f, v.color);
        }

        // Brake / hazard indicator
        if (v.braking) {
            float rx = vx - std::cos(v.heading) * (l * 0.52f);
            float ry = vy - std::sin(v.heading) * (l * 0.52f);
            drawCircle(rx, ry, 4.0f * zoom_, abgr(255, 40, 40, 220), 6);
        }
        if (v.blinker == 3 && (static_cast<int>(v.blinkerTimer * 4.0f) & 1)) {
            drawCircle(vx, vy, 8.0f * zoom_, abgr(251, 191, 36, 160), 8);
        }
    }
}

void PspRenderer::drawPedestrians(const Simulation& sim) {
    for (int i = 0; i < MAX_PEDS; ++i) {
        const Pedestrian& p = sim.peds[i];
        if (!p.active) continue;
        float px = sx(p.x), py = sy(p.y);
        if (px < -10 || px > SCR_WIDTH + 10 || py < -10 || py > SCR_HEIGHT + 10) continue;
        if (p.hasUmbrella) {
            drawCircle(px, py, 6.5f * zoom_, p.umbrellaColor, 8);
        } else {
            drawCircle(px, py, 3.8f * zoom_, p.shirtColor, 6);
        }
    }
}

void PspRenderer::drawTrafficLights(const Simulation& sim) {
    for (int i = 0; i < sim.city.nodeCount; ++i) {
        const RoadNode& n = sim.city.nodes[i];
        if (!n.hasTrafficLight) continue;
        float nx = sx(n.x), ny = sy(n.y);
        if (nx < -30 || nx > SCR_WIDTH + 30 || ny < -30 || ny > SCR_HEIGHT + 30) continue;
        uint32_t nsCol = (n.lightPhase == 0) ? abgr(34, 197, 94) : (n.lightPhase == 1) ? abgr(250, 204, 21) : abgr(239, 68, 68);
        uint32_t ewCol = (n.lightPhase == 2) ? abgr(34, 197, 94) : (n.lightPhase == 3) ? abgr(250, 204, 21) : abgr(239, 68, 68);
        drawCircle(nx - 20 * zoom_, ny - 20 * zoom_, 3.5f, ewCol, 6);
        drawCircle(nx + 20 * zoom_, ny - 20 * zoom_, 3.5f, nsCol, 6);
    }
}

void PspRenderer::drawWeatherAndMood(const Simulation& sim) {
    float lamp = sim.getLampIntensity();
    if (lamp > 0.05f) {
        uint8_t a = static_cast<uint8_t>(lamp * 115.0f);
        drawQuad(0, 0, SCR_WIDTH, SCR_HEIGHT, abgr(14, 20, 44, a));
        for (int i = 0; i < sim.city.lampCount; ++i) {
            const Prop& l = sim.city.lamps[i];
            float lx = sx(l.x), ly = sy(l.y);
            if (lx < -35 || lx > SCR_WIDTH + 35 || ly < -35 || ly > SCR_HEIGHT + 35) continue;
            drawCircle(lx, ly, 36.0f * zoom_, abgr(255, 204, 120, static_cast<uint8_t>(lamp * 52)), 10);
        }
    }

    if (sim.weather == WK_FOG) {
        drawQuad(0, 0, SCR_WIDTH, SCR_HEIGHT, abgr(180, 192, 204, 75));
    }

    if (sim.rainIntensity > 0.08f) {
        int count = static_cast<int>(96.0f * sim.rainIntensity);
        uint32_t rCol = abgr(210, 228, 250, 145);
        for (int i = 0; i < count; ++i) {
            drawLine(sim.rain[i].x, sim.rain[i].y, sim.rain[i].x - 2.5f, sim.rain[i].y - sim.rain[i].len, rCol);
        }
    }

    if (sim.lightningFlash > 0.02f) {
        drawQuad(0, 0, SCR_WIDTH, SCR_HEIGHT, abgr(225, 238, 255, static_cast<uint8_t>(sim.lightningFlash * 110)));
    }
}

static unsigned int drawBufOffset = 0;

void PspRenderer::drawHUD(const Simulation& sim) {
    int mins = static_cast<int>(sim.dayMinutes) % 1440;
    int hh = mins / 60;
    int mm = mins % 60;
    int spdKmh = static_cast<int>(sim.getTaxi().speed * 0.34f);

    pspDebugScreenSetOffset(static_cast<int>(drawBufOffset));
    pspDebugScreenSetTextColor(abgr(245, 240, 228));
    pspDebugScreenSetXY(1, 1);
    pspDebugScreenPrintf("AUTONOMOUS CITY  %02d:%02d  $%d  %d KM/H  TRIPS:%d",
                         hh, mm, sim.balance, spdKmh, sim.completedTrips);

    pspDebugScreenSetXY(1, 32);
    pspDebugScreenPrintf("%s  [L/R:CAM  X:PAUSE  O:WTHR  SQ:EVENT]", sim.statusMsg);
}

void PspRenderer::render(const Simulation& sim) {
    camX_ = sim.camX;
    camY_ = sim.camY;
    zoom_ = sim.camZoom;

    sceGuStart(GU_DIRECT, displayList);
    sceGuClearColor(abgr(28, 34, 44));
    sceGuClear(GU_COLOR_BUFFER_BIT);

    drawRiverAndBridges(sim);
    drawRoads(sim);
    drawVehicles(sim);
    drawPedestrians(sim);
    drawBuildings(sim);
    drawTrafficLights(sim);
    drawWeatherAndMood(sim);

    // Subtle dark scrims drawn by GU behind top/bottom text lines
    drawQuad(0, 0, SCR_WIDTH, 20, abgr(7, 10, 16, 155));
    drawQuad(0, SCR_HEIGHT - 18, SCR_WIDTH, 18, abgr(7, 10, 16, 160));

    sceGuFinish();
    sceGuSync(0, 0);

    // Draw crisp HUD text AFTER GU finishes to avoid VRAM race/flicker
    drawHUD(sim);

    sceDisplayWaitVblankStart();
    void* prev = sceGuSwapBuffers();
    drawBufOffset = static_cast<unsigned int>(reinterpret_cast<uintptr_t>(prev));
}

} // namespace ac
