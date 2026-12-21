#include "Renderer.h"
#include "LODManager.h"
#include "../core/Math.h"
#include <pspgu.h>

namespace ir {

static constexpr int CAP_ROAD     = 2600;
static constexpr int CAP_SHOULDER = 2600;
static constexpr int CAP_TERRAIN  = 3200;
static constexpr int CAP_FOLIAGE  = 4200;
static constexpr int CAP_BUILD    = 3600;
static constexpr int CAP_SOLID    = 6800;
static constexpr int CAP_GLOW     = 600;
static constexpr int CAP_LINES    = 400;

static VertTCV g_roadBuf[CAP_ROAD];
static VertTCV g_shoulderBuf[CAP_SHOULDER];
static VertTCV g_terrainBuf[CAP_TERRAIN];
static VertTCV g_foliageBuf[CAP_FOLIAGE];
static VertTCV g_buildBuf[CAP_BUILD];
static VertCV  g_solidBuf[CAP_SOLID];
static VertTCV g_glowBuf[CAP_GLOW];
static VertCV  g_lineBuf[CAP_LINES];

static int g_roadN = 0, g_shoulderN = 0, g_terrainN = 0, g_foliageN = 0;
static int g_buildN = 0, g_solidN = 0, g_glowN = 0, g_lineN = 0;
static float g_animSec = 0.0f;

struct RotationBasis {
    float cr, sr, cp, sp, cy, sy;

    RotationBasis(float yaw, float pitch, float roll) {
        // Most world props and all traffic boxes are yaw-only. Avoid four
        // redundant LUT lookups for zero pitch/roll, and all six for identity.
        if (pitch == 0.0f && roll == 0.0f) {
            cr = cp = 1.0f;
            sr = sp = 0.0f;
            if (yaw == 0.0f) {
                cy = 1.0f;
                sy = 0.0f;
            } else {
                cy = fastCos(yaw);
                sy = fastSin(yaw);
            }
        } else {
            cr = fastCos(roll); sr = fastSin(roll);
            cp = fastCos(pitch); sp = fastSin(pitch);
            cy = fastCos(yaw); sy = fastSin(yaw);
        }
    }

