#include "EventGenerator.h"
#include "../core/Math.h"
#include <cstring>

namespace ir {

void EventGenerator::reset() {
    std::memset(cooldownPerType_, 0, sizeof(cooldownPerType_));
    lastEvent_ = EV_NONE;
}

void EventGenerator::update(float dt) {
    for (int i = 0; i < EV_COUNT; ++i) {
        if (cooldownPerType_[i] > 0.0f) {
            cooldownPerType_[i] -= dt;
            if (cooldownPerType_[i] < 0.0f) cooldownPerType_[i] = 0.0f;
        }
    }
}

EventType EventGenerator::maybeSpawnEvent(RoadSegment& seg, Rng& rng) {
    seg.event = {};
    seg.eventType = EV_NONE;
    if (seg.id < 3 || seg.isTunnel || rng.next01() > 0.28f) return EV_NONE;

    // Pick a ready event type that isn't identical to the previous event
    EventType chosen = EV_NONE;
    for (int tries = 0; tries < 8; ++tries) {
        EventType cand = static_cast<EventType>(rng.rangeInt(1, EV_COUNT - 1));
        if (cand == lastEvent_ || cooldownPerType_[cand] > 0.0f) continue;
        // Animals appear outside heavy industrial/town segments
        if (cand == EV_ANIMALS && (seg.biome == BIOME_INDUSTRIAL || seg.biome == BIOME_SUBURB)) continue;
        chosen = cand;
        break;
    }
    if (chosen == EV_NONE) return EV_NONE;

    int idx = rng.rangeInt(3, SEG_SAMPLES - 4);
    const RoadSample& s = seg.samples[idx];
    float side = (rng.next01() < 0.5f) ? 1.0f : -1.0f;
    bool blocks = (chosen == EV_ACCIDENT || chosen == EV_ROADWORKS ||
                   chosen == EV_BLOCKED_LANE || chosen == EV_FALLEN_OBJECT || chosen == EV_BREAKDOWN);
    float laneOff = side * (blocks ? (s.halfWidth * 0.44f) : (s.halfWidth + 2.8f));

    RoadEvent& ev = seg.event;
    ev.active = true;
    ev.type = chosen;
    ev.segId = seg.id;
    ev.sPos = s.distFromSegStart;
    ev.laneOff = laneOff;
    ev.pos = vadd(s.pos, vmul(s.right, laneOff));
    ev.yaw = std::atan2(s.tangent.x, s.tangent.z);
    ev.duration = rng.range(45.0f, 90.0f);
    ev.remaining = ev.duration;
    ev.blocksLane = blocks;
    switch (chosen) {
        case EV_ACCIDENT:      ev.color = abgr(239, 68, 68); break;
        case EV_ROADWORKS:     ev.color = abgr(249, 115, 22); break;
        case EV_POLICE_PATROL: ev.color = abgr(59, 130, 246); break;
        case EV_AMBULANCE:     ev.color = abgr(248, 250, 252); break;
        case EV_HAZARD_CARGO:  ev.color = abgr(250, 204, 21); break;
        case EV_ANIMALS:       ev.color = abgr(162, 118, 76); break;
        default:               ev.color = abgr(234, 179, 8); break;
    }

    seg.eventType = chosen;
    cooldownPerType_[chosen] = 65.0f;
    lastEvent_ = chosen;
    return chosen;
}

} // namespace ir
