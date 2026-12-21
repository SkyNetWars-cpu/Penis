#include "EventSystem.h"
#include <cstring>

namespace ac {

void EventSystem::init() {
    std::memset(events, 0, sizeof(events));
    spawnTimer = 14.0f;
}

bool EventSystem::update(float dt, float simTime, RoadNetwork& net, TrafficManager& traffic,
                         const NavigationSystem& nav, PedestrianManager& peds, FastRng& rng,
                         CityEvent& outSpawned) {
    for (int i = 0; i < MAX_EVENTS; ++i) {
        CityEvent& ev = events[i];
        if (!ev.active) continue;
        ev.remaining -= dt;
        if (ev.remaining <= 0.0f) {
            ev.active = false;
            if (ev.vehicleIdx >= 0 && ev.vehicleIdx < traffic.count) {
                Vehicle& v = traffic.vehicles[ev.vehicleIdx];
                if (!v.isPlayerTaxi) {
                    v.incident = INC_NORMAL;
                    v.blinker = 0;
                    if (v.kind == VK_AMBULANCE || v.kind == VK_FIRE) v.sirenActive = false;
                }
            }
        }
    }

    spawnTimer -= dt;
    if (spawnTimer <= 0.0f && getActiveCount() < 2) {
        EventKind kinds[7] = {EV_ACCIDENT, EV_ROADWORKS, EV_AMBULANCE, EV_FIRE, EV_BREAKDOWN, EV_POLICE_STOP, EV_BUS_CROWD};
        EventKind k = kinds[rng.rangeInt(0, 6)];
        spawnTimer = rng.range(36.0f, 56.0f);
        return trigger(k, simTime, net, traffic, nav, peds, rng, outSpawned);
    }
    return false;
}

bool EventSystem::trigger(EventKind kind, float simTime, RoadNetwork& net, TrafficManager& traffic,
                          const NavigationSystem& nav, PedestrianManager& peds, FastRng& rng,
                          CityEvent& outSpawned) {
    int slot = -1;
    for (int i = 0; i < MAX_EVENTS; ++i) {
        if (!events[i].active) { slot = i; break; }
    }
    if (slot < 0) return false;

    CityEvent& ev = events[slot];
    std::memset(&ev, 0, sizeof(ev));
    ev.active = true;
    ev.kind = kind;
    ev.edgeId = -1;
    ev.vehicleIdx = -1;

    if (kind == EV_ACCIDENT || kind == EV_BREAKDOWN || kind == EV_POLICE_STOP) {
        int vIdx = -1;
        for (int tries = 0; tries < 20; ++tries) {
            int i = rng.rangeInt(1, traffic.count - 1);
            const Vehicle& v = traffic.vehicles[i];
            if (v.incident == INC_NORMAL && v.kind != VK_BUS && v.kind != VK_AMBULANCE && v.kind != VK_FIRE &&
                v.currentEdge >= 0 && !net.edges[v.currentEdge].isRoundabout && !net.edges[v.currentEdge].isBridge) {
                vIdx = i; break;
            }
        }
        if (vIdx < 0) { ev.active = false; return false; }
        Vehicle& car = traffic.vehicles[vIdx];
        const RoadEdge& ce = net.edges[car.currentEdge];
        // Pull incident vehicle neatly toward the right curb so traffic can pass around it!
        car.phys.x += (-ce.dirY) * (ce.roadWidth * 0.14f);
        car.phys.y += ( ce.dirX) * (ce.roadWidth * 0.14f);
        car.phys.vx = car.phys.vy = car.phys.speed = 0.0f;
        ev.vehicleIdx = vIdx;
        ev.edgeId = car.currentEdge;
        ev.x = car.phys.x; ev.y = car.phys.y;

        if (kind == EV_ACCIDENT) {
            car.incident = INC_CRASHED; car.blinker = 3; car.phys.damage = 75.0f;
            ev.duration = ev.remaining = 22.0f; ev.severity = 2;
            net.blockEdge(car.currentEdge, 22.0f, simTime, 1);
            std::strncpy(ev.title, "ACCIDENT ON ROAD", sizeof(ev.title) - 1);
            std::strncpy(ev.desc, "LANE BLOCKED - REROUTING", sizeof(ev.desc) - 1);
        } else if (kind == EV_BREAKDOWN) {
            car.incident = INC_BROKEN; car.blinker = 3;
            ev.duration = ev.remaining = 18.0f; ev.severity = 1;
            net.blockEdge(car.currentEdge, 18.0f, simTime, 3);
            std::strncpy(ev.title, "VEHICLE BREAKDOWN", sizeof(ev.title) - 1);
            std::strncpy(ev.desc, "HAZARDS ON SHOULDER", sizeof(ev.desc) - 1);
        } else {
            car.incident = INC_PULLED_OVER; car.blinker = 2;
            ev.duration = ev.remaining = 16.0f; ev.severity = 0;
            net.blockEdge(car.currentEdge, 16.0f, simTime, 4);
            std::strncpy(ev.title, "POLICE STOP", sizeof(ev.title) - 1);
            std::strncpy(ev.desc, "PATROL CHECKING DRIVER", sizeof(ev.desc) - 1);
        }
        outSpawned = ev;
        return true;
    }

    if (kind == EV_ROADWORKS) {
        int eid = -1;
        for (int t = 0; t < 24; ++t) {
            int c = rng.rangeInt(0, net.edgeCount - 1);
            const RoadEdge& e = net.edges[c];
            if (!e.isBridge && !e.isRoundabout && e.length > 220.0f && !net.isEdgeBlocked(c, simTime)) { eid = c; break; }
        }
        if (eid < 0) { ev.active = false; return false; }
        const RoadEdge& e = net.edges[eid];
        net.blockEdge(eid, 40.0f, simTime, 2);
        ev.edgeId = eid; ev.x = (e.ax + e.bx) * 0.5f; ev.y = (e.ay + e.by) * 0.5f;
        ev.duration = ev.remaining = 40.0f; ev.severity = 1;
        std::strncpy(ev.title, "ROADWORKS", sizeof(ev.title) - 1);
        std::strncpy(ev.desc, "CONES & LANE CLOSURE", sizeof(ev.desc) - 1);
        outSpawned = ev;
        return true;
    }

    if (kind == EV_AMBULANCE || kind == EV_FIRE) {
        int vIdx = traffic.findOrSpawnEmergency((kind == EV_AMBULANCE) ? VK_AMBULANCE : VK_FIRE, net, nav, simTime, rng);
        if (vIdx < 0) { ev.active = false; return false; }
        Vehicle& v = traffic.vehicles[vIdx];
        ev.vehicleIdx = vIdx; ev.x = v.phys.x; ev.y = v.phys.y;
        ev.duration = ev.remaining = 26.0f; ev.severity = 0;
        std::strncpy(ev.title, (kind == EV_AMBULANCE) ? "AMBULANCE SIREN" : "FIRE TRUCK", sizeof(ev.title) - 1);
        std::strncpy(ev.desc, "EMERGENCY PRIORITY", sizeof(ev.desc) - 1);
        outSpawned = ev;
        return true;
    }

    if (kind == EV_BUS_CROWD) {
        for (int i = 1; i < traffic.count; ++i) {
            if (traffic.vehicles[i].kind == VK_BUS) {
                Vehicle& b = traffic.vehicles[i];
                b.busStopTimer = 4.2f;
                peds.triggerBusCrowd(b.phys.x + 18.0f, b.phys.y + 18.0f, rng, 4);
                ev.x = b.phys.x; ev.y = b.phys.y;
                ev.duration = ev.remaining = 9.0f; ev.severity = 0;
                std::strncpy(ev.title, "BUS STOP CROWD", sizeof(ev.title) - 1);
                std::strncpy(ev.desc, "PASSENGERS EXITING", sizeof(ev.desc) - 1);
                outSpawned = ev;
                return true;
            }
        }
    }

    ev.active = false;
    return false;
}

const CityEvent* EventSystem::getFocusEvent() const {
    const CityEvent* best = nullptr;
    for (int i = 0; i < MAX_EVENTS; ++i) {
        if (!events[i].active) continue;
        if (!best || events[i].severity > best->severity) best = &events[i];
    }
    return best;
}

int EventSystem::getActiveCount() const {
    int c = 0;
    for (int i = 0; i < MAX_EVENTS; ++i) if (events[i].active) c++;
    return c;
}

} // namespace ac