    Vec3 apply(const Vec3& p) const {
        // Roll (Z), Pitch (X), Yaw (Y); trigonometry is shared by all vertices.
        const float x1 = p.x * cr - p.y * sr;
        const float y1 = p.x * sr + p.y * cr;
        const float y2 = y1 * cp - p.z * sp;
        const float z2 = y1 * sp + p.z * cp;
        return {x1 * cy + z2 * sy, y2, -x1 * sy + z2 * cy};
    }
};


void Renderer::init() {
    g_animSec = 0.0f;
}

uint32_t Renderer::getBufferBytes() const {
    return static_cast<uint32_t>(
        (CAP_ROAD + CAP_SHOULDER + CAP_TERRAIN + CAP_FOLIAGE + CAP_BUILD + CAP_GLOW) * sizeof(VertTCV) +
        (CAP_SOLID + CAP_LINES) * sizeof(VertCV)
    );
}

void Renderer::emitQuadTCV(VertTCV* buf, int& count, int cap,
                           const Vec3& a, const Vec3& b, const Vec3& c, const Vec3& d,
                           float u0, float v0, float u1, float v1, uint32_t col) {
    if (count + 6 > cap) return;
    buf[count++] = {u0, v0, col, a.x, a.y, a.z};
    buf[count++] = {u1, v0, col, b.x, b.y, b.z};
    buf[count++] = {u1, v1, col, c.x, c.y, c.z};
    buf[count++] = {u0, v0, col, a.x, a.y, a.z};
    buf[count++] = {u1, v1, col, c.x, c.y, c.z};
    buf[count++] = {u0, v1, col, d.x, d.y, d.z};
}

void Renderer::emitQuadCV(VertCV* buf, int& count, int cap,
                          const Vec3& a, const Vec3& b, const Vec3& c, const Vec3& d,
                          uint32_t col) {
    if (count + 6 > cap) return;
    buf[count++] = {col, a.x, a.y, a.z};
    buf[count++] = {col, b.x, b.y, b.z};
    buf[count++] = {col, c.x, c.y, c.z};
    buf[count++] = {col, a.x, a.y, a.z};
    buf[count++] = {col, c.x, c.y, c.z};
    buf[count++] = {col, d.x, d.y, d.z};
}

void Renderer::emitBoxCV(VertCV* buf, int& count, int cap,
                         const Vec3& center, float hx, float hy, float hz,
                         float yaw, float pitch, float roll, uint32_t col) {
    if (count + 30 > cap) return;
    const Vec3 loc[8] = {
        {-hx, -hy, -hz}, { hx, -hy, -hz}, { hx, -hy,  hz}, {-hx, -hy,  hz},
        {-hx,  hy, -hz}, { hx,  hy, -hz}, { hx,  hy,  hz}, {-hx,  hy,  hz}
    };
    Vec3 w[8];
    const RotationBasis rotation(yaw, pitch, roll);
    for (int i = 0; i < 8; ++i) {
        Vec3 r = rotation.apply(loc[i]);
        w[i] = {center.x + r.x, center.y + r.y, center.z + r.z};
    }
    // Top (bright), Sides (shaded), Front/Back (mid)
    emitQuadCV(buf, count, cap, w[4], w[5], w[6], w[7], shadeColor(col, 1.08f));
    emitQuadCV(buf, count, cap, w[0], w[4], w[7], w[3], shadeColor(col, 0.78f));
    emitQuadCV(buf, count, cap, w[2], w[6], w[5], w[1], shadeColor(col, 0.84f));
    emitQuadCV(buf, count, cap, w[3], w[7], w[6], w[2], shadeColor(col, 0.94f));
    emitQuadCV(buf, count, cap, w[1], w[5], w[4], w[0], shadeColor(col, 0.70f));
}

void Renderer::emitBoxTCV(VertTCV* buf, int& count, int cap,
                          const Vec3& center, float hx, float hy, float hz,
                          float yaw, uint32_t col, float uvScale) {
    if (count + 30 > cap) return;
    const Vec3 loc[8] = {
        {-hx, -hy, -hz}, { hx, -hy, -hz}, { hx, -hy,  hz}, {-hx, -hy,  hz},
        {-hx,  hy, -hz}, { hx,  hy, -hz}, { hx,  hy,  hz}, {-hx,  hy,  hz}
    };
    Vec3 w[8];
    const RotationBasis rotation(yaw, 0.0f, 0.0f);
    for (int i = 0; i < 8; ++i) {
        Vec3 r = rotation.apply(loc[i]);
        w[i] = {center.x + r.x, center.y + r.y, center.z + r.z};
    }
    float u = std::max(1.0f, hx * uvScale);
    float v = std::max(1.0f, hy * uvScale);
    emitQuadTCV(buf, count, cap, w[4], w[5], w[6], w[7], 0, 0, u, u, shadeColor(col, 1.05f));
    emitQuadTCV(buf, count, cap, w[0], w[4], w[7], w[3], 0, 0, v, u, shadeColor(col, 0.80f));
    emitQuadTCV(buf, count, cap, w[2], w[6], w[5], w[1], 0, 0, v, u, shadeColor(col, 0.86f));
    emitQuadTCV(buf, count, cap, w[3], w[7], w[6], w[2], 0, 0, v, u, shadeColor(col, 0.94f));
    emitQuadTCV(buf, count, cap, w[1], w[5], w[4], w[0], 0, 0, v, u, shadeColor(col, 0.72f));
}

void Renderer::emitPyramidCV(VertCV* buf, int& count, int cap,
                             const Vec3& base, float r, float h, float yaw, uint32_t col) {
    if (count + 12 > cap) return;
    Vec3 apex{base.x, base.y + h, base.z};
    Vec3 c[4];
    for (int i = 0; i < 4; ++i) {
        float a = yaw + i * (PI_F * 0.5f);
        c[i] = {base.x + fastCos(a) * r, base.y, base.z + fastSin(a) * r};
    }
    for (int i = 0; i < 4; ++i) {
        uint32_t sh = shadeColor(col, (i & 1) ? 0.82f : 1.02f);
        buf[count++] = {sh, c[i].x, c[i].y, c[i].z};
        buf[count++] = {sh, c[(i + 1) & 3].x, c[(i + 1) & 3].y, c[(i + 1) & 3].z};
        buf[count++] = {shadeColor(col, 1.12f), apex.x, apex.y, apex.z};
    }
}

void Renderer::emitPyramidTCV(VertTCV* buf, int& count, int cap,
                              const Vec3& base, float r, float h, float yaw, uint32_t col) {
    if (count + 12 > cap) return;
    Vec3 apex{base.x, base.y + h, base.z};
    Vec3 c[4];
    for (int i = 0; i < 4; ++i) {
        float a = yaw + i * (PI_F * 0.5f);
        c[i] = {base.x + fastCos(a) * r, base.y, base.z + fastSin(a) * r};
    }
    for (int i = 0; i < 4; ++i) {
        uint32_t sh = shadeColor(col, (i & 1) ? 0.82f : 1.02f);
        buf[count++] = {0.0f, 1.0f, sh, c[i].x, c[i].y, c[i].z};
        buf[count++] = {1.0f, 1.0f, sh, c[(i + 1) & 3].x, c[(i + 1) & 3].y, c[(i + 1) & 3].z};
        buf[count++] = {0.5f, 0.0f, shadeColor(col, 1.12f), apex.x, apex.y, apex.z};
    }
}

void Renderer::emitProp(const PropInstance& p, float ambient, bool lampsOn, uint8_t lod) {
    uint32_t c1 = shadeColor(p.color, ambient);
    uint32_t c2 = shadeColor(p.color2, ambient);
    float s = p.scale;

    switch (p.type) {
        case PROP_PINE:
            emitBoxCV(g_solidBuf, g_solidN, CAP_SOLID, {p.pos.x, p.pos.y + 1.4f * s, p.pos.z},
                      0.26f * s, 1.4f * s, 0.26f * s, p.yaw, 0, 0, shadeColor(abgr(88, 62, 42), ambient));
            emitPyramidTCV(g_foliageBuf, g_foliageN, CAP_FOLIAGE, {p.pos.x, p.pos.y + 2.0f * s, p.pos.z},
                           1.9f * s, 3.8f * s, p.yaw, c1);
            if (lod == 0) {
                emitPyramidTCV(g_foliageBuf, g_foliageN, CAP_FOLIAGE, {p.pos.x, p.pos.y + 4.1f * s, p.pos.z},
                               1.35f * s, 3.2f * s, p.yaw + 0.5f, shadeColor(c1, 1.08f));
            }
            break;
        case PROP_OAK:
        case PROP_BIRCH:
            emitBoxCV(g_solidBuf, g_solidN, CAP_SOLID, {p.pos.x, p.pos.y + 1.8f * s, p.pos.z},
                      0.28f * s, 1.8f * s, 0.28f * s, p.yaw, 0, 0, c2);
            emitBoxTCV(g_foliageBuf, g_foliageN, CAP_FOLIAGE, {p.pos.x, p.pos.y + 4.2f * s, p.pos.z},
                       1.75f * s, 1.55f * s, 1.75f * s, p.yaw, c1, 0.5f);
            break;
        case PROP_PALM:
            emitBoxCV(g_solidBuf, g_solidN, CAP_SOLID, {p.pos.x, p.pos.y + 2.8f * s, p.pos.z},
                      0.22f * s, 2.8f * s, 0.22f * s, p.yaw, 0.08f, 0, shadeColor(abgr(126, 98, 68), ambient));
            emitPyramidTCV(g_foliageBuf, g_foliageN, CAP_FOLIAGE, {p.pos.x, p.pos.y + 5.1f * s, p.pos.z},
                           2.4f * s, 1.1f * s, p.yaw, c1);
            break;
        case PROP_DEAD_TREE:
            emitBoxCV(g_solidBuf, g_solidN, CAP_SOLID, {p.pos.x, p.pos.y + 2.1f * s, p.pos.z},
                      0.24f * s, 2.1f * s, 0.24f * s, p.yaw, 0, 0.05f, c1);
            if (lod == 0) {
                emitBoxCV(g_solidBuf, g_solidN, CAP_SOLID, {p.pos.x + 0.6f * s, p.pos.y + 3.2f * s, p.pos.z},
                          0.12f * s, 0.9f * s, 0.12f * s, p.yaw, 0, -0.65f, c1);
            }
            break;
        case PROP_BUSH:
        case PROP_GRASS_TUFT:
            emitBoxTCV(g_foliageBuf, g_foliageN, CAP_FOLIAGE, {p.pos.x, p.pos.y + 0.55f * s, p.pos.z},
                       0.95f * s, 0.55f * s, 0.85f * s, p.yaw, c1, 0.8f);
            break;
        case PROP_ROCK:
            emitBoxCV(g_solidBuf, g_solidN, CAP_SOLID, {p.pos.x, p.pos.y + 0.65f * s, p.pos.z},
                      1.1f * s, 0.68f * s, 0.92f * s, p.yaw, 0.08f, 0.06f, c1);
            break;
        case PROP_CLIFF:
            emitBoxCV(g_solidBuf, g_solidN, CAP_SOLID, {p.pos.x, p.pos.y + 5.0f * s, p.pos.z},
                      4.6f * s, 5.5f * s, 4.2f * s, p.yaw, 0, 0, c1);
            break;
        case PROP_FENCE:
            emitBoxCV(g_solidBuf, g_solidN, CAP_SOLID, {p.pos.x, p.pos.y + 0.55f, p.pos.z},
                      2.2f * s, 0.45f, 0.12f, p.yaw, 0, 0, c1);
            break;
        case PROP_HOUSE:
            emitBoxTCV(g_buildBuf, g_buildN, CAP_BUILD, {p.pos.x, p.pos.y + 2.4f * s, p.pos.z},
                       3.8f * s, 2.4f * s, 3.0f * s, p.yaw, c1, 0.35f);
            emitPyramidCV(g_solidBuf, g_solidN, CAP_SOLID, {p.pos.x, p.pos.y + 4.8f * s, p.pos.z},
                          4.4f * s, 2.0f * s, p.yaw + 0.785f, c2);
            break;
        case PROP_FARM_BARN:
            emitBoxTCV(g_buildBuf, g_buildN, CAP_BUILD, {p.pos.x, p.pos.y + 3.0f * s, p.pos.z},
                       5.0f * s, 3.0f * s, 3.6f * s, p.yaw, c1, 0.25f);
            emitPyramidCV(g_solidBuf, g_solidN, CAP_SOLID, {p.pos.x, p.pos.y + 6.0f * s, p.pos.z},
                          5.4f * s, 2.4f * s, p.yaw + 0.785f, c2);
            break;
        case PROP_HANGAR:
            emitBoxTCV(g_buildBuf, g_buildN, CAP_BUILD, {p.pos.x, p.pos.y + 3.6f * s, p.pos.z},
                       6.8f * s, 3.6f * s, 4.6f * s, p.yaw, c1, 0.22f);
            emitBoxCV(g_solidBuf, g_solidN, CAP_SOLID, {p.pos.x, p.pos.y + 7.4f * s, p.pos.z},
                      7.0f * s, 0.45f * s, 4.8f * s, p.yaw, 0, 0, c2);
            break;
        case PROP_SHOP:
        case PROP_CAFE:
        case PROP_MOTEL:
            emitBoxTCV(g_buildBuf, g_buildN, CAP_BUILD, {p.pos.x, p.pos.y + 2.6f * s, p.pos.z},
                       4.6f * s, 2.6f * s, 3.4f * s, p.yaw, c1, 0.32f);
            emitBoxCV(g_solidBuf, g_solidN, CAP_SOLID, {p.pos.x, p.pos.y + 5.4f * s, p.pos.z},
                      4.9f * s, 0.45f * s, 3.8f * s, p.yaw, 0, 0, c2);
            break;
        case PROP_GAS_STATION:
            emitBoxTCV(g_buildBuf, g_buildN, CAP_BUILD, {p.pos.x, p.pos.y + 2.2f * s, p.pos.z},
                       2.8f * s, 2.2f * s, 2.2f * s, p.yaw, c1, 0.35f);
            emitBoxCV(g_solidBuf, g_solidN, CAP_SOLID, {p.pos.x, p.pos.y + 4.8f * s, p.pos.z},
                      5.4f * s, 0.38f * s, 3.8f * s, p.yaw, 0, 0, c2);
            break;
        case PROP_BILLBOARD:
            emitBoxCV(g_solidBuf, g_solidN, CAP_SOLID, {p.pos.x, p.pos.y + 2.2f * s, p.pos.z},
                      0.2f * s, 2.2f * s, 0.2f * s, p.yaw, 0, 0, shadeColor(abgr(90, 90, 96), ambient));
            emitBoxCV(g_solidBuf, g_solidN, CAP_SOLID, {p.pos.x, p.pos.y + 4.6f * s, p.pos.z},
                      2.4f * s, 1.15f * s, 0.18f * s, p.yaw, 0, 0, c1);
            break;
        case PROP_ROAD_SIGN:
            emitBoxCV(g_solidBuf, g_solidN, CAP_SOLID, {p.pos.x, p.pos.y + 1.3f, p.pos.z},
                      0.08f, 1.3f, 0.08f, p.yaw, 0, 0, shadeColor(abgr(120, 122, 126), ambient));
            emitBoxCV(g_solidBuf, g_solidN, CAP_SOLID, {p.pos.x, p.pos.y + 2.55f, p.pos.z},
                      0.45f, 0.45f, 0.08f, p.yaw, 0, 0, c1);
            break;
        case PROP_STREET_LAMP: {
            emitBoxCV(g_solidBuf, g_solidN, CAP_SOLID, {p.pos.x, p.pos.y + 3.2f, p.pos.z},
                      0.11f, 3.2f, 0.11f, p.yaw, 0, 0, shadeColor(abgr(84, 88, 96), ambient));
            uint32_t bulb = lampsOn ? abgr(255, 240, 168) : abgr(170, 174, 178);
            emitBoxCV(g_solidBuf, g_solidN, CAP_SOLID, {p.pos.x, p.pos.y + 6.4f, p.pos.z},
                      0.45f, 0.16f, 0.25f, p.yaw, 0, 0, bulb);
            if (lampsOn && lod <= 1) {
                Vec3 a{p.pos.x - 1.8f, p.pos.y + 4.8f, p.pos.z};
                Vec3 b{p.pos.x + 1.8f, p.pos.y + 4.8f, p.pos.z};
                Vec3 c{p.pos.x + 1.8f, p.pos.y + 7.8f, p.pos.z};
                Vec3 d{p.pos.x - 1.8f, p.pos.y + 7.8f, p.pos.z};
                emitQuadTCV(g_glowBuf, g_glowN, CAP_GLOW, a, b, c, d, 0, 0, 1, 1, abgr(255, 224, 148, 128));
            }
            break;
        }
        case PROP_POWER_POLE:
            emitBoxCV(g_solidBuf, g_solidN, CAP_SOLID, {p.pos.x, p.pos.y + 4.2f, p.pos.z},
                      0.16f, 4.2f, 0.16f, p.yaw, 0, 0, shadeColor(abgr(104, 78, 56), ambient));
            emitBoxCV(g_solidBuf, g_solidN, CAP_SOLID, {p.pos.x, p.pos.y + 7.6f, p.pos.z},
                      1.8f, 0.14f, 0.14f, p.yaw, 0, 0, shadeColor(abgr(96, 72, 52), ambient));
            break;
        case PROP_BUS_STOP:
            emitBoxCV(g_solidBuf, g_solidN, CAP_SOLID, {p.pos.x, p.pos.y + 1.3f, p.pos.z},
                      1.8f, 1.25f, 0.85f, p.yaw, 0, 0, c1);
            emitBoxCV(g_solidBuf, g_solidN, CAP_SOLID, {p.pos.x, p.pos.y + 2.65f, p.pos.z},
                      2.0f, 0.16f, 1.15f, p.yaw, 0, 0, c2);
            break;
        default:
            break;
    }
}

void Renderer::emitVehicle(const VehicleState& v, float ambient) {
    // Contact shadow right under car
    const float shX = 1.15f, shZ = 2.45f;
    float cy = fastCos(v.heading), sy = fastSin(v.heading);
    const RotationBasis vehicleRotation(v.heading, v.pitch, v.roll);
    auto pt = [&](float lx, float ly, float lz) -> Vec3 {
        Vec3 r = vehicleRotation.apply({lx, ly, lz});
        return {v.pos.x + r.x, v.pos.y + r.y, v.pos.z + r.z};
    };
    Vec3 s0{v.pos.x - shX * cy - shZ * sy, v.pos.y + 0.04f, v.pos.z + shX * sy - shZ * cy};
    Vec3 s1{v.pos.x + shX * cy - shZ * sy, v.pos.y + 0.04f, v.pos.z - shX * sy - shZ * cy};
    Vec3 s2{v.pos.x + shX * cy + shZ * sy, v.pos.y + 0.04f, v.pos.z - shX * sy + shZ * cy};
    Vec3 s3{v.pos.x - shX * cy + shZ * sy, v.pos.y + 0.04f, v.pos.z + shX * sy + shZ * cy};
    emitQuadTCV(g_glowBuf, g_glowN, CAP_GLOW, s0, s1, s2, s3, 0, 0, 1, 1, abgr(10, 12, 16, 170));

    // Main sculpted coupe/sedan body (crimson metallic + dark glass cabin)
    uint32_t bodyCol = shadeColor(abgr(212, 54, 48), std::max(0.55f, ambient));
    uint32_t cabinCol = shadeColor(abgr(36, 48, 66), std::max(0.55f, ambient));
    uint32_t wheelCol = shadeColor(abgr(28, 30, 34), std::max(0.55f, ambient));

    emitBoxCV(g_solidBuf, g_solidN, CAP_SOLID, pt(0.0f, 0.72f, 0.0f),
              0.92f, 0.36f, 2.15f, v.heading, v.pitch, v.roll, bodyCol);
    emitBoxCV(g_solidBuf, g_solidN, CAP_SOLID, pt(0.0f, 1.24f, -0.18f),
              0.78f, 0.28f, 1.05f, v.heading, v.pitch, v.roll, cabinCol);

    // 4 independent suspension wheels (front pair steers!)
    const float wx[4] = {-0.86f, 0.86f, -0.86f, 0.86f};
    const float wz[4] = { 1.32f, 1.32f, -1.32f, -1.32f};
    for (int i = 0; i < 4; ++i) {
        float wYaw = (i < 2) ? (v.heading + v.steerAngle) : v.heading;
        // Suspension travel is visible on the wheel itself. Higher compression
        // moves the wheel toward the chassis while the sprung body reacts above.
        float wy = 0.34f + (v.wheels[i].compression - 0.35f) * 0.30f;
        Vec3 wp = pt(wx[i], wy, wz[i]);
        // Keep a contacting tire exactly on its sampled surface. The chassis
        // is free to move independently, so wheel contact remains readable
        // while the suspension compresses and the body pitches/rolls.
        if (v.wheels[i].grounded) wp.y = v.wheels[i].groundY + 0.34f;
        Vec3 mount = pt(wx[i], 0.57f, wz[i]);
        float strutLen = clampf(std::fabs(mount.y - wp.y) * 0.5f, 0.07f, 0.30f);
        float strutY = 0.5f * (mount.y + wp.y);
        uint32_t strutCol = shadeColor(abgr(132, 142, 154), std::max(0.55f, ambient));
        emitBoxCV(g_solidBuf, g_solidN, CAP_SOLID, {mount.x, strutY, mount.z},
                  0.055f, strutLen, 0.055f, v.heading, 0.0f, 0.0f, strutCol);
        emitBoxCV(g_solidBuf, g_solidN, CAP_SOLID, wp, 0.18f, 0.33f, 0.33f, wYaw, v.wheels[i].spinAngle, 0.0f, wheelCol);
    }

    // Brake lights & headlights
    uint32_t tailCol = v.braking ? abgr(255, 38, 28) : abgr(145, 22, 22);
    emitBoxCV(g_solidBuf, g_solidN, CAP_SOLID, pt(-0.62f, 0.76f, -2.14f),
              0.20f, 0.10f, 0.05f, v.heading, v.pitch, v.roll, tailCol);
    emitBoxCV(g_solidBuf, g_solidN, CAP_SOLID, pt( 0.62f, 0.76f, -2.14f),
              0.20f, 0.10f, 0.05f, v.heading, v.pitch, v.roll, tailCol);

    if (v.lightsOn) {
        uint32_t hl = abgr(255, 248, 198);
        emitBoxCV(g_solidBuf, g_solidN, CAP_SOLID, pt(-0.62f, 0.72f, 2.14f),
                  0.18f, 0.09f, 0.05f, v.heading, v.pitch, v.roll, hl);
        emitBoxCV(g_solidBuf, g_solidN, CAP_SOLID, pt( 0.62f, 0.72f, 2.14f),
                  0.18f, 0.09f, 0.05f, v.heading, v.pitch, v.roll, hl);
        // Subtle light pool projected ahead on road
        Vec3 p0 = pt(-1.6f, 0.08f, 2.4f);
        Vec3 p1 = pt( 1.6f, 0.08f, 2.4f);
        Vec3 p2 = pt( 3.2f, 0.08f, 16.5f);
        Vec3 p3 = pt(-3.2f, 0.08f, 16.5f);
        emitQuadTCV(g_glowBuf, g_glowN, CAP_GLOW, p0, p1, p2, p3, 0, 0, 1, 1, abgr(255, 242, 188, 72));
    }
}

void Renderer::emitTrafficCar(const TrafficCar& tc, float ambient, bool headlightsOn) {
    float a = std::max(0.48f, ambient);
    uint32_t c1 = shadeColor(tc.color, a);
    uint32_t c2 = shadeColor(tc.color2, a);
    float hx = tc.width * 0.5f;
    float hz = tc.length * 0.5f;
    float hy = tc.height * 0.5f;

    // Contact shadow
    const RotationBasis trafficRotation(tc.heading, 0.0f, 0.0f);
    Vec3 r = trafficRotation.apply({0.0f, 0.04f, 0.0f});
    float cy = fastCos(tc.heading), sy = fastSin(tc.heading);
    Vec3 s0{tc.pos.x + r.x - hx * cy - hz * sy, tc.pos.y + 0.04f, tc.pos.z + hx * sy - hz * cy};
    Vec3 s1{tc.pos.x + r.x + hx * cy - hz * sy, tc.pos.y + 0.04f, tc.pos.z - hx * sy - hz * cy};
    Vec3 s2{tc.pos.x + r.x + hx * cy + hz * sy, tc.pos.y + 0.04f, tc.pos.z - hx * sy + hz * cy};
    Vec3 s3{tc.pos.x + r.x - hx * cy + hz * sy, tc.pos.y + 0.04f, tc.pos.z + hx * sy + hz * cy};
    emitQuadTCV(g_glowBuf, g_glowN, CAP_GLOW, s0, s1, s2, s3, 0, 0, 1, 1, abgr(10, 12, 16, 145));

    if (tc.kind == TK_TRUCK || tc.kind == TK_BUS) {
        emitBoxCV(g_solidBuf, g_solidN, CAP_SOLID, {tc.pos.x, tc.pos.y + hy + 0.25f, tc.pos.z},
                  hx, hy - 0.12f, hz, tc.heading, 0, 0, c1);
        Vec3 front = trafficRotation.apply({0.0f, 0.85f, hz * 0.72f});
        emitBoxCV(g_solidBuf, g_solidN, CAP_SOLID, {tc.pos.x + front.x, tc.pos.y + front.y, tc.pos.z + front.z},
                  hx * 0.96f, 0.65f, hz * 0.28f, tc.heading, 0, 0, c2);
    } else {
        emitBoxCV(g_solidBuf, g_solidN, CAP_SOLID, {tc.pos.x, tc.pos.y + 0.66f, tc.pos.z},
                  hx, 0.36f, hz, tc.heading, 0, 0, c1);
        emitBoxCV(g_solidBuf, g_solidN, CAP_SOLID, {tc.pos.x, tc.pos.y + 1.18f, tc.pos.z},
                  hx * 0.82f, 0.28f, hz * 0.56f, tc.heading, 0, 0, c2);
    }

    // Flashing siren beacon on emergency vehicles
    if (tc.siren) {
        bool flashRed = (fastSin(tc.sirenPhase) > 0.0f);
        uint32_t sCol = flashRed ? abgr(255, 48, 48) : abgr(48, 132, 255);
        emitBoxCV(g_solidBuf, g_solidN, CAP_SOLID, {tc.pos.x, tc.pos.y + tc.height + 0.20f, tc.pos.z},
                  0.52f, 0.12f, 0.20f, tc.heading, 0, 0, sCol);
    }

    // Taillights / headlights
    Vec3 tailPos = trafficRotation.apply({0.0f, 0.72f, -hz - 0.04f});
    emitBoxCV(g_solidBuf, g_solidN, CAP_SOLID, {tc.pos.x + tailPos.x, tc.pos.y + tailPos.y, tc.pos.z + tailPos.z},
              hx * 0.78f, 0.08f, 0.04f, tc.heading, 0, 0, tc.braking ? abgr(255, 36, 26) : abgr(155, 24, 24));
    if (headlightsOn) {
        Vec3 headPos = trafficRotation.apply({0.0f, 0.72f, hz + 0.04f});
        emitBoxCV(g_solidBuf, g_solidN, CAP_SOLID, {tc.pos.x + headPos.x, tc.pos.y + headPos.y, tc.pos.z + headPos.z},
                  hx * 0.74f, 0.08f, 0.04f, tc.heading, 0, 0, abgr(255, 246, 194));
    }
}

void Renderer::emitEvent(const RoadEvent& ev, float ambient, float timeSec) {
    bool blink = (fastSin(timeSec * 8.0f) > 0.0f);
    uint32_t c = shadeColor(ev.color, std::max(0.55f, ambient));

    if (ev.type == EV_ROADWORKS || ev.type == EV_BLOCKED_LANE) {
        for (int i = -1; i <= 1; ++i) {
            emitPyramidCV(g_solidBuf, g_solidN, CAP_SOLID, {ev.pos.x + i * 1.1f, ev.pos.y, ev.pos.z},
                          0.34f, 0.85f, ev.yaw, abgr(248, 128, 28));
        }
        emitBoxCV(g_solidBuf, g_solidN, CAP_SOLID, {ev.pos.x, ev.pos.y + 0.8f, ev.pos.z - 2.0f},
                  1.4f, 0.35f, 0.14f, ev.yaw, 0, 0, blink ? abgr(255, 198, 42) : abgr(214, 58, 36));
    } else if (ev.type == EV_POLICE_PATROL || ev.type == EV_AMBULANCE) {
        emitBoxCV(g_solidBuf, g_solidN, CAP_SOLID, {ev.pos.x, ev.pos.y + 0.85f, ev.pos.z},
                  0.95f, 0.65f, 2.2f, ev.yaw, 0, 0, abgr(235, 238, 242));
        emitBoxCV(g_solidBuf, g_solidN, CAP_SOLID, {ev.pos.x, ev.pos.y + 1.65f, ev.pos.z},
                  0.55f, 0.12f, 0.22f, ev.yaw, 0, 0, blink ? abgr(255, 42, 42) : abgr(48, 128, 255));
    } else {
        emitBoxCV(g_solidBuf, g_solidN, CAP_SOLID, {ev.pos.x, ev.pos.y + 0.65f, ev.pos.z},
                  0.92f, 0.52f, 1.85f, ev.yaw, 0, 0, c);
        if (blink) {
            emitBoxCV(g_solidBuf, g_solidN, CAP_SOLID, {ev.pos.x, ev.pos.y + 1.35f, ev.pos.z},
                      0.26f, 0.26f, 0.26f, ev.yaw, 0, 0, abgr(255, 196, 48));
        }
    }
}

void Renderer::renderScene(PSPGU& gu, const TextureManager& tex, const WorldStreamer& world,
                           const VehicleState& player, const TrafficCar* traffic, int trafficCount,
                           const Particle* particles, int particleCount,
                           const WeatherSystem& weather, const LightingState& light,
                           const ThirdPersonCamera& cam, PerfStats& ioPerf) {
    g_animSec += 1.0f / 30.0f;
    g_roadN = g_shoulderN = g_terrainN = g_foliageN = 0;
    g_buildN = g_solidN = g_glowN = g_lineN = 0;

    int activeProps = 0, activeEvents = 0;
    uint32_t fogCol = light.fogColor;
    if (weather.getThunderFlash() > 0.05f) {
        fogCol = lerpColor(fogCol, abgr(240, 245, 255), weather.getThunderFlash() * 0.65f);
    }

    gu.beginFrame(fogCol, light.fogNear, light.fogFar, fogCol);

    // 2D sky gradient background
    gu.begin2D();
    gu.drawGradient2D(0, 0, SCR_W, SCR_H * 0.62f, light.skyTop, light.skyHorizon);
    gu.drawRect2D(0, SCR_H * 0.62f, SCR_W, SCR_H * 0.38f, fogCol);
    gu.end2D();

    // 3D camera setup
    gu.setCamera(cam.getPos(), cam.getTarget(), {0.0f, 1.0f, 0.0f},
                 62.0f, static_cast<float>(SCR_W) / static_cast<float>(SCR_H), 0.7f, light.fogFar + 40.0f);

    culling_.setCamera(cam.getPos(), cam.getForward(), light.fogFar + 28.0f, 0.18f);
    const BiomeGenerator& bg = world.getBiomes();

    // Stream visible active road segments into batched vertex arrays
    for (int i = 0; i < world.getPoolSize(); ++i) {
        const RoadSegment* seg = world.getSegment(i);
        if (!seg || !seg->inUse || seg->state != SEG_ACTIVE) continue;
        // Road visibility must not use the narrow prop frustum cone: on a bend,
        // the segment center can leave the cone while the road ribbon is still visible.
        const Vec3& cameraPos = cam.getPos();
        const float dx = std::max(0.0f,
            std::max(seg->bboxMin.x - cameraPos.x, cameraPos.x - seg->bboxMax.x));
        const float dz = std::max(0.0f,
            std::max(seg->bboxMin.z - cameraPos.z, cameraPos.z - seg->bboxMax.z));
        const float segmentDistSq = dx * dx + dz * dz;
        const float roadFar = light.fogFar + 90.0f;
        if (segmentDistSq > roadFar * roadFar) continue;

        const BiomeProfile& bp = bg.get(seg->biome);
        uint32_t groundTint = shadeColor(bp.groundColor, light.ambient);
        uint32_t shoulderTint = shadeColor(bp.shoulderColor, light.ambient);
        uint32_t roadTint = shadeColor(
            (seg->surface == SURF_SNOW) ? abgr(218, 224, 232) :
            (seg->surface == SURF_GRAVEL) ? abgr(178, 166, 146) :
            (seg->surface == SURF_WET_ASPHALT) ? abgr(158, 166, 178) : abgr(230, 230, 232),
            light.ambient
        );

        int step = LODManager::roadSampleStep(segmentDistSq);

        for (int s = 0; s < SEG_SAMPLES - 1; s += step) {
            int s2 = std::min(SEG_SAMPLES - 1, s + step);
            const RoadSample& a = seg->samples[s];
            const RoadSample& b = seg->samples[s2];

            Vec3 aL{a.pos.x - a.right.x * a.halfWidth, a.pos.y, a.pos.z - a.right.z * a.halfWidth};
            Vec3 aR{a.pos.x + a.right.x * a.halfWidth, a.pos.y, a.pos.z + a.right.z * a.halfWidth};
            Vec3 bL{b.pos.x - b.right.x * b.halfWidth, b.pos.y, b.pos.z - b.right.z * b.halfWidth};
            Vec3 bR{b.pos.x + b.right.x * b.halfWidth, b.pos.y, b.pos.z + b.right.z * b.halfWidth};

            float v0 = a.distFromSegStart * 0.075f;
            float v1 = b.distFromSegStart * 0.075f;
            emitQuadTCV(g_roadBuf, g_roadN, CAP_ROAD, aL, aR, bR, bL, 0.0f, v0, 1.0f, v1, roadTint);

            // Shoulders / embankments
            float sw = seg->isBridge ? 1.2f : 2.6f;
            Vec3 aSL{aL.x - a.right.x * sw, a.pos.y - (seg->isBridge ? 0.0f : 0.14f), aL.z - a.right.z * sw};
            Vec3 aSR{aR.x + a.right.x * sw, a.pos.y - (seg->isBridge ? 0.0f : 0.14f), aR.z + a.right.z * sw};
            Vec3 bSL{bL.x - b.right.x * sw, b.pos.y - (seg->isBridge ? 0.0f : 0.14f), bL.z - b.right.z * sw};
            Vec3 bSR{bR.x + b.right.x * sw, b.pos.y - (seg->isBridge ? 0.0f : 0.14f), bR.z + b.right.z * sw};
            emitQuadTCV(g_shoulderBuf, g_shoulderN, CAP_SHOULDER, aSL, aL, bL, bSL, 0, v0, 1, v1, shoulderTint);
            emitQuadTCV(g_shoulderBuf, g_shoulderN, CAP_SHOULDER, aR, aSR, bSR, bR, 0, v0, 1, v1, shoulderTint);

            // Outer terrain skirts conformed to procedural heightmap
            float tw = 58.0f;
            Vec3 aTL{aSL.x - a.right.x * tw, a.leftTerrainY,  aSL.z - a.right.z * tw};
            Vec3 aTR{aSR.x + a.right.x * tw, a.rightTerrainY, aSR.z + a.right.z * tw};
            Vec3 bTL{bSL.x - b.right.x * tw, b.leftTerrainY,  bSL.z - b.right.z * tw};
            Vec3 bTR{bSR.x + b.right.x * tw, b.rightTerrainY, bSR.z + b.right.z * tw};
            emitQuadTCV(g_terrainBuf, g_terrainN, CAP_TERRAIN, aTL, aSL, bSL, bTL, 0, v0 * 0.5f, 3.0f, v1 * 0.5f, groundTint);
            emitQuadTCV(g_terrainBuf, g_terrainN, CAP_TERRAIN, aSR, aTR, bTR, bSR, 0, v0 * 0.5f, 3.0f, v1 * 0.5f, groundTint);

            // Water plane under bridges or coastal/lakeside/river biomes
            if (seg->isBridge) {
                float wy = seg->isBridge ? (a.pos.y - 4.8f) : (std::min(a.leftTerrainY, a.rightTerrainY) - 0.6f);
                uint32_t wCol = shadeColor(abgr(44, 108, 162, 205), light.ambient);
                emitQuadCV(g_solidBuf, g_solidN, CAP_SOLID,
                           {aTL.x, wy, aTL.z}, {aTR.x, wy, aTR.z},
                           {bTR.x, wy, bTR.z}, {bTL.x, wy, bTL.z}, wCol);
            }

            // Guardrails on bridges, mountains, and cliffs
            if (seg->hasGuardrail) {
                uint32_t grCol = shadeColor(abgr(182, 186, 192), light.ambient);
                emitQuadCV(g_solidBuf, g_solidN, CAP_SOLID,
                           aL, {aL.x, aL.y + 0.85f, aL.z}, {bL.x, bL.y + 0.85f, bL.z}, bL, grCol);
                emitQuadCV(g_solidBuf, g_solidN, CAP_SOLID,
                           aR, {aR.x, aR.y + 0.85f, aR.z}, {bR.x, bR.y + 0.85f, bR.z}, bR, grCol);
            }

            // Bridge piers
            if (seg->isBridge && (s == 2 || s == 6 || s == 10)) {
                uint32_t pierCol = shadeColor(abgr(136, 138, 142), light.ambient);
                emitBoxCV(g_solidBuf, g_solidN, CAP_SOLID, {a.pos.x - a.right.x * 3.0f, a.pos.y - 3.6f, a.pos.z - a.right.z * 3.0f},
                          0.85f, 3.6f, 0.85f, 0, 0, 0, pierCol);
                emitBoxCV(g_solidBuf, g_solidN, CAP_SOLID, {a.pos.x + a.right.x * 3.0f, a.pos.y - 3.6f, a.pos.z + a.right.z * 3.0f},
                          0.85f, 3.6f, 0.85f, 0, 0, 0, pierCol);
            }

            // Tunnel walls and arch ceiling
            if (seg->isTunnel) {
                uint32_t tWall = shadeColor(abgr(84, 82, 78), light.ambient * 0.72f);
                uint32_t tRoof = shadeColor(abgr(64, 62, 60), light.ambient * 0.65f);
                const float h = 5.8f;
                emitQuadCV(g_solidBuf, g_solidN, CAP_SOLID,
                           aL, {aL.x, aL.y + h, aL.z}, {bL.x, bL.y + h, bL.z}, bL, tWall);
                emitQuadCV(g_solidBuf, g_solidN, CAP_SOLID,
                           aR, {aR.x, aR.y + h, aR.z}, {bR.x, bR.y + h, bR.z}, bR, tWall);
                emitQuadCV(g_solidBuf, g_solidN, CAP_SOLID,
                           {aL.x, aL.y + h, aL.z}, {aR.x, aR.y + h, aR.z},
                           {bR.x, bR.y + h, bR.z}, {bL.x, bL.y + h, bL.z}, tRoof);
            }
        }

        // Render segment modular props with LOD + frustum culling
        for (int pIdx = 0; pIdx < seg->propCount; ++pIdx) {
            const PropInstance& p = seg->props[pIdx];
            if (!p.active) continue;
            float d2 = culling_.distSqXZ(p.pos);
            bool isLandmark = (p.type == PROP_HOUSE || p.type == PROP_FARM_BARN ||
                               p.type == PROP_HANGAR || p.type == PROP_CLIFF || p.type == PROP_MOTEL);
            if (!LODManager::shouldRenderProp(d2, isLandmark)) continue;
            if (!culling_.isSphereVisible(p.pos, isLandmark ? 8.0f : 3.5f)) continue;
            emitProp(p, light.ambient, light.lampsOn, LODManager::selectPropLOD(d2));
            activeProps++;
        }

        // Render dynamic road event markers
        if (seg->event.active && culling_.isSphereVisible(seg->event.pos, 6.0f)) {
            emitEvent(seg->event, light.ambient, g_animSec);
            activeEvents++;
        }
    }

    // Traffic silhouettes
    for (int i = 0; i < trafficCount; ++i) {
        if (!traffic[i].active) continue;
        if (!culling_.isSphereVisible(traffic[i].pos, 6.0f)) continue;
        emitTrafficCar(traffic[i], light.ambient, light.headlightsOn);
    }

    // Player car (always rendered at highest fidelity)
    emitVehicle(player, light.ambient);

    // Exhaust/tire/dust particles
    for (int i = 0; i < particleCount; ++i) {
        const Particle& pt = particles[i];
        if (!pt.active) continue;
        float alpha = clampf(pt.life / pt.maxLife, 0.0f, 1.0f);
        uint32_t pCol = abgr(pt.color & 0xFFu, (pt.color >> 8) & 0xFFu, (pt.color >> 16) & 0xFFu,
                             static_cast<uint8_t>(alpha * 165.0f));
        Vec3 a{pt.pos.x - pt.size, pt.pos.y - pt.size, pt.pos.z};
        Vec3 b{pt.pos.x + pt.size, pt.pos.y - pt.size, pt.pos.z};
        Vec3 c{pt.pos.x + pt.size, pt.pos.y + pt.size, pt.pos.z};
        Vec3 d{pt.pos.x - pt.size, pt.pos.y + pt.size, pt.pos.z};
        emitQuadTCV(g_glowBuf, g_glowN, CAP_GLOW, a, b, c, d, 0, 0, 1, 1, pCol);
    }

    // Precipitation streaks (rain/snow)
    if ((weather.getCurrent() == WEATHER_RAIN || weather.getCurrent() == WEATHER_SNOW) &&
        weather.getStrength() > 0.12f) {
        bool isRain = (weather.getCurrent() == WEATHER_RAIN);
        uint32_t pCol = isRain ? abgr(195, 212, 232, 160) : abgr(244, 248, 255, 210);
        float len = isRain ? 1.15f : 0.24f;
        float slant = isRain ? -0.18f : -0.05f;
        for (int i = 0; i < MAX_PRECIP && g_lineN + 2 <= CAP_LINES; ++i) {
            const PrecipDrop& d = weather.drops[i];
            g_lineBuf[g_lineN++] = {pCol, d.x, d.y, d.z};
            g_lineBuf[g_lineN++] = {pCol, d.x + slant, d.y - len, d.z};
        }
    }

    // ---------- Batched PSP GU Hardware Flush (~8 draw groups total!) ----------
    int draws = 0, verts = 0, tris = 0;

    sceGuEnable(GU_TEXTURE_2D);
    tex.bind(TEX_TERRAIN);  gu.drawTrianglesTCV(g_terrainBuf,  g_terrainN,  draws, verts, tris);
    tex.bind(TEX_SHOULDER); gu.drawTrianglesTCV(g_shoulderBuf, g_shoulderN, draws, verts, tris);
    tex.bind(TEX_ASPHALT);  gu.drawTrianglesTCV(g_roadBuf,     g_roadN,     draws, verts, tris);
    tex.bind(TEX_FOLIAGE);  gu.drawTrianglesTCV(g_foliageBuf,  g_foliageN,  draws, verts, tris);
    tex.bind(TEX_BUILDING); gu.drawTrianglesTCV(g_buildBuf,    g_buildN,    draws, verts, tris);

    sceGuDisable(GU_TEXTURE_2D);
    gu.drawTrianglesCV(g_solidBuf, g_solidN, draws, verts, tris);
    gu.drawLinesCV(g_lineBuf, g_lineN, draws, verts);

    // Translucent glows & shadows without depth write
    sceGuEnable(GU_TEXTURE_2D);
    sceGuDepthMask(GU_TRUE);
    tex.bind(TEX_GLOW);
    gu.drawTrianglesTCV(g_glowBuf, g_glowN, draws, verts, tris);
    sceGuDepthMask(GU_FALSE);

    ioPerf.drawCalls = draws;
    ioPerf.vertices = verts;
    ioPerf.triangles = tris;
    ioPerf.activeProps = activeProps;
    ioPerf.activeEvents = activeEvents;
}

} // namespace ir
