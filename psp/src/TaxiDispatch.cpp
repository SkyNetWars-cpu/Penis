#include "TaxiDispatch.h"
#include "MathUtil.h"
#include <cstdio>
#include <cstring>

namespace ac {

int TaxiDispatch::findNearestPOI(const Vehicle& taxi, const CityGenerator& city, POIKind kind) const {
    int best = -1;
    float bestD = 1e30f;
    for (int i = 0; i < city.poiCount; ++i) {
        if (city.pois[i].kind != kind) continue;
        float d = dist2f(city.pois[i].curbX, city.pois[i].curbY, taxi.phys.x, taxi.phys.y);
        if (d < bestD) { bestD = d; best = i; }
    }
    return best;
}

void TaxiDispatch::routeTo(Vehicle& taxi, const PointOfInterest& poi, const RoadNetwork& net,
                           const NavigationSystem& nav, float simTime, uint8_t navLvl) const {
    if (taxi.currentEdge < 0 || taxi.currentEdge >= net.edgeCount) return;
    int curTo = net.edges[taxi.currentEdge].to;
    int destEdge = net.findClosestEdge(poi.curbX, poi.curbY);
    int goalNode = (destEdge >= 0) ? net.edges[destEdge].from : poi.nodeId;
    int found = nav.findRoute(net, curTo, goalNode, simTime, &taxi.route[1], MAX_ROUTE - 2, true, navLvl >= 1);
    taxi.route[0] = taxi.currentEdge;
    taxi.routeLen = 1 + found;
    if (destEdge >= 0 && taxi.route[taxi.routeLen - 1] != destEdge && taxi.routeLen < MAX_ROUTE) {
        int lastTo = net.edges[taxi.route[taxi.routeLen - 1]].to;
        if (lastTo == net.edges[destEdge].from) taxi.route[taxi.routeLen++] = destEdge;
    }
    taxi.routeIdx = 0;
}

DispatchResult TaxiDispatch::update(float dt, Vehicle& taxi, const CityGenerator& city,
                                    const NavigationSystem& nav, PedestrianManager& pedMgr,
                                    TimePhase phase, float simTime, const EconomyData& eco,
                                    bool hardBrakeNow, FastRng& rng) {
    DispatchResult res{};
    forceStop = false;

    float doorGoal = (state == TM_BOARDING || state == TM_ALIGHTING) ? 1.0f : 0.0f;
    taxi.doorOpenRight += (doorGoal - taxi.doorOpenRight) * clampf(dt * 5.2f, 0.0f, 1.0f);

    if (order.active && order.complaintTimer > 0.0f) order.complaintTimer -= dt;
    if (hardBrakeNow && state == TM_TO_DROPOFF && order.active && order.complaintTimer <= 0.0f) {
        order.satisfaction = clampf(order.satisfaction - 9.0f, 30.0f, 100.0f);
        if (order.type == PT_NERVOUS || order.type == PT_FAMILY) {
            order.complaintText = "BRAKE EASIER PLEASE!";
            order.complaintTimer = 4.2f;
        }
    }

    switch (state) {
        case TM_IDLE:
            hasPullOver = false;
            speedPrefMult = 1.0f;
            if (taxi.phys.fuel < 22.0f) {
                gasPoi = findNearestPOI(taxi, city, POI_GAS);
                if (gasPoi >= 0) {
                    routeTo(taxi, city.pois[gasPoi], city.network, nav, simTime, eco.upgrades[UPG_NAVIGATION]);
                    state = TM_TO_GAS;
                    std::snprintf(res.msg, sizeof(res.msg), "LOW FUEL -> GAS STATION");
                    break;
                }
            }
            if (taxi.phys.damage > 55.0f || taxi.phys.tireWear > 70.0f) {
                servicePoi = findNearestPOI(taxi, city, POI_SERVICE);
                if (servicePoi >= 0) {
                    routeTo(taxi, city.pois[servicePoi], city.network, nav, simTime, eco.upgrades[UPG_NAVIGATION]);
                    state = TM_TO_SERVICE;
                    std::snprintf(res.msg, sizeof(res.msg), "REPAIR -> SERVICE BAY");
                    break;
                }
            }
            waitTimer -= dt;
            if (waitTimer <= 0.0f && city.poiCount > 1) {
                order = ps_.generate(city.pois, city.poiCount, phase,
                                     eco.upgrades[UPG_COMFORT], eco.upgrades[UPG_CAPACITY], rng);
                const PointOfInterest& p = city.pois[order.pickupPoi];
                routeTo(taxi, p, city.network, nav, simTime, eco.upgrades[UPG_NAVIGATION]);
                pullOver = {p.curbX, p.curbY};
                hasPullOver = true;
                order.pedIndex = pedMgr.spawnPassengerPed(p.x, p.y, p.x, p.y, order.shirtColor, order.hairColor);
                state = TM_TO_PICKUP;
                res.newOrder = true;
                std::snprintf(res.msg, sizeof(res.msg), "ORDER: %s (%s)", order.name, order.typeLabel);
            }
            break;

        case TM_TO_PICKUP: {
            const PointOfInterest& p = city.pois[order.pickupPoi];
            order.patience = clampf(order.patience - dt * 0.4f, 0.0f, order.maxPatience);
            speedPrefMult = 1.04f;
            if (order.patience <= 0.0f) {
                if (order.pedIndex >= 0) { pedMgr.peds[order.pedIndex].isPassenger = false; pedMgr.peds[order.pedIndex].state = PS_WALKING; }
                order.active = false; hasPullOver = false; waitTimer = 2.0f; state = TM_IDLE;
                res.cancelled = true;
                std::snprintf(res.msg, sizeof(res.msg), "PASSENGER CANCELLED ORDER");
                break;
            }
            float d = distf(p.curbX, p.curbY, taxi.phys.x, taxi.phys.y);
            if (d < 48.0f || (taxi.routeIdx >= taxi.routeLen - 1 && d < 130.0f)) {
                state = TM_WAITING_PASSENGER; waitTimer = 0.7f; forceStop = true; taxi.blinker = 2;
            }
            break;
        }
        case TM_WAITING_PASSENGER:
            forceStop = true; taxi.blinker = 3; waitTimer -= dt;
            if (waitTimer <= 0.0f) {
                state = TM_BOARDING; waitTimer = 3.0f; res.doorEvent = true;
                if (order.pedIndex >= 0) {
                    Pedestrian& p = pedMgr.peds[order.pedIndex];
                    p.state = PS_BOARDING_TAXI;
                    p.targetX = taxi.phys.x - std::sin(taxi.phys.heading) * 14.0f;
                    p.targetY = taxi.phys.y + std::cos(taxi.phys.heading) * 14.0f;
                }
            }
            break;

        case TM_BOARDING:
            forceStop = true; taxi.blinker = 3;
            if (order.pedIndex >= 0) {
                Pedestrian& p = pedMgr.peds[order.pedIndex];
                float dx = p.targetX - p.x, dy = p.targetY - p.y;
                float d = std::sqrt(dx * dx + dy * dy);
                if (d > 4.0f) {
                    float step = (d < 42.0f * dt) ? d : 42.0f * dt;
                    p.x += (dx / d) * step; p.y += (dy / d) * step;
                    p.heading = std::atan2(dy, dx); p.walkCycle += dt * 10.0f;
                } else {
                    p.active = false; p.isPassenger = false;
                }
            }
            waitTimer -= dt;
            if (waitTimer <= 0.0f) {
                taxi.passengerCount = order.count;
                const PointOfInterest& dst = city.pois[order.dropoffPoi];
                routeTo(taxi, dst, city.network, nav, simTime, eco.upgrades[UPG_NAVIGATION]);
                pullOver = {dst.curbX, dst.curbY};
                hasPullOver = true; taxi.blinker = 0;
                state = TM_TO_DROPOFF; res.doorEvent = true;
                std::snprintf(res.msg, sizeof(res.msg), "EN ROUTE -> %s", dst.name);
            }
            break;

        case TM_TO_DROPOFF: {
            speedPrefMult = (order.speedPref > 0) ? 1.18f : (order.speedPref < 0 ? 0.88f : 1.0f);
            const PointOfInterest& dst = city.pois[order.dropoffPoi];
            float d = distf(dst.curbX, dst.curbY, taxi.phys.x, taxi.phys.y);
            if (d < 48.0f || (taxi.routeIdx >= taxi.routeLen - 1 && d < 130.0f)) {
                state = TM_ALIGHTING; waitTimer = 2.6f; forceStop = true; taxi.blinker = 3; res.doorEvent = true;
                float sx = taxi.phys.x - std::sin(taxi.phys.heading) * 14.0f;
                float sy = taxi.phys.y + std::cos(taxi.phys.heading) * 14.0f;
                order.pedIndex = pedMgr.spawnPassengerPed(sx, sy, dst.x, dst.y, order.shirtColor, order.hairColor);
                if (order.pedIndex >= 0) pedMgr.peds[order.pedIndex].state = PS_ALIGHTING_TAXI;
            }
            break;
        }
        case TM_ALIGHTING:
            forceStop = true; taxi.blinker = 3;
            if (order.pedIndex >= 0) {
                Pedestrian& p = pedMgr.peds[order.pedIndex];
                float dx = p.targetX - p.x, dy = p.targetY - p.y;
                float d = std::sqrt(dx * dx + dy * dy);
                if (d > 4.0f) {
                    float step = (d < 40.0f * dt) ? d : 40.0f * dt;
                    p.x += (dx / d) * step; p.y += (dy / d) * step;
                    p.heading = std::atan2(dy, dx); p.walkCycle += dt * 10.0f;
                } else { p.state = PS_WALKING; p.isPassenger = false; }
            }
            waitTimer -= dt;
            if (waitTimer <= 0.0f) {
                float tipF = clampf((order.satisfaction - 50.0f) / 50.0f, 0.0f, 1.0f);
                res.tripComplete = true; res.doorEvent = true;
                res.payout = order.baseFare;
                res.tip = static_cast<int>(order.tipBonus * tipF);
                std::snprintf(res.msg, sizeof(res.msg), "FARE +%d (TIP %d)", res.payout + res.tip, res.tip);
                taxi.passengerCount = 0; taxi.blinker = 0;
                order.active = false; hasPullOver = false; waitTimer = 2.4f; state = TM_IDLE;
            }
            break;

        case TM_TO_GAS: {
            const PointOfInterest& g = city.pois[gasPoi];
            if (distf(g.curbX, g.curbY, taxi.phys.x, taxi.phys.y) < 60.0f || taxi.routeIdx >= taxi.routeLen - 1) {
                state = TM_REFUELING; waitTimer = 4.0f; forceStop = true; taxi.blinker = 3;
            }
            break;
        }
        case TM_REFUELING:
            forceStop = true; taxi.phys.fuel = clampf(taxi.phys.fuel + dt * 24.0f, 0.0f, 100.0f);
            waitTimer -= dt;
            if (waitTimer <= 0.0f) {
                taxi.phys.fuel = 100.0f; taxi.blinker = 0; state = TM_IDLE; waitTimer = 1.0f;
                res.refueled = true; std::snprintf(res.msg, sizeof(res.msg), "REFUELED (-140)");
            }
            break;

        case TM_TO_SERVICE: {
            const PointOfInterest& s = city.pois[servicePoi];
            if (distf(s.curbX, s.curbY, taxi.phys.x, taxi.phys.y) < 60.0f || taxi.routeIdx >= taxi.routeLen - 1) {
                state = TM_SERVICING; waitTimer = 4.8f; forceStop = true; taxi.blinker = 3;
            }
            break;
        }
        case TM_SERVICING:
            forceStop = true;
            taxi.phys.damage = clampf(taxi.phys.damage - dt * 20.0f, 0.0f, 100.0f);
            taxi.phys.tireWear = clampf(taxi.phys.tireWear - dt * 22.0f, 0.0f, 100.0f);
            waitTimer -= dt;
            if (waitTimer <= 0.0f) {
                taxi.phys.damage = 0.0f; taxi.phys.tireWear = 0.0f; taxi.blinker = 0;
                state = TM_IDLE; waitTimer = 1.0f; res.serviced = true;
                std::snprintf(res.msg, sizeof(res.msg), "SERVICED (-220)");
            }
            break;
    }
    return res;
}

const char* TaxiDispatch::getMissionLabel() const {
    switch (state) {
        case TM_IDLE: return "SEARCHING ORDER";
        case TM_TO_PICKUP: return "TO PICKUP";
        case TM_WAITING_PASSENGER: return "WAITING";
        case TM_BOARDING: return "BOARDING";
        case TM_TO_DROPOFF: return "WITH PASSENGER";
        case TM_ALIGHTING: return "DROPPING OFF";
        case TM_TO_GAS: return "TO GAS STATION";
        case TM_REFUELING: return "REFUELING";
        case TM_TO_SERVICE: return "TO SERVICE";
        case TM_SERVICING: return "REPAIRING";
        default: return "ONLINE";
    }
}

} // namespace ac
