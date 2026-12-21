#include "EnvironmentGenerator.h"
#include "../core/Math.h"

namespace ir {

static void addProp(RoadSegment& seg, PropType type, const Vec3& pos, float yaw, float scale,
                    uint32_t col, uint32_t col2) {
    if (seg.propCount >= MAX_SEG_PROPS) return;
    seg.props[seg.propCount++] = {true, type, pos, yaw, scale, col, col2, 0};
}

void EnvironmentGenerator::populateProps(RoadSegment& seg, const BiomeGenerator& biomes, Rng& rng) const {
    seg.propCount = 0;
    const BiomeProfile& bp = biomes.get(seg.biome);

    // Streetlamps along town/suburb/industrial/bridge/tunnel segments
    if (seg.hasLamps || seg.isBridge || seg.isTunnel) {
        for (int i = 1; i < SEG_SAMPLES - 1; i += 2) {
            const RoadSample& s = seg.samples[i];
            float side = ((i / 2) & 1) ? 1.0f : -1.0f;
            Vec3 p = vadd(s.pos, vmul(s.right, side * (s.halfWidth + 2.2f)));
            addProp(seg, PROP_STREET_LAMP, p, std::atan2(s.tangent.x, s.tangent.z), 1.0f,
                    abgr(82, 88, 96), abgr(255, 224, 152));
        }
    }

    // Power poles on open countryside/desert/steppe stretches
    if (!seg.isBridge && !seg.isTunnel && (seg.biome == BIOME_PLAINS || seg.biome == BIOME_DRY_STEPPE ||
        seg.biome == BIOME_FARMLAND || seg.biome == BIOME_SEMI_DESERT)) {
        for (int i = 1; i < SEG_SAMPLES - 1; i += 3) {
            const RoadSample& s = seg.samples[i];
            Vec3 p = vadd(s.pos, vmul(s.right, s.halfWidth + 7.5f));
            p.y = lerpf(s.pos.y, s.rightTerrainY, 0.3f);
            addProp(seg, PROP_POWER_POLE, p, std::atan2(s.tangent.x, s.tangent.z), 1.0f,
                    abgr(108, 90, 72), abgr(170, 174, 180));
        }
    }

    // Rare roadside infrastructure landmarks (gas station, motel, cafe, bus stop, billboard, barn)
    if (!seg.isBridge && !seg.isTunnel && seg.propCount < MAX_SEG_PROPS - 2) {
        const RoadSample& mid = seg.samples[SEG_SAMPLES / 2];
        float side = (rng.next01() < 0.5f) ? -1.0f : 1.0f;
        float yaw = std::atan2(mid.tangent.x, mid.tangent.z);
        float baseTerrY = (side > 0.0f) ? mid.rightTerrainY : mid.leftTerrainY;
        float roll = rng.next01();
        if (roll < 0.14f) {
            Vec3 p = vadd(mid.pos, vmul(mid.right, side * (mid.halfWidth + 13.0f)));
            p.y = lerpf(mid.pos.y, baseTerrY, 0.25f);
            addProp(seg, PROP_GAS_STATION, p, yaw, 1.0f, abgr(235, 168, 42), abgr(238, 240, 244));
        } else if (roll < 0.26f) {
            Vec3 p = vadd(mid.pos, vmul(mid.right, side * (mid.halfWidth + 12.0f)));
            p.y = lerpf(mid.pos.y, baseTerrY, 0.25f);
            addProp(seg, PROP_CAFE, p, yaw, 1.0f, abgr(188, 92, 64), abgr(240, 214, 178));
        } else if (roll < 0.36f && (seg.biome == BIOME_SUBURB || seg.biome == BIOME_VILLAGE || seg.biome == BIOME_SEMI_DESERT)) {
            Vec3 p = vadd(mid.pos, vmul(mid.right, side * (mid.halfWidth + 14.0f)));
            p.y = lerpf(mid.pos.y, baseTerrY, 0.25f);
            addProp(seg, PROP_MOTEL, p, yaw, 1.0f, abgr(126, 152, 178), abgr(236, 98, 72));
        } else if (roll < 0.50f && seg.biome == BIOME_FARMLAND) {
            Vec3 p = vadd(mid.pos, vmul(mid.right, side * (mid.halfWidth + 16.0f)));
            p.y = lerpf(mid.pos.y, baseTerrY, 0.45f);
            addProp(seg, PROP_FARM_BARN, p, yaw, 1.1f, abgr(162, 54, 48), abgr(228, 224, 214));
        } else if (roll < 0.62f && seg.biome == BIOME_INDUSTRIAL) {
            Vec3 p = vadd(mid.pos, vmul(mid.right, side * (mid.halfWidth + 16.0f)));
            p.y = lerpf(mid.pos.y, baseTerrY, 0.35f);
            addProp(seg, PROP_HANGAR, p, yaw, 1.15f, abgr(132, 140, 150), abgr(92, 98, 106));
        } else if (roll < 0.78f) {
            Vec3 p = vadd(mid.pos, vmul(mid.right, side * (mid.halfWidth + 9.0f)));
            p.y = lerpf(mid.pos.y, baseTerrY, 0.2f);
            addProp(seg, PROP_BILLBOARD, p, yaw, 1.0f, abgr(48, 128, 198), abgr(244, 200, 66));
        }
    }

    // Curve warning signs on sharp bends
    if (seg.curvatureMax > 0.08f && !seg.isTunnel) {
        const RoadSample& s = seg.samples[3];
        Vec3 p = vadd(s.pos, vmul(s.right, -(s.halfWidth + 2.6f)));
        addProp(seg, PROP_ROAD_SIGN, p, std::atan2(s.tangent.x, s.tangent.z), 1.0f,
                abgr(245, 196, 36), abgr(32, 34, 38));
    }

    if (seg.isBridge || seg.isTunnel) return; // Don't spawn trees onto bridge deck or inside tunnel!

    // Populate natural multi-layer roadside scenery conforming strictly to terrain heights
    for (int i = 1; i < SEG_SAMPLES - 1 && seg.propCount < MAX_SEG_PROPS; ++i) {
        const RoadSample& s = seg.samples[i];
        float yaw = std::atan2(s.tangent.x, s.tangent.z);

        for (int sideI = -1; sideI <= 1; sideI += 2) {
            if (seg.propCount >= MAX_SEG_PROPS) break;
            float side = static_cast<float>(sideI);
            float terrY = (side > 0.0f) ? s.rightTerrainY : s.leftTerrainY;
            float r = rng.next01();
            if (r > seg.propDensity * 0.92f) continue;

            float off = s.halfWidth + rng.range(7.0f, 23.0f);
            float blendT = clampf((off - s.halfWidth) / 24.0f, 0.0f, 1.0f);
            Vec3 p = vadd(s.pos, vmul(s.right, side * off));
            p.y = lerpf(s.pos.y, terrY, blendT);

            float roll = rng.next01();
            if (roll < bp.buildingDensity * 0.35f && off > s.halfWidth + 11.0f) {
                PropType bType = (seg.biome == BIOME_INDUSTRIAL) ? PROP_HANGAR :
                                 (seg.biome == BIOME_VILLAGE && rng.next01() < 0.35f) ? PROP_SHOP :
                                 (seg.biome == BIOME_SUBURB && rng.next01() < 0.25f) ? PROP_BUS_STOP : PROP_HOUSE;
                uint32_t walls[4] = {abgr(218, 212, 198), abgr(198, 178, 152), abgr(182, 196, 210), abgr(212, 184, 172)};
                uint32_t roofs[4] = {abgr(142, 62, 52), abgr(72, 82, 94), abgr(126, 86, 56), abgr(64, 96, 86)};
                addProp(seg, bType, p, yaw + rng.range(-0.08f, 0.08f), rng.range(0.85f, 1.25f),
                        walls[rng.rangeInt(0, 3)], roofs[rng.rangeInt(0, 3)]);
            } else if (roll < bp.buildingDensity * 0.35f + bp.rockDensity * 0.42f) {
                PropType rType = (off > s.halfWidth + 15.0f && rng.next01() < 0.42f) ? PROP_CLIFF : PROP_ROCK;
                addProp(seg, rType, p, rng.range(0.0f, TWO_PI_F), rng.range(0.8f, 1.65f),
                        bp.cliffColor, shadeColor(bp.cliffColor, 0.78f));
            } else if (roll < bp.buildingDensity * 0.35f + bp.rockDensity * 0.42f + bp.treeDensity * 0.75f) {
                PropType tree = (rng.next01() < 0.65f) ? bp.primaryTree : bp.secondaryTree;
                uint32_t fCol = (rng.next01() < 0.5f) ? bp.foliageA : bp.foliageB;
                addProp(seg, tree, p, rng.range(0.0f, TWO_PI_F), rng.range(0.75f, 1.45f),
                        fCol, abgr(92, 64, 42));
            } else {
                PropType small = (rng.next01() < 0.45f) ? PROP_BUSH :
                                 (rng.next01() < 0.80f) ? PROP_GRASS_TUFT : PROP_FENCE;
                addProp(seg, small, p, yaw + rng.range(-0.4f, 0.4f), rng.range(0.8f, 1.3f),
                        bp.foliageA, abgr(126, 98, 68));
            }
        }
    }
}

} // namespace ir
