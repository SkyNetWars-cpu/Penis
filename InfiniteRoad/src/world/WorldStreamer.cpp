#include "WorldStreamer.h"
#include <algorithm>
#include <cstring>

namespace ir {

void WorldStreamer::init(uint32_t worldSeed) {
    worldSeed_ = worldSeed ? worldSeed : 20261221u;
    rng_ = Rng(worldSeed_);
    biomes_.init();
    antiRepeat_.reset();
    eventGen_.reset();
    std::memset(pool, 0, sizeof(pool));

    nextSegId_ = 0;
    originOffsetX = 0.0;
    originOffsetZ = 0.0;
    frontierPos_ = {0.0f, 0.0f, -120.0f};
    frontierTangent_ = {0.0f, 0.0f, 1.0f};
    frontierHalfW_ = 5.5f;
    frontierCumDist_ = -120.0f;
    currentBiome_ = BIOME_CONIFEROUS_FOREST;
    prevBiome_ = BIOME_CONIFEROUS_FOREST;
    segmentsInBiome_ = 0;
    currentWeatherHold_ = 0;

    // Pre-build initial visible horizon immediately (only happens once at startup!)
    for (int i = 0; i < SEGMENTS_AHEAD; ++i) {
        spawnNextSegment(true);
    }
}

int WorldStreamer::allocFreeSlot() const {
    for (int i = 0; i < MAX_ACTIVE_SEGMENTS; ++i) {
        if (!pool[i].inUse) return i;
    }
    return -1;
}

void WorldStreamer::advanceSegmentFSM(RoadSegment& seg) {
    switch (seg.state) {
        case SEG_PLANNING:
            seg.state = SEG_PARAMS;
            break;
        case SEG_PARAMS:
            seg.state = SEG_GEOMETRY;
            break;
        case SEG_GEOMETRY:
            roadGen_.buildGeometry(seg, biomes_);
            terrainGen_.populateSegmentTerrain(seg, biomes_);
            seg.state = SEG_PROPS;
            break;
        case SEG_PROPS: {
            Rng segRng(seg.seed ^ 0x9E3779B9u);
            envGen_.populateProps(seg, biomes_, segRng);
            seg.state = SEG_COLLISION;
            break;
        }
        case SEG_COLLISION: {
            Rng evRng(seg.seed ^ 0x85EBCA6Bu);
            eventGen_.maybeSpawnEvent(seg, evRng);
            seg.state = SEG_RENDER_PREP;
            break;
        }
        case SEG_RENDER_PREP: {
            meshBuilder_.finalizeSegment(seg);
            HistoryEntry h{};
            const BiomeProfile& bp = biomes_.get(seg.biome);
            h.biome = seg.biome;
            h.roadType = seg.roadType;
            h.floraHash = static_cast<uint8_t>((bp.primaryTree * 7 + bp.secondaryTree) & 255);
            h.densityBin = static_cast<uint8_t>(seg.propDensity * 4.0f);
            h.colorBin = static_cast<uint8_t>(seg.paletteHash & 7u);
            h.infraMask = static_cast<uint8_t>((seg.isBridge ? 1 : 0) | (seg.isTunnel ? 2 : 0) |
                                               (seg.hasCrossroad ? 4 : 0) | (seg.hasLamps ? 8 : 0));
            h.weather = seg.localWeather;
            h.eventType = seg.eventType;
            antiRepeat_.record(h);
            seg.state = SEG_ACTIVE;
            break;
        }
        default:
            break;
    }
}

void WorldStreamer::spawnNextSegment(bool immediate) {
    int slot = allocFreeSlot();
    if (slot < 0) return;

    BiomeId nextB = biomes_.pickNextBiome(currentBiome_, segmentsInBiome_, rng_);
    if (nextB != currentBiome_) {
        prevBiome_ = currentBiome_;
        currentBiome_ = nextB;
        segmentsInBiome_ = 0;
    } else {
        segmentsInBiome_++;
    }

    RoadSegment& seg = pool[slot];
    roadGen_.planSegment(seg, nextSegId_, worldSeed_,
                         frontierPos_, frontierTangent_, frontierHalfW_,
                         frontierCumDist_, prevBiome_, currentBiome_,
                         segmentsInBiome_, biomes_, antiRepeat_, rng_);

    WeatherKind w = biomes_.rollWeatherForBiome(currentBiome_, static_cast<WeatherKind>(currentWeatherHold_), rng_);
    seg.localWeather = w;
    currentWeatherHold_ = static_cast<int>(w);

    if (immediate) {
        while (seg.state != SEG_ACTIVE) advanceSegmentFSM(seg);
    } else {
        // Compute geometry once so frontier stays continuously linked immediately
        roadGen_.buildGeometry(seg, biomes_);
        terrainGen_.populateSegmentTerrain(seg, biomes_);
        seg.state = SEG_PROPS;
    }

    // Advance frontier strictly from exact Bezier endpoint for guaranteed C1 continuity!
    frontierPos_ = seg.p3;
    frontierTangent_ = seg.endTangent;
    frontierHalfW_ = seg.endHalfWidth;
    frontierCumDist_ += seg.length;
    nextSegId_++;
}

void WorldStreamer::recycleOldSegments(float playerTripDist) {
    float dropDist = playerTripDist - 520.0f;
    for (int i = 0; i < MAX_ACTIVE_SEGMENTS; ++i) {
        RoadSegment& s = pool[i];
        if (!s.inUse) continue;
        if (s.cumulativeStartDist + s.length < dropDist) {
            s.inUse = false;
            s.state = SEG_FREE;
        }
    }
}

void WorldStreamer::update(const Vec3& playerPos, float playerTripDist, float dt) {
    (void)playerPos;
    eventGen_.update(dt);
    recycleOldSegments(playerTripDist);

    // Progress at most 1 non-blocking FSM stage per frame across pending segments (zero hitching!)
    int workBudget = 2;
    for (int i = 0; i < MAX_ACTIVE_SEGMENTS && workBudget > 0; ++i) {
        RoadSegment& s = pool[i];
        if (s.inUse && s.state != SEG_ACTIVE && s.state != SEG_FREE) {
            advanceSegmentFSM(s);
            workBudget--;
        }
    }

    // Keep frontier well ahead of player (~2.7 km)
    if (frontierCumDist_ - playerTripDist < 2400.0f && allocFreeSlot() >= 0) {
        spawnNextSegment(false);
    }

    // Safety net: if player ever approaches end of active road, immediately drop a fallback straight!
    if (frontierCumDist_ - playerTripDist < 320.0f) {
        int slot = allocFreeSlot();
        if (slot >= 0) {
            RoadSegment& seg = pool[slot];
            roadGen_.buildFallback(seg, nextSegId_, frontierPos_, frontierTangent_,
                                   frontierHalfW_, frontierCumDist_, currentBiome_, biomes_);
            meshBuilder_.finalizeSegment(seg);
            frontierPos_ = seg.p3;
            frontierTangent_ = seg.endTangent;
            frontierHalfW_ = seg.endHalfWidth;
            frontierCumDist_ += seg.length;
            nextSegId_++;
        }
    }
}

void WorldStreamer::shiftOrigin(float dx, float dz) {
    originOffsetX += static_cast<double>(dx);
    originOffsetZ += static_cast<double>(dz);
    frontierPos_.x -= dx;
    frontierPos_.z -= dz;

    for (int i = 0; i < MAX_ACTIVE_SEGMENTS; ++i) {
        RoadSegment& s = pool[i];
        if (!s.inUse) continue;
        s.p0.x -= dx; s.p0.z -= dz;
        s.p1.x -= dx; s.p1.z -= dz;
        s.p2.x -= dx; s.p2.z -= dz;
        s.p3.x -= dx; s.p3.z -= dz;
        s.bboxMin.x -= dx; s.bboxMin.z -= dz;
        s.bboxMax.x -= dx; s.bboxMax.z -= dz;
        for (int k = 0; k < SEG_SAMPLES; ++k) {
            s.samples[k].pos.x -= dx;
            s.samples[k].pos.z -= dz;
        }
        for (int k = 0; k < s.propCount; ++k) {
            s.props[k].pos.x -= dx;
            s.props[k].pos.z -= dz;
        }
        if (s.event.active) {
            s.event.pos.x -= dx;
            s.event.pos.z -= dz;
        }
    }
}

RoadQueryResult WorldStreamer::queryClosest(const Vec3& pos) const {
    RoadQueryResult best{};
    float bestD2 = 1e18f;

    for (int i = 0; i < MAX_ACTIVE_SEGMENTS; ++i) {
        const RoadSegment& seg = pool[i];
        if (!seg.inUse || seg.state == SEG_FREE || seg.state == SEG_PLANNING || seg.state == SEG_PARAMS) continue;

        // Active segments have finalized bounds. If the point-to-AABB lower
        // bound already exceeds the best road sample, skip all 12 intervals.
        // Pending segments are intentionally scanned because their bounds
        // are not finalized until SEG_RENDER_PREP.
        if (seg.state == SEG_ACTIVE) {
            const float dx = std::max(0.0f,
                std::max(seg.bboxMin.x - pos.x, pos.x - seg.bboxMax.x));
            const float dz = std::max(0.0f,
                std::max(seg.bboxMin.z - pos.z, pos.z - seg.bboxMax.z));
            if (dx * dx + dz * dz >= bestD2) continue;
        }

        for (int k = 0; k < SEG_SAMPLES - 1; ++k) {
            const RoadSample& a = seg.samples[k];
            const RoadSample& b = seg.samples[k + 1];
            float dx = b.pos.x - a.pos.x;
            float dz = b.pos.z - a.pos.z;
            float len2 = dx * dx + dz * dz;
            float t = (len2 > 1e-4f) ? clampf(((pos.x - a.pos.x) * dx + (pos.z - a.pos.z) * dz) / len2, 0.0f, 1.0f) : 0.0f;
            Vec3 c = vlerp(a.pos, b.pos, t);
            float d2 = vlenSqXZ(pos, c);
            if (d2 < bestD2) {
                bestD2 = d2;
                best.valid = true;
                best.segPoolIdx = i;
                best.sampleIdx = k;
                best.roadCenter = c;
                best.tangent = vnorm(vlerp(a.tangent, b.tangent, t));
                best.right = vnorm(vlerp(a.right, b.right, t));
                best.signedLat = (pos.x - c.x) * best.right.x + (pos.z - c.z) * best.right.z;
                best.halfWidth = lerpf(a.halfWidth, b.halfWidth, t);
                best.roadY = c.y;
                float terrEdge = (best.signedLat >= 0.0f)
                    ? lerpf(a.rightTerrainY, b.rightTerrainY, t)
                    : lerpf(a.leftTerrainY, b.leftTerrainY, t);
                float offBlend = clampf((std::fabs(best.signedLat) - best.halfWidth) / 22.0f, 0.0f, 1.0f);
                best.terrainY = lerpf(c.y, terrEdge, offBlend);
                best.distAlongTrip = seg.cumulativeStartDist + lerpf(a.distFromSegStart, b.distFromSegStart, t);
                best.curvature = seg.curvatureMax;
                best.bump = lerpf(a.bump, b.bump, t);
                best.biome = seg.biome;
                best.surface = seg.surface;
                best.isBridge = seg.isBridge;
                best.isTunnel = seg.isTunnel;
            }
        }
    }
    return best;
}

RoadQueryResult WorldStreamer::queryAtDistance(float tripDist) const {
    RoadQueryResult res{};
    for (int i = 0; i < MAX_ACTIVE_SEGMENTS; ++i) {
        const RoadSegment& seg = pool[i];
        if (!seg.inUse || seg.state == SEG_FREE || seg.state == SEG_PLANNING || seg.state == SEG_PARAMS) continue;
        if (tripDist >= seg.cumulativeStartDist && tripDist <= seg.cumulativeStartDist + seg.length) {
            float local = tripDist - seg.cumulativeStartDist;
            for (int k = 0; k < SEG_SAMPLES - 1; ++k) {
                const RoadSample& a = seg.samples[k];
                const RoadSample& b = seg.samples[k + 1];
                if (local >= a.distFromSegStart && local <= b.distFromSegStart) {
                    float span = b.distFromSegStart - a.distFromSegStart;
                    float t = (span > 1e-4f) ? clampf((local - a.distFromSegStart) / span, 0.0f, 1.0f) : 0.0f;
                    res.valid = true;
                    res.segPoolIdx = i;
                    res.sampleIdx = k;
                    res.roadCenter = vlerp(a.pos, b.pos, t);
                    res.tangent = vnorm(vlerp(a.tangent, b.tangent, t));
                    res.right = vnorm(vlerp(a.right, b.right, t));
                    res.halfWidth = lerpf(a.halfWidth, b.halfWidth, t);
                    res.roadY = res.roadCenter.y;
                    res.terrainY = res.roadY;
                    res.distAlongTrip = tripDist;
                    res.curvature = seg.curvatureMax;
                    res.biome = seg.biome;
                    res.surface = seg.surface;
                    res.isBridge = seg.isBridge;
                    res.isTunnel = seg.isTunnel;
                    return res;
                }
            }
        }
    }
    return res;
}

const RoadSegment* WorldStreamer::getSegment(int poolIdx) const {
    if (poolIdx < 0 || poolIdx >= MAX_ACTIVE_SEGMENTS || !pool[poolIdx].inUse) return nullptr;
    return &pool[poolIdx];
}

int WorldStreamer::getActiveCount() const {
    int c = 0;
    for (int i = 0; i < MAX_ACTIVE_SEGMENTS; ++i) {
        if (pool[i].inUse && pool[i].state == SEG_ACTIVE) c++;
    }
    return c;
}

} // namespace ir
