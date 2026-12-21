#include "GameCore.h"
#include "MathUtil.h"
#include <cstdio>
#include <cstring>

namespace ac {

void GameCore::init(const EconomyData* loadedSave) {
    rng = FastRng(2006);
    if (loadedSave) economy.data = *loadedSave;
    else economy.initDefault();

    std::memset(particles, 0, sizeof(particles));
    std::memset(skids, 0, sizeof(skids));
    std::memset(notifs, 0, sizeof(notifs));

    city.generate(2006);
    traffic.init(city.network, nav, 0.0f, rng);
    pedMgr.init(city, rng);
    eventSys.init();
    dialogue.reset();
    applyUpgradesToTaxi();

    const Vehicle& tx = traffic.getTaxi();
    camera.x = camera.targetX = tx.phys.x;
    camera.y = camera.targetY = tx.phys.y;
    dialogue.onShiftStart();
    pushNotif("ТАКСИ НА ЛИНИИ", 0, 4.0f);
}

void GameCore::applyUpgradesToTaxi() {
    Vehicle& tx = traffic.getTaxi();
    tx.maxSpeed = 195.0f + (economy.data.upgrades[UPG_ENGINE] - 1) * 18.0f;
    tx.accelPower = 178.0f + (economy.data.upgrades[UPG_ENGINE] - 1) * 20.0f;
    tx.brakePower = 285.0f + (economy.data.upgrades[UPG_BRAKES] - 1) * 28.0f;
}

void GameCore::buySelectedUpgrade() {
    UpgradeKey k = static_cast<UpgradeKey>(selectedUpgrade % UPG_COUNT);
    if (economy.buyUpgrade(k)) {
        applyUpgradesToTaxi();
        saveDirty = true;
        char buf[48];
        std::snprintf(buf, sizeof(buf), "UPGRADED: %s", economy.getUpgradeName(k));
        pushNotif(buf, 2, 3.8f);
    }
}

void GameCore::cycleSimSpeed() {
    simSpeed = (simSpeed < 1.5f) ? 2.0f : (simSpeed < 3.0f ? 4.0f : 1.0f);
    char buf[32];
    std::snprintf(buf, sizeof(buf), "SIM SPEED: %dx", static_cast<int>(simSpeed));
    pushNotif(buf, 0, 2.2f);
}

void GameCore::triggerRandomEvent() {
    static const EventKind POOL[6] = {EV_ACCIDENT, EV_ROADWORKS, EV_AMBULANCE, EV_FIRE, EV_POLICE_STOP, EV_BREAKDOWN};
    CityEvent spawned{};
    if (eventSys.trigger(POOL[rng.rangeInt(0, 5)], simTime, city.network, traffic, nav, pedMgr, rng, spawned)) {
        pushNotif(spawned.title, spawned.severity == 2 ? 3 : 1, 5.0f);
        dialogue.onEventAlert(spawned.kind);
    }
}

void GameCore::pushNotif(const char* text, uint8_t tone, float ttl) {
    for (int i = MAX_NOTIFS - 1; i > 0; --i) notifs[i] = notifs[i - 1];
    notifs[0].active = true;
    notifs[0].tone = tone;
    notifs[0].ttl = ttl;
    std::strncpy(notifs[0].text, text, sizeof(notifs[0].text) - 1);
    notifs[0].text[sizeof(notifs[0].text) - 1] = '\0';
}

void GameCore::spawnParticle(uint8_t kind, float x, float y, float vx, float vy, float life, float size, uint32_t col) {
    for (int i = 0; i < MAX_PARTICLES; ++i) {
        if (!particles[i].active) {
            particles[i] = {true, kind, x, y, vx, vy, life, life, size, col};
            return;
        }
    }
}

void GameCore::pushSkid(float x1, float y1, float x2, float y2, float intensity) {
    skids[skidHead] = {x1, y1, x2, y2, clampf(intensity * 0.85f, 0.1f, 0.9f)};
    skidHead = (skidHead + 1) % MAX_SKIDS;
}

void GameCore::step(float dtReal) {
    perf.recordFrame(dtReal);
    audioFlags = {false, false, false, 9999.0f, 9999.0f};

    if (paused) {
        camera.update(dtReal, traffic.getTaxi(), city, eventSys.getFocusEvent(), simTime);
        return;
    }

    float dt = dtReal * simSpeed;
    simTime += dt;
    time.update(dt);

    bool wChanged = false, wThunder = false;
    weather.update(dt, wChanged, wThunder);
    if (wChanged) {
        char buf[48];
        std::snprintf(buf, sizeof(buf), "ПОГОДА: %s", weather.getLabel());
        pushNotif(buf, 0, 4.0f);
        dialogue.onWeather(weather.current);
    }
    if (wThunder) audioFlags.thunder = true;

    city.network.updateLights(dt);
    city.network.decayCongestion(dt);
    perf.rebuildVehicleGrid(traffic.vehicles, traffic.count);
    perf.updateLOD(traffic.vehicles, traffic.count, pedMgr.peds, MAX_PEDS, camera.x, camera.y);

    float wGrip = weather.getGripMultiplier();
    float wSafe = weather.getSpeedSafety();
    float tireUpg = 1.0f + (economy.data.upgrades[UPG_TIRES] - 1) * 0.08f;
    float suspUpg = 1.0f + (economy.data.upgrades[UPG_SUSPENSION] - 1) * 0.14f;
    float relUpg = 1.0f + (economy.data.upgrades[UPG_RELIABILITY] - 1) * 0.14f;

    Vehicle& taxi = traffic.getTaxi();
    TaxiMissionState prevState = dispatch.state;
    DispatchResult dr = dispatch.update(dt, taxi, city, nav, pedMgr, time.getPhase(), simTime, economy.data, false, rng);
    if (dr.doorEvent) audioFlags.doorLatch = true;
    if (dr.newOrder) {
        pushNotif(dr.msg, 0, 4.8f);
        const char* pName = (dispatch.order.pickupPoi >= 0 && dispatch.order.pickupPoi < city.poiCount)
                            ? city.pois[dispatch.order.pickupPoi].name : "ОСТАНОВКИ";
        dialogue.onNewOrder(dispatch.order, pName, rng);
    }
    if (prevState == TM_BOARDING && dispatch.state == TM_TO_DROPOFF && dispatch.order.active) {
        const char* dName = (dispatch.order.dropoffPoi >= 0 && dispatch.order.dropoffPoi < city.poiCount)
                            ? city.pois[dispatch.order.dropoffPoi].name : "МЕСТА";
        dialogue.onBoarding(dispatch.order, dName, rng);
    }
    if (prevState == TM_IDLE && dispatch.state == TM_TO_GAS) dialogue.onLowFuel();
    if (prevState == TM_IDLE && dispatch.state == TM_TO_SERVICE) dialogue.onNeedService();
    if (dr.tripComplete) {
        economy.addFare(dr.payout, dr.tip);
        audioFlags.fareChime = true;
        saveDirty = true;
        pushNotif(dr.msg, 2, 4.5f);
        dialogue.onTripComplete(dispatch.order, dr.tip, rng);
    }
    if (dr.cancelled) {
        economy.recordCancel();
        pushNotif(dr.msg, 1, 4.0f);
        dialogue.onOrderCancelled();
    }
    if (dr.refueled) { economy.spend(140); pushNotif(dr.msg, 2, 3.8f); dialogue.onRefueled(); }
    if (dr.serviced) { economy.spend(220); pushNotif(dr.msg, 2, 3.8f); dialogue.onServiced(); }

    bool taxiHardBrake = false;
    int nearIdx[20];
    for (int i = 0; i < traffic.count; ++i) {
        Vehicle& v = traffic.vehicles[i];
        if (!v.active) continue;
        int nCount = perf.getNearbyVehicles(v.phys.x, v.phys.y, nearIdx, 20);
        bool isTx = v.isPlayerTaxi;

        AIOutput ctrl = ai.compute(v, dt, city.network, nav, traffic.vehicles, nearIdx, nCount,
                                   pedMgr.peds, MAX_PEDS, wSafe, simTime,
                                   isTx ? dispatch.speedPrefMult : 1.0f,
                                   (isTx && dispatch.hasPullOver) ? &dispatch.pullOver : nullptr,
                                   isTx ? dispatch.forceStop : false);

        if (ctrl.rerouted && isTx) {
            pushNotif("МАРШРУТ ИЗМЕНЁН", 1, 4.0f);
            dialogue.onReroute("BLOCK");
        }
        if (ctrl.reachedEnd && !isTx) traffic.assignNewRoute(v, city.network, nav, simTime, rng);
        if (ctrl.wantsHonk) {
            float d = distf(v.phys.x, v.phys.y, camera.x, camera.y);
            if (d < audioFlags.hornDist) audioFlags.hornDist = d;
        }
        if (v.phys.speed < 25.0f && ctrl.blocked && v.currentEdge >= 0) {
            city.network.edges[v.currentEdge].congestion = clampf(city.network.edges[v.currentEdge].congestion + dt * 4.0f, 0.0f, 80.0f);
        }

        float px = v.phys.x, py = v.phys.y;
        SurfaceType surf = (v.currentEdge >= 0) ? city.network.edges[v.currentEdge].surface : SURF_ASPHALT;
        PhysicsStepResult pr = physics.update(v, dt, ctrl.throttle, ctrl.brake, ctrl.steer, surf, wGrip, simTime,
                                              isTx ? tireUpg : 1.0f, isTx ? suspUpg : 1.0f, isTx ? relUpg : 1.0f);

        // Enforce strict paved-road / intersection / roundabout boundary containment
        const RoadEdge* nextEdge = (v.routeIdx + 1 < v.routeLen) ? &city.network.edges[v.route[v.routeIdx + 1]] : nullptr;
        physics.constrainToRoad(v, city.network, nextEdge);

        if (isTx && pr.hardBraking) taxiHardBrake = true;
        if (pr.skidIntensity > 0.2f && v.lodZone == 0) pushSkid(px, py, v.phys.x, v.phys.y, pr.skidIntensity);

        if ((v.incident == INC_CRASHED || v.phys.damage > 55.0f) && v.lodZone <= 1) {
            v.smokeTimer -= dt;
            if (v.smokeTimer <= 0.0f) {
                v.smokeTimer = 0.16f;
                spawnParticle(0, v.phys.x, v.phys.y, rng.range(-10, 10), rng.range(-26, -14), 1.3f, 6.0f, abgr(110, 120, 134, 180));
            }
        }
        if (weather.wetness > 0.5f && v.phys.speed > 75.0f && v.lodZone == 0 && rng.next01() < dt * 10.0f) {
            float bx = v.phys.x - std::cos(v.phys.heading) * v.length * 0.45f;
            float by = v.phys.y - std::sin(v.phys.heading) * v.length * 0.45f;
            spawnParticle(2, bx, by, rng.range(-18, 18), rng.range(-18, 18), 0.35f, 3.0f, abgr(210, 232, 250, 160));
        }

        if (v.lodZone <= 1) {
            for (int j = i + 1; j < traffic.count; ++j) {
                Vehicle& o = traffic.vehicles[j];
                if (!o.active || o.lodZone > 1) continue;
                float imp = physics.resolveCollision(v, o);
                if (imp > 0.0f) {
                    const RoadEdge* nv = (v.routeIdx + 1 < v.routeLen) ? &city.network.edges[v.route[v.routeIdx + 1]] : nullptr;
                    const RoadEdge* no = (o.routeIdx + 1 < o.routeLen) ? &city.network.edges[o.route[o.routeIdx + 1]] : nullptr;
                    physics.constrainToRoad(v, city.network, nv);
                    physics.constrainToRoad(o, city.network, no);
                }
                if (imp > 42.0f) {
                    float dCam = distf(v.phys.x, v.phys.y, camera.x, camera.y);
                    if (dCam < audioFlags.crashDist) audioFlags.crashDist = dCam;
                    if (dCam < 500.0f) camera.addShake(clampf(imp * 0.04f, 0.0f, 5.5f));
                    spawnParticle(1, (v.phys.x + o.phys.x) * 0.5f, (v.phys.y + o.phys.y) * 0.5f,
                                  rng.range(-80, 80), rng.range(-80, 80), 0.28f, 3.0f, abgr(251, 191, 36));
                }
            }
        }
    }

    if (taxiHardBrake && dispatch.state == TM_TO_DROPOFF && dispatch.order.active && dispatch.order.complaintTimer <= 0.0f) {
        dispatch.order.satisfaction = clampf(dispatch.order.satisfaction - 7.0f, 30.0f, 100.0f);
        dispatch.order.complaintText = "BRAKE EASIER PLEASE!";
        dispatch.order.complaintTimer = 4.0f;
        dialogue.onHardBrake(dispatch.order, rng);
    }

    if (dispatch.state == TM_TO_DROPOFF && dispatch.order.active) {
        bool isNight = (time.getPhase() == PHASE_NIGHT || time.getPhase() == PHASE_EVENING);
        bool inTraffic = (taxi.phys.speed < 22.0f);
        dialogue.onMidRideChat(dispatch.order, weather.isRaining(), isNight, inTraffic, rng);
    }

    dialogue.update(dtReal);

    pedMgr.update(dt, city, traffic.vehicles, traffic.count, weather.isRaining(), time.getPedMultiplier(), rng);

    CityEvent evSpawned{};
    if (eventSys.update(dt, simTime, city.network, traffic, nav, pedMgr, rng, evSpawned)) {
        pushNotif(evSpawned.title, evSpawned.severity == 2 ? 3 : 1, 5.2f);
        dialogue.onEventAlert(evSpawned.kind);
    }

    for (int i = 0; i < MAX_PARTICLES; ++i) {
        Particle& p = particles[i];
        if (!p.active) continue;
        p.life -= dt;
        if (p.life <= 0.0f) { p.active = false; continue; }
        p.x += p.vx * dt; p.y += p.vy * dt;
    }
    for (int i = 0; i < MAX_SKIDS; ++i) {
        if (skids[i].alpha > 0.0f) skids[i].alpha = clampf(skids[i].alpha - dt * 0.045f, 0.0f, 1.0f);
    }
    for (int i = 0; i < MAX_NOTIFS; ++i) {
        if (notifs[i].active) {
            notifs[i].ttl -= dt;
            if (notifs[i].ttl <= 0.0f) notifs[i].active = false;
        }
    }

    camera.update(dt, taxi, city, eventSys.getFocusEvent(), simTime);
}

} // namespace ac
