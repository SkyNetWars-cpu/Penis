#include "TrafficManager.h"
#include <cstring>

namespace ac {

static void configureVehicle(Vehicle& v, VehicleKind kind, FastRng& rng) {
    static const uint32_t SEDAN_PAL[8] = {
        abgr(200,75,49), abgr(53,92,125), abgr(216,216,210), abgr(62,74,84),
        abgr(108,122,88), abgr(156,102,68), abgr(74,111,165), abgr(181,131,141)
    };
    v.kind = kind;
    v.personality = static_cast<DriverPersonality>(rng.rangeInt(0, 5));
    v.incident = INC_NORMAL;
    v.length = 42; v.width = 20; v.mass = 1350;
    v.maxSpeed = 165; v.accelPower = 150; v.brakePower = 240;
    v.color = SEDAN_PAL[rng.rangeInt(0, 7)];
    v.color2 = abgr(30, 41, 59);
    v.sirenActive = false;

    switch (kind) {
        case VK_PLAYER_TAXI:
            v.isPlayerTaxi = true; v.personality = DP_LAWFUL;
            v.length = 44; v.width = 22; v.mass = 1450;
            v.maxSpeed = 200; v.accelPower = 182; v.brakePower = 290;
            v.color = abgr(245, 179, 26); v.phys.fuel = 88.0f;
            break;
        case VK_TAXI:
            v.color = abgr(230, 168, 37);
            break;
        case VK_BUS:
            v.length = 72; v.width = 25; v.mass = 8200;
            v.maxSpeed = 128; v.accelPower = 92; v.brakePower = 180;
            v.color = abgr(44, 110, 155); v.color2 = abgr(241, 245, 249);
            break;
        case VK_TRUCK:
            v.length = 68; v.width = 26; v.mass = 9400;
            v.maxSpeed = 132; v.accelPower = 88; v.brakePower = 175;
            v.color = abgr(196, 205, 212); v.color2 = abgr(59, 74, 89);
            break;
        case VK_VAN:
            v.length = 48; v.width = 22; v.mass = 2400;
            v.maxSpeed = 150; v.accelPower = 128; v.brakePower = 215;
            v.color = (rng.next01() > 0.5f) ? abgr(226, 232, 240) : abgr(71, 85, 105);
            break;
        case VK_MOTORCYCLE:
            v.length = 26; v.width = 11; v.mass = 240;
            v.maxSpeed = 195; v.accelPower = 215; v.brakePower = 260;
            v.color = (rng.next01() > 0.5f) ? abgr(220, 38, 38) : abgr(18, 24, 38);
            v.color2 = abgr(248, 250, 252);
            break;
        case VK_POLICE:
            v.length = 44; v.width = 21; v.mass = 1650;
            v.maxSpeed = 205; v.accelPower = 195; v.brakePower = 290;
            v.color = abgr(248, 250, 252); v.color2 = abgr(30, 58, 138);
            break;
        case VK_AMBULANCE:
            v.length = 52; v.width = 23; v.mass = 3100;
            v.maxSpeed = 198; v.accelPower = 168; v.brakePower = 250;
            v.color = abgr(248, 250, 252); v.color2 = abgr(220, 38, 38);
            v.sirenActive = true;
            break;
        case VK_FIRE:
            v.length = 66; v.width = 26; v.mass = 9200;
            v.maxSpeed = 178; v.accelPower = 135; v.brakePower = 215;
            v.color = abgr(220, 38, 38); v.color2 = abgr(248, 250, 252);
            v.sirenActive = true;
            break;
        default:
            break;
    }

    v.desiredSpeedFactor =
        (v.personality == DP_SLOW) ? 0.72f :
        (v.personality == DP_CAUTIOUS) ? 0.84f :
        (v.personality == DP_AGGRESSIVE) ? 1.15f :
        (v.personality == DP_NERVOUS) ? 0.90f : 0.98f;
}

void TrafficManager::init(const RoadNetwork& net, const NavigationSystem& nav, float simTime, FastRng& rng) {
    std::memset(vehicles, 0, sizeof(vehicles));
    count = MAX_VEHICLES;

    // Slot 0: flagship autonomous taxi
    Vehicle& tx = vehicles[0];
    tx.active = true;
    tx.id = 1;
    tx.phys.fuel = 88.0f;
    configureVehicle(tx, VK_PLAYER_TAXI, rng);
    tx.currentEdge = net.findClosestEdge(1580.0f, 1260.0f);
    const RoadEdge& te = net.edges[tx.currentEdge];
    tx.phys.x = (te.ax + te.bx) * 0.5f;
    tx.phys.y = (te.ay + te.by) * 0.5f;
    tx.phys.heading = te.heading;
    tx.phys.gear = 1;
    assignNewRoute(tx, net, nav, simTime, rng);

    static const VehicleKind MIX[16] = {
        VK_SEDAN, VK_SEDAN, VK_SEDAN, VK_SEDAN, VK_SEDAN,
        VK_VAN, VK_VAN, VK_TAXI, VK_TAXI, VK_TRUCK,
        VK_TRUCK, VK_BUS, VK_BUS, VK_MOTORCYCLE, VK_MOTORCYCLE, VK_POLICE
    };
    const int activeTraffic = 28;
    count = activeTraffic;
    for (int i = 1; i < activeTraffic; ++i) {
        Vehicle& v = vehicles[i];
        v.active = true;
        v.id = static_cast<uint16_t>(i + 1);
        v.phys.fuel = 100.0f;
        VehicleKind k = (i == activeTraffic - 2) ? VK_AMBULANCE : (i == activeTraffic - 1) ? VK_FIRE : MIX[i % 16];
        configureVehicle(v, k, rng);
        if (k == VK_AMBULANCE || k == VK_FIRE) v.sirenActive = false;

        int eid = (i * 5 + 3) % net.edgeCount;
        // Avoid spawning on the exact same edge as taxi or a previous vehicle
        for (int tries = 0; tries < 12; ++tries) {
            bool busy = (eid == tx.currentEdge);
            for (int j = 1; j < i && !busy; ++j) {
                if (vehicles[j].currentEdge == eid) busy = true;
            }
            if (!busy && net.edges[eid].length > 150.0f) break;
            eid = (eid + 7) % net.edgeCount;
        }
        const RoadEdge& e = net.edges[eid];
        v.currentEdge = eid;
        float t = 0.25f + rng.next01() * 0.5f;
        v.phys.x = e.ax + (e.bx - e.ax) * t;
        v.phys.y = e.ay + (e.by - e.ay) * t;
        v.phys.heading = e.heading;
        v.phys.vx = e.dirX * 65.0f;
        v.phys.vy = e.dirY * 65.0f;
        v.phys.speed = 65.0f;
        v.phys.gear = 2;
        v.sirenPhase = rng.range(0.0f, TWO_PI_F);
        assignNewRoute(v, net, nav, simTime, rng);
    }
}

void TrafficManager::assignNewRoute(Vehicle& v, const RoadNetwork& net, const NavigationSystem& nav,
                                    float simTime, FastRng& rng, int forcedDest) const {
    if (v.currentEdge < 0 || v.currentEdge >= net.edgeCount) return;
    const RoadEdge& cur = net.edges[v.currentEdge];
    int dest = (forcedDest >= 0) ? forcedDest : net.getRandomNode(rng, cur.to, v.kind == VK_TRUCK);
    bool avoidBlk = (v.kind != VK_AMBULANCE && v.kind != VK_FIRE);
    int found = nav.findRoute(net, cur.to, dest, simTime, &v.route[1], MAX_ROUTE - 1, avoidBlk, true);
    v.route[0] = v.currentEdge;
    v.routeLen = 1 + found;
    v.routeIdx = 0;
}

int TrafficManager::findOrSpawnEmergency(VehicleKind kind, const RoadNetwork& net,
                                         const NavigationSystem& nav, float simTime, FastRng& rng) {
    for (int i = 1; i < count; ++i) {
        if (vehicles[i].kind == kind) {
            vehicles[i].sirenActive = true;
            vehicles[i].incident = INC_NORMAL;
            assignNewRoute(vehicles[i], net, nav, simTime, rng);
            return i;
        }
    }
    return -1;
}

} // namespace ac
