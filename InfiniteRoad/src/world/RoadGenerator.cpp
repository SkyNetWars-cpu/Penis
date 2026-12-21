#include "RoadGenerator.h"
#include <cmath>
#include <cstring>

namespace ir {

static RoadType pickCandidateType(BiomeId biome, Rng& rng) {
    float r = rng.next01();
    if (biome == BIOME_MOUNTAINS || biome == BIOME_CANYON) {
        if (r < 0.22f) return RT_SWITCHBACK;
        if (r < 0.36f) return RT_TUNNEL;
        if (r < 0.50f) return RT_CLIMB;
        if (r < 0.64f) return RT_DESCENT;
        if (r < 0.78f) return RT_SHARP_CURVE;
        if (r < 0.90f) return RT_BRIDGE;
        return RT_S_CURVE;
    }
    if (biome == BIOME_VILLAGE || biome == BIOME_SUBURB) {
        if (r < 0.32f) return RT_TOWN_STREET;
        if (r < 0.54f) return RT_INTERSECTION;
        if (r < 0.68f) return RT_FORK;
        if (r < 0.84f) return RT_GENTLE_CURVE;
        return RT_STRAIGHT;
    }
    if (biome == BIOME_RIVER_VALLEY || biome == BIOME_LAKESIDE) {
        if (r < 0.24f) return RT_BRIDGE;
        if (r < 0.48f) return RT_S_CURVE;
        if (r < 0.70f) return RT_GENTLE_CURVE;
        if (r < 0.86f) return RT_HILLY;
        return RT_STRAIGHT;
    }
    if (biome == BIOME_INDUSTRIAL || biome == BIOME_ABANDONED) {
        if (r < 0.22f) return RT_NARROWING;
        if (r < 0.40f) return RT_DETOUR;
        if (r < 0.58f) return RT_INTERSECTION;
        if (r < 0.76f) return RT_STRAIGHT;
        return RT_GENTLE_CURVE;
    }
    if (r < 0.16f) return RT_STRAIGHT;
    if (r < 0.34f) return RT_GENTLE_CURVE;
    if (r < 0.46f) return RT_S_CURVE;
    if (r < 0.56f) return RT_HILLY;
    if (r < 0.66f) return RT_CLIMB;
    if (r < 0.74f) return RT_DESCENT;
    if (r < 0.82f) return RT_SHARP_CURVE;
    if (r < 0.88f) return RT_BRIDGE;
    if (r < 0.93f) return RT_FORK;
    return RT_NARROWING;
}

void RoadGenerator::planSegment(RoadSegment& seg, uint32_t segId, uint32_t baseSeed,
                                const Vec3& startPos, const Vec3& startTangent, float startHalfW,
                                float cumStartDist, BiomeId prevBiome, BiomeId curBiome,
                                int segmentsInBiome, const BiomeGenerator& biomes,
                                const AntiRepeatSystem& antiRepeat, Rng& rng) const {
    std::memset(&seg, 0, sizeof(seg));
    seg.inUse = true;
    seg.id = segId;
    seg.seed = baseSeed ^ (segId * 2654435761u);
    seg.state = SEG_PARAMS;
    seg.prevBiome = prevBiome;
    seg.biome = curBiome;
    seg.biomeBlend = clampf(static_cast<float>(segmentsInBiome + 1) / 3.0f, 0.0f, 1.0f);
    seg.cumulativeStartDist = cumStartDist;
    seg.startHalfWidth = clampf(startHalfW, 4.2f, 8.0f);

    const BiomeProfile& bp = biomes.get(curBiome);
    seg.surface = bp.defaultSurface;
    seg.hasLamps = bp.hasLamps;

    // Score 6 candidates with AntiRepeatSystem and pick the lowest-penalty combination
    RoadType bestType = RT_STRAIGHT;
    float bestDensity = 0.6f;
    uint32_t bestPal = 0;
    float bestScore = 1e9f;

    for (int i = 0; i < 6; ++i) {
        RoadType rt = (segId < 2) ? RT_STRAIGHT : pickCandidateType(curBiome, rng);
        float dens = clampf(rng.range(0.35f, 1.0f), 0.25f, 1.0f);
        uint32_t pal = rng.nextU32();
        HistoryEntry h{};
        h.biome = curBiome;
        h.roadType = rt;
        h.floraHash = static_cast<uint8_t>((bp.primaryTree * 7 + bp.secondaryTree) & 255);
        h.densityBin = static_cast<uint8_t>(dens * 4.0f);
        h.colorBin = static_cast<uint8_t>(pal & 7u);
        h.infraMask = static_cast<uint8_t>((rt == RT_BRIDGE ? 1 : 0) | (rt == RT_TUNNEL ? 2 : 0) |
                                           (rt == RT_INTERSECTION ? 4 : 0) | (bp.hasLamps ? 8 : 0));
        h.weather = seg.localWeather;
        h.eventType = EV_NONE;
        float sc = antiRepeat.scorePenalty(h) + rng.range(0.0f, 0.8f);
        if (sc < bestScore) {
            bestScore = sc;
            bestType = rt;
            bestDensity = dens;
            bestPal = pal;
        }
    }

    seg.roadType = bestType;
    seg.propDensity = bestDensity;
    seg.paletteHash = bestPal;
    seg.isBridge = (bestType == RT_BRIDGE);
    seg.isTunnel = (bestType == RT_TUNNEL);
    seg.hasCrossroad = (bestType == RT_INTERSECTION);
    seg.hasFork = (bestType == RT_FORK);
    seg.hasGuardrail = seg.isBridge || bestType == RT_SWITCHBACK || bestType == RT_SHARP_CURVE ||
                       curBiome == BIOME_MOUNTAINS || curBiome == BIOME_CANYON;
    if (seg.isBridge || seg.isTunnel) seg.surface = SURF_CONCRETE;

    // Target road width transitions smoothly (narrowing/town/highway)
    float targetHalfW = bp.preferredWidth * 0.5f;
    if (bestType == RT_NARROWING || bestType == RT_DETOUR) targetHalfW = 4.5f;
    if (bestType == RT_BRIDGE) targetHalfW = 5.2f;
    if (bestType == RT_TUNNEL) targetHalfW = 5.0f;
    seg.endHalfWidth = clampf(lerpf(seg.startHalfWidth, targetHalfW, 0.65f), 4.3f, 7.2f);

    // Exact C1-continuous Cubic Bezier construction from startPos + startTangent
    Vec3 fwd = vnorm({startTangent.x, 0.0f, startTangent.z});
    Vec3 right = {fwd.z, 0.0f, -fwd.x};
    seg.p0 = startPos;
    seg.startTangent = vnorm(startTangent);

    float segLen = rng.range(160.0f, 225.0f);
    float yawDelta = 0.0f;
    float latShift = 0.0f;
    float dy = 0.0f;
    float sideDir = (rng.next01() < 0.5f) ? -1.0f : 1.0f;

    switch (bestType) {
        case RT_STRAIGHT:      yawDelta = rng.range(-0.04f, 0.04f); dy = rng.range(-1.5f, 1.5f); break;
        case RT_GENTLE_CURVE:  yawDelta = sideDir * rng.range(0.18f, 0.34f); dy = rng.range(-3.0f, 3.0f); break;
        case RT_SHARP_CURVE:   yawDelta = sideDir * rng.range(0.42f, 0.58f); dy = rng.range(-3.0f, 4.0f); break;
        case RT_S_CURVE:       yawDelta = sideDir * rng.range(-0.10f, 0.10f); latShift = sideDir * rng.range(24.0f, 42.0f); break;
        case RT_SWITCHBACK:    yawDelta = sideDir * rng.range(0.55f, 0.72f); dy = rng.range(5.0f, 12.0f); segLen = 195.0f; break;
        case RT_CLIMB:         yawDelta = rng.range(-0.12f, 0.12f); dy = rng.range(7.0f, 15.0f); break;
        case RT_DESCENT:       yawDelta = rng.range(-0.12f, 0.12f); dy = rng.range(-13.0f, -6.0f); break;
        case RT_HILLY:         yawDelta = rng.range(-0.14f, 0.14f); dy = rng.range(-4.0f, 4.0f); break;
        case RT_BRIDGE:        yawDelta = rng.range(-0.05f, 0.05f); dy = 0.0f; segLen = 175.0f; break;
        case RT_TUNNEL:        yawDelta = rng.range(-0.06f, 0.06f); dy = rng.range(-2.0f, 2.0f); segLen = 165.0f; break;
        case RT_DETOUR:        latShift = sideDir * rng.range(18.0f, 26.0f); yawDelta = 0.0f; break;
        default:               yawDelta = rng.range(-0.12f, 0.12f); dy = rng.range(-2.0f, 2.0f); break;
    }

    // Clamp global height safely so mountains/descents stay believable (-18 m .. +65 m)
    float targetY = clampf(startPos.y + dy, -16.0f, 62.0f);
    dy = targetY - startPos.y;
    float baseYaw = std::atan2(fwd.x, fwd.z);
    float endYaw = baseYaw + yawDelta;
    // Keep heading within gentle forward corridor (-1.1..+1.1 rad) so world never self-intersects!
    endYaw = clampf(endYaw, -1.05f, 1.05f);
    Vec3 endFwd = {std::sin(endYaw), 0.0f, std::cos(endYaw)};
    float endSlopeY = clampf(dy / segLen * 0.45f, -0.09f, 0.09f);
    seg.endTangent = vnorm({endFwd.x, endSlopeY, endFwd.z});

    // Compute p3 with smooth curve arc + optional lateral shift (S-curve / detour)
    Vec3 chordDir = vnorm(vadd(fwd, endFwd));
    seg.p3 = vadd(startPos, vmul(chordDir, segLen));
    seg.p3 = vadd(seg.p3, vmul(right, latShift));
    seg.p3.y = targetY;

    float h1 = segLen * (bestType == RT_S_CURVE ? 0.42f : 0.34f);
    float h2 = segLen * (bestType == RT_S_CURVE ? 0.42f : 0.34f);
    seg.p1 = vadd(seg.p0, vmul(seg.startTangent, h1));
    seg.p2 = vsub(seg.p3, vmul(seg.endTangent, h2));

    if (bestType == RT_S_CURVE || bestType == RT_DETOUR) {
        seg.p1 = vadd(seg.p1, vmul(right, latShift * 0.58f));
        seg.p2 = vsub(seg.p2, vmul(right, latShift * 0.58f));
    }
    if (bestType == RT_HILLY) {
        seg.p1.y += 8.0f;
        seg.p2.y -= 6.0f;
    }
    if (bestType == RT_BRIDGE) {
        seg.p1.y = startPos.y + 2.5f;
        seg.p2.y = targetY + 2.5f;
    }

    seg.length = segLen;
}

void RoadGenerator::buildGeometry(RoadSegment& seg, const BiomeGenerator& biomes) const {
    const BiomeProfile& bp = biomes.get(seg.biome);
    float accum = 0.0f;
    float maxCurv = 0.0f;
    float maxSlope = 0.0f;
    Vec3 prevPos = seg.p0;
    Vec3 prevTan = seg.startTangent;

    for (int i = 0; i < SEG_SAMPLES; ++i) {
        float t = static_cast<float>(i) / static_cast<float>(SEG_SAMPLES - 1);
        Vec3 pos = bezierPos(seg.p0, seg.p1, seg.p2, seg.p3, t);
        Vec3 tan = vnorm(bezierDeriv(seg.p0, seg.p1, seg.p2, seg.p3, t));

        // Guarantee EXACT C0/C1 continuity at endpoints
        if (i == 0) {
            pos = seg.p0;
            tan = seg.startTangent;
        } else if (i == SEG_SAMPLES - 1) {
            pos = seg.p3;
            tan = seg.endTangent;
        }

        if (i > 0) {
            accum += vlen(vsub(pos, prevPos));
            float yawA = std::atan2(prevTan.x, prevTan.z);
            float yawB = std::atan2(tan.x, tan.z);
            float dYaw = std::fabs(angleDiff(yawA, yawB));
            if (dYaw > maxCurv) maxCurv = dYaw;
        }
        float slope = std::fabs(tan.y);
        if (slope > maxSlope) maxSlope = slope;

        Vec3 horiz = vnorm({tan.x, 0.0f, tan.z});
        Vec3 right = {horiz.z, 0.0f, -horiz.x};

        RoadSample& s = seg.samples[i];
        s.pos = pos;
        s.tangent = tan;
        s.right = right;
        s.halfWidth = lerpf(seg.startHalfWidth, seg.endHalfWidth, smoothstep01(t));
        // Subtle superelevation banking on curves
        float signedTurn = (i > 0) ? angleDiff(std::atan2(prevTan.x, prevTan.z), std::atan2(tan.x, tan.z)) : 0.0f;
        s.bank = clampf(signedTurn * 0.4f, -0.06f, 0.06f);
        s.distFromSegStart = accum;
        // Subtle deterministic road bumpiness for live 4-wheel suspension response
        float rough = (seg.surface == SURF_GRAVEL || seg.surface == SURF_COBBLESTONE) ? 0.14f :
                      (bp.id == BIOME_ABANDONED) ? 0.11f : 0.03f;
        s.bump = (valueNoise2D(pos.x * 0.14f, pos.z * 0.14f, seg.seed) - 0.5f) * rough;

        prevPos = pos;
        prevTan = tan;
    }

    seg.length = accum;
    seg.curvatureMax = maxCurv;
    seg.slopeMax = maxSlope;
    seg.state = SEG_PROPS;
}

void RoadGenerator::buildFallback(RoadSegment& seg, uint32_t segId, const Vec3& startPos,
                                  const Vec3& startTangent, float startHalfW, float cumStartDist,
                                  BiomeId biome, const BiomeGenerator& biomes) const {
    std::memset(&seg, 0, sizeof(seg));
    seg.inUse = true;
    seg.isFallback = true;
    seg.id = segId;
    seg.biome = biome;
    seg.prevBiome = biome;
    seg.biomeBlend = 1.0f;
    seg.roadType = RT_STRAIGHT;
    seg.surface = biomes.get(biome).defaultSurface;
    seg.cumulativeStartDist = cumStartDist;
    seg.startHalfWidth = startHalfW;
    seg.endHalfWidth = startHalfW;
    seg.p0 = startPos;
    seg.startTangent = vnorm(startTangent);
    seg.endTangent = vnorm({startTangent.x, 0.0f, startTangent.z});
    seg.p3 = vadd(startPos, vmul(seg.endTangent, 170.0f));
    seg.p1 = vadd(seg.p0, vmul(seg.startTangent, 56.0f));
    seg.p2 = vsub(seg.p3, vmul(seg.endTangent, 56.0f));
    buildGeometry(seg, biomes);
    seg.state = SEG_ACTIVE;
}

} // namespace ir
