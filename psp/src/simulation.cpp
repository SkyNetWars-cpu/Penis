#include "simulation.h"
#include <cmath>
#include <cstring>

namespace ac {

static float wrapAngle(float a) {
    while (a > 3.14159265f) a -= 6.2831853f;
    while (a < -3.14159265f) a += 6.2831853f;
    return a;
}

static inline uint32_t rgba(uint8_t r, uint8_t g, uint8_t b, uint8_t a = 255) {
    return (static_cast<uint32_t>(a) << 24) |
           (static_cast<uint32_t>(b) << 16) |
           (static_cast<uint32_t>(g) << 8) |
           static_cast<uint32_t>(r);
}

static uint32_t s_rng = 777;
static float frand() {
    s_rng = s_rng * 1664525u + 1013904223u;
    return (s_rng & 0xFFFFFFu) / static_cast<float>(0x1000000u);
}

void Simulation::setStatus(const char* msg) {
    std::strncpy(statusMsg, msg, sizeof(statusMsg) - 1);
    statusMsg[sizeof(statusMsg) - 1] = '\0';
}

void Simulation::init() {
    city.generate(2006);
    std::memset(vehicles, 0, sizeof(vehicles));
    std::memset(peds, 0, sizeof(peds));
    for (int i = 0; i < 96; ++i) {
        rain[i] = {frand() * 480.0f, frand() * 272.0f, 8.0f + frand() * 9.0f, 180.0f + frand() * 90.0f};
    }

    // Player autonomous taxi at index 0
    Vehicle& tx = vehicles[0];
    tx.active = true;
    tx.kind = VK_PLAYER_TAXI;
    tx.edgeId = city.findClosestEdge(1580.0f, 1260.0f);
    const RoadEdge& e = city.edges[tx.edgeId];
    tx.x = (e.ax + e.bx) * 0.5f;
    tx.y = (e.ay + e.by) * 0.5f;
    tx.heading = e.heading;
    tx.length = 44.0f;
    tx.width = 22.0f;
    tx.maxSpeed = 195.0f;
    tx.accelPower = 180.0f;
    tx.brakePower = 290.0f;
    tx.fuel = 88.0f;
    tx.color = rgba(245, 179, 26);

    spawnTraffic();

    camX = tx.x;
    camY = tx.y;
    camTargetX = tx.x;
    camTargetY = tx.y;
    setStatus("TAXI ONLINE - SEARCHING ORDER");
}

void Simulation::spawnTraffic() {
    static const uint32_t PALETTE[6] = {
        rgba(200, 75, 49), rgba(53, 92, 125), rgba(216, 216, 210),
        rgba(108, 122, 88), rgba(156, 102, 68), rgba(181, 131, 141)
    };
    for (int i = 1; i < MAX_VEHICLES; ++i) {
        Vehicle& v = vehicles[i];
        v.active = true;
        v.edgeId = i % city.edgeCount;
        const RoadEdge& e = city.edges[v.edgeId];
        v.x = e.ax + (e.bx - e.ax) * (0.25f + frand() * 0.5f);
        v.y = e.ay + (e.by - e.ay) * (0.25f + frand() * 0.5f);
        v.heading = e.heading;
        v.fuel = 100.0f;
        if (i % 9 == 0) {
            v.kind = VK_BUS;
            v.length = 72; v.width = 24; v.maxSpeed = 128; v.accelPower = 90; v.brakePower = 175;
            v.color = rgba(44, 110, 155);
        } else if (i % 7 == 0) {
            v.kind = VK_TRUCK;
            v.length = 64; v.width = 24; v.maxSpeed = 132; v.accelPower = 85; v.brakePower = 170;
            v.color = rgba(196, 205, 212);
        } else if (i == 2) {
            v.kind = VK_POLICE;
            v.length = 44; v.width = 21; v.maxSpeed = 195; v.accelPower = 185; v.brakePower = 260;
            v.color = rgba(248, 250, 252);
        } else if (i % 6 == 0) {
            v.kind = VK_TAXI;
            v.length = 42; v.width = 20; v.maxSpeed = 165; v.accelPower = 148; v.brakePower = 235;
            v.color = rgba(230, 168, 37);
        } else {
            v.kind = VK_SEDAN;
            v.length = 42; v.width = 20; v.maxSpeed = 162; v.accelPower = 145; v.brakePower = 235;
            v.color = PALETTE[i % 6];
        }
        int targetNode = static_cast<int>(frand() * city.nodeCount) % city.nodeCount;
        assignRoute(v, targetNode);
    }

    static const uint32_t SHIRTS[5] = {
        rgba(226, 232, 240), rgba(185, 28, 28), rgba(29, 78, 216), rgba(202, 138, 4), rgba(15, 118, 110)
    };
    static const uint32_t UMB[4] = {
        rgba(220, 38, 38), rgba(37, 99, 235), rgba(202, 138, 4), rgba(241, 245, 249)
    };
    for (int i = 0; i < MAX_PEDS; ++i) {
        Pedestrian& p = peds[i];
        p.active = true;
        int eid = (i * 3) % city.edgeCount;
        const RoadEdge& e = city.edges[eid];
        float off = e.roadWidth * 0.62f;
        p.x = e.cx1 + (-e.dirY) * off + e.dirX * (frand() * e.length);
        p.y = e.cy1 + (e.dirX) * off + e.dirY * (frand() * e.length);
        p.tx = e.cx2 + (-e.dirY) * off;
        p.ty = e.cy2 + (e.dirX) * off;
        p.speed = 20.0f + frand() * 14.0f;
        p.shirtColor = SHIRTS[i % 5];
        p.umbrellaColor = UMB[i % 4];
        p.hasUmbrella = false;
    }
}

void Simulation::assignRoute(Vehicle& v, int targetNode) {
    if (v.edgeId < 0 || v.edgeId >= city.edgeCount) return;
    int startNode = city.edges[v.edgeId].to;
    int found = city.findRouteAStar(startNode, targetNode, simTime, &v.route[1], MAX_ROUTE - 1);
    v.route[0] = v.edgeId;
    v.routeLen = 1 + found;
    v.routeIdx = 0;
}

bool Simulation::isNight() const {
    float h = std::fmod(dayMinutes, 1440.0f) / 60.0f;
    return (h >= 20.2f || h < 6.0f);
}

float Simulation::getLampIntensity() const {
    float h = std::fmod(dayMinutes, 1440.0f) / 60.0f;
    if (h >= 20.5f || h < 5.5f) return 1.0f;
    if (h >= 17.5f) return (h - 17.5f) / 3.0f;
    if (h < 8.0f) return 1.0f - (h - 5.5f) / 2.5f;
    return (weather >= WK_RAIN) ? 0.45f : 0.0f;
}

void Simulation::panCamera(float dx, float dy) {
    camTargetX += dx;
    camTargetY += dy;
    if (camTargetX < 200) camTargetX = 200;
    if (camTargetX > WORLD_W - 200) camTargetX = WORLD_W - 200;
    if (camTargetY < 180) camTargetY = 180;
    if (camTargetY > WORLD_H - 180) camTargetY = WORLD_H - 180;
    camIdle = 0.0f;
}

void Simulation::cycleCameraMode(int dir) {
    int m = (static_cast<int>(camMode) + dir + 5) % 5;
    camMode = static_cast<CameraMode>(m);
    camIdle = 99.0f;
    if (camMode == CAM_OVERVIEW) camZoom = 0.14f;
    else if (camMode == CAM_FOLLOW) camZoom = 0.56f;
    else if (camMode == CAM_DISTRICT) camZoom = 0.34f;
    else if (camMode == CAM_CINEMATIC) camZoom = 0.48f;
    else camZoom = 0.52f;
}

void Simulation::cycleWeather() {
    weather = static_cast<WeatherKind>((static_cast<int>(weather) + 1) % 5);
    static const char* NAMES[5] = {"WEATHER: SUNNY", "WEATHER: CLOUDY", "WEATHER: RAIN", "WEATHER: STORM", "WEATHER: FOG"};
    setStatus(NAMES[weather]);
}

void Simulation::triggerEvent() {
    int idx = 1 + (static_cast<int>(frand() * (MAX_VEHICLES - 2)) % (MAX_VEHICLES - 1));
    Vehicle& v = vehicles[idx];
    if (v.edgeId >= 0 && v.edgeId < city.edgeCount) {
        city.edges[v.edgeId].blockedUntil = simTime + 28.0f;
        v.crashed = true;
        v.blinker = 3;
        v.vx = v.vy = v.speed = 0.0f;
        eventX = v.x;
        eventY = v.y;
        eventRemaining = 28.0f;
        setStatus("ACCIDENT! TAXI REROUTING");
    }
}

void Simulation::updateTaxiDispatch(float dt) {
    Vehicle& tx = vehicles[0];
    missionTimer -= dt;
    float wantDoor = (taxiState == TS_BOARDING || taxiState == TS_ALIGHTING) ? 1.0f : 0.0f;
    tx.doorOpen += (wantDoor - tx.doorOpen) * (dt * 5.0f > 1.0f ? 1.0f : dt * 5.0f);

    if (taxiState == TS_IDLE && missionTimer <= 0.0f && city.poiCount > 1) {
        activePickupPoi = static_cast<int>(frand() * city.poiCount) % city.poiCount;
        activeDropoffPoi = (activePickupPoi + 3 + static_cast<int>(frand() * 5)) % city.poiCount;
        assignRoute(tx, city.pois[activePickupPoi].nodeId);
        taxiState = TS_TO_PICKUP;
        setStatus("HEADING TO PASSENGER");
    } else if (taxiState == TS_TO_PICKUP && activePickupPoi >= 0) {
        const POI& p = city.pois[activePickupPoi];
        float d = std::hypot(p.curbX - tx.x, p.curbY - tx.y);
        if (d < 64.0f || tx.routeIdx >= tx.routeLen - 1) {
            taxiState = TS_BOARDING;
            missionTimer = 3.0f;
            tx.blinker = 3;
            setStatus("PASSENGER BOARDING");
        }
    } else if (taxiState == TS_BOARDING && missionTimer <= 0.0f) {
        tx.blinker = 0;
        assignRoute(tx, city.pois[activeDropoffPoi].nodeId);
        taxiState = TS_TO_DROPOFF;
        setStatus("DRIVING TO DESTINATION");
    } else if (taxiState == TS_TO_DROPOFF && activeDropoffPoi >= 0) {
        const POI& p = city.pois[activeDropoffPoi];
        float d = std::hypot(p.curbX - tx.x, p.curbY - tx.y);
        if (d < 64.0f || tx.routeIdx >= tx.routeLen - 1) {
            taxiState = TS_ALIGHTING;
            missionTimer = 2.6f;
            tx.blinker = 3;
            setStatus("DROPPING OFF");
        }
    } else if (taxiState == TS_ALIGHTING && missionTimer <= 0.0f) {
        balance += 280 + static_cast<int>(frand() * 220);
        completedTrips++;
        tx.blinker = 0;
        activePickupPoi = -1;
        activeDropoffPoi = -1;
        taxiState = TS_IDLE;
        missionTimer = 2.2f;
        setStatus("TRIP COMPLETE! +FARE");
    }
}

void Simulation::updateVehicle(Vehicle& v, float dt) {
    if (!v.active) return;
    if (v.crashed) {
        v.blinkerTimer += dt;
        return;
    }
    bool forceStop = (v.kind == VK_PLAYER_TAXI && (taxiState == TS_BOARDING || taxiState == TS_ALIGHTING));
    if (forceStop) {
        v.speed *= 0.85f;
        v.vx *= 0.85f;
        v.vy *= 0.85f;
        v.braking = true;
        v.blinkerTimer += dt;
        return;
    }

    const RoadEdge& e = city.edges[v.edgeId];
    float proj = (v.x - e.ax) * e.dirX + (v.y - e.ay) * e.dirY;
    float distEnd = e.length - proj;
    if (distEnd < 20.0f) {
        if (v.routeIdx + 1 < v.routeLen) {
            v.edgeId = v.route[++v.routeIdx];
        } else if (v.kind != VK_PLAYER_TAXI) {
            assignRoute(v, static_cast<int>(frand() * city.nodeCount) % city.nodeCount);
        }
    }

    // Dynamic reroute when lane ahead is blocked
    v.rerouteCd -= dt;
    if (v.rerouteCd <= 0.0f && v.routeIdx + 1 < v.routeLen) {
        int nextE = v.route[v.routeIdx + 1];
        if (city.edges[nextE].blockedUntil > simTime) {
            int destNode = city.edges[v.route[v.routeLen - 1]].to;
            assignRoute(v, destNode);
            v.rerouteCd = 6.0f;
        }
    }

    const RoadEdge& cur = city.edges[v.edgeId];
    float look = 56.0f;
    float tx = cur.ax + cur.dirX * (proj + look);
    float ty = cur.ay + cur.dirY * (proj + look);
    float desiredH = std::atan2(ty - v.y, tx - v.x);
    float err = wrapAngle(desiredH - v.heading);
    v.steerAngle = (err > 0.5f) ? 0.5f : (err < -0.5f ? -0.5f : err);

    float targetSpeed = cur.speedLimit * (weather == WK_STORM ? 0.72f : (weather == WK_RAIN ? 0.86f : 1.0f));
    if (targetSpeed > v.maxSpeed) targetSpeed = v.maxSpeed;

    // Traffic light stop rule
    int light = city.getLightStateForEdge(v.edgeId);
    if (light >= 1 && distEnd < 92.0f && distEnd > 24.0f) {
        targetSpeed = (distEnd < 44.0f) ? 0.0f : (distEnd - 30.0f) * 1.3f;
    }

    // Safe following distance
    float fx = std::cos(v.heading);
    float fy = std::sin(v.heading);
    for (int i = 0; i < MAX_VEHICLES; ++i) {
        const Vehicle& o = vehicles[i];
        if (!o.active || &o == &v) continue;
        float dx = o.x - v.x;
        float dy = o.y - v.y;
        float fwd = dx * fx + dy * fy;
        if (fwd > 4.0f && fwd < 84.0f) {
            float lat = std::fabs(-dx * fy + dy * fx);
            if (lat < (v.width + o.width) * 0.65f) {
                float gap = fwd - (v.length + o.length) * 0.5f;
                if (gap < 18.0f) targetSpeed = 0.0f;
                else if (gap < 48.0f && targetSpeed > o.speed) targetSpeed = o.speed * 0.9f;
            }
        }
    }

    float grip = 1.0f - wetness * 0.28f;
    float throttle = 0.0f, brake = 0.0f;
    if (targetSpeed > v.speed + 5.0f) throttle = 0.72f;
    else if (targetSpeed < v.speed - 8.0f) brake = 0.85f;

    float accel = v.accelPower * throttle - v.brakePower * brake * grip - v.speed * 0.35f;
    v.speed += accel * dt;
    if (v.speed < 0.0f) v.speed = 0.0f;
    if (v.speed > v.maxSpeed) v.speed = v.maxSpeed;

    v.angularVel = (v.speed / (v.length * 0.68f)) * std::tan(v.steerAngle * grip);
    v.heading = wrapAngle(v.heading + v.angularVel * dt);
    v.vx = std::cos(v.heading) * v.speed;
    v.vy = std::sin(v.heading) * v.speed;
    v.x += v.vx * dt;
    v.y += v.vy * dt;
    v.braking = brake > 0.1f && v.speed > 4.0f;
    v.blinkerTimer += dt;
}

void Simulation::updatePeds(float dt) {
    bool isRain = (weather == WK_RAIN || weather == WK_STORM);
    for (int i = 0; i < MAX_PEDS; ++i) {
        Pedestrian& p = peds[i];
        if (!p.active) continue;
        p.hasUmbrella = isRain;
        float dx = p.tx - p.x;
        float dy = p.ty - p.y;
        float d = std::sqrt(dx * dx + dy * dy);
        if (d < 8.0f) {
            int eid = static_cast<int>(frand() * city.edgeCount) % city.edgeCount;
            const RoadEdge& e = city.edges[eid];
            float off = e.roadWidth * 0.62f;
            p.x = e.cx1 + (-e.dirY) * off;
            p.y = e.cy1 + (e.dirX) * off;
            p.tx = e.cx2 + (-e.dirY) * off;
            p.ty = e.cy2 + (e.dirX) * off;
        } else {
            p.x += (dx / d) * p.speed * dt;
            p.y += (dy / d) * p.speed * dt;
            p.phase += dt * 7.0f;
        }
    }
}

void Simulation::step(float dt) {
    if (paused) return;
    float s = dt * simSpeed;
    simTime += s;
    dayMinutes = std::fmod(dayMinutes + s * 2.0f, 7.0f * 1440.0f);

    float goalRain = (weather == WK_RAIN) ? 0.6f : (weather == WK_STORM ? 1.0f : 0.0f);
    rainIntensity += (goalRain - rainIntensity) * s * 0.4f;
    if (rainIntensity > 0.1f) {
        wetness = (wetness + s * 0.05f > 1.0f) ? 1.0f : wetness + s * 0.05f;
        for (int i = 0; i < 96; ++i) {
            rain[i].y += rain[i].speed * s;
            rain[i].x -= 35.0f * s;
            if (rain[i].y > 280.0f) { rain[i].y = -8.0f; rain[i].x = frand() * 520.0f; }
        }
    } else {
        wetness = (wetness - s * 0.015f < 0.0f) ? 0.0f : wetness - s * 0.015f;
    }

    lightningFlash = (lightningFlash - s * 2.8f < 0.0f) ? 0.0f : lightningFlash - s * 2.8f;
    if (weather == WK_STORM && frand() < s * 0.12f) lightningFlash = 0.8f;

    city.updateLights(s);
    updateTaxiDispatch(s);
    for (int i = 0; i < MAX_VEHICLES; ++i) {
        updateVehicle(vehicles[i], s);
    }
    updatePeds(s);

    eventRemaining -= s;
    eventTimer -= s;
    if (eventTimer <= 0.0f) {
        triggerEvent();
        eventTimer = 28.0f + frand() * 18.0f;
    }

    camIdle += dt;
    if (camIdle > 10.0f) {
        const Vehicle& tx = vehicles[0];
        if (camMode == CAM_FOLLOW) {
            camTargetX = tx.x + tx.vx * 0.4f;
            camTargetY = tx.y + tx.vy * 0.4f;
        } else if (camMode == CAM_OVERVIEW) {
            camTargetX = WORLD_W * 0.5f;
            camTargetY = WORLD_H * 0.5f;
        } else if (camMode == CAM_EVENT && eventRemaining > 0.0f) {
            camTargetX = eventX;
            camTargetY = eventY;
        } else if (camMode == CAM_CINEMATIC) {
            camTargetX = tx.x + std::cos(simTime * 0.25f) * 90.0f;
            camTargetY = tx.y + std::sin(simTime * 0.22f) * 60.0f;
        }
    }
    camX += (camTargetX - camX) * (dt * 4.5f > 1.0f ? 1.0f : dt * 4.5f);
    camY += (camTargetY - camY) * (dt * 4.5f > 1.0f ? 1.0f : dt * 4.5f);
}

} // namespace ac
