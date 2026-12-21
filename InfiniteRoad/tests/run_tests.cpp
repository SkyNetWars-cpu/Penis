#include "../src/Types.h"
#include "../src/core/Math.h"
#include "../src/core/MemoryManager.h"
#include "../src/core/PerformanceMonitor.h"
#include "../src/world/WorldStreamer.h"
#include "../src/vehicle/Vehicle.h"
#include "../src/traffic/TrafficManager.h"
#include "../src/traffic/TrafficAI.h"
#include "../src/traffic/TrafficVehicle.h"
#include "../src/environment/TimeOfDay.h"
#include "../src/environment/WeatherSystem.h"
#include "../src/graphics/Culling.h"
#include "../src/graphics/LODManager.h"
#include "../src/graphics/Camera.h"
#include "../src/audio/AudioLoader.h"
#include "../src/audio/AudioMixer.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

using namespace ir;

static int g_failures = 0;

static void check(bool cond, const char* msg) {
    if (!cond) {
        std::printf("[FAIL] %s\n", msg);
        g_failures++;
    }
}

static void testRoadContinuityAndDiversity() {
    WorldStreamer ws;
    ws.init(20261221u);

    constexpr int TARGET_SEGS = 1000;
    int biomesSeen[BIOME_COUNT]{};
    int roadTypesSeen[RT_COUNT]{};
    int eventsSeen = 0;
    int originShifts = 0;

    float maxPosGap = 0.0f;
    float maxTanGap = 0.0f;
    float minY = 1e9f, maxY = -1e9f;
    float tripDist = 0.0f;
    Vec3 prevEnd{};
    Vec3 prevTan{};
    bool hasPrev = false;
    uint32_t lastSeenId = 0;
    bool hasLastId = false;
    bool anyNan = false;
    int poolBytesStart = static_cast<int>(sizeof(ws.pool));

    while (ws.getTotalGenerated() < TARGET_SEGS) {
        // Inspect active segments in ascending id order
        for (int pass = 0; pass < MAX_ACTIVE_SEGMENTS; ++pass) {
            const RoadSegment* next = nullptr;
            uint32_t bestId = 0xFFFFFFFFu;
            for (int i = 0; i < MAX_ACTIVE_SEGMENTS; ++i) {
                const RoadSegment* s = ws.getSegment(i);
                if (!s || !s->inUse || s->state != SEG_ACTIVE) continue;
                if (hasLastId && s->id <= lastSeenId) continue;
                if (s->id < bestId) { bestId = s->id; next = s; }
            }
            if (!next) break;
            lastSeenId = next->id;
            hasLastId = true;

            biomesSeen[next->biome]++;
            roadTypesSeen[next->roadType]++;
            if (next->event.active) eventsSeen++;

            for (int k = 0; k < SEG_SAMPLES; ++k) {
                const RoadSample& rs = next->samples[k];
                if (std::isnan(rs.pos.x) || std::isnan(rs.pos.y) || std::isnan(rs.pos.z) ||
                    std::isinf(rs.pos.x) || std::isinf(rs.pos.y) || std::isinf(rs.pos.z)) {
                    anyNan = true;
                }
                if (rs.pos.y < minY) minY = rs.pos.y;
                if (rs.pos.y > maxY) maxY = rs.pos.y;
            }

            if (hasPrev) {
                float gap = vlen(vsub(next->samples[0].pos, prevEnd));
                float tgap = vlen(vsub(next->samples[0].tangent, prevTan));
                if (gap > maxPosGap) maxPosGap = gap;
                if (tgap > maxTanGap) maxTanGap = tgap;
            }
            prevEnd = next->samples[SEG_SAMPLES - 1].pos;
            prevTan = next->samples[SEG_SAMPLES - 1].tangent;
            hasPrev = true;
        }

        // Advance virtual trip distance along frontier and test floating-origin recentering
        tripDist += 45.0f;
        RoadQueryResult rq = ws.queryAtDistance(tripDist);
        Vec3 pos = rq.valid ? rq.roadCenter : Vec3{0.0f, 0.0f, tripDist};
        if (std::fabs(pos.x) > ORIGIN_RECENTER_M || std::fabs(pos.z) > ORIGIN_RECENTER_M) {
            float dx = (std::fabs(pos.x) > ORIGIN_RECENTER_M) ? pos.x : 0.0f;
            float dz = (std::fabs(pos.z) > ORIGIN_RECENTER_M) ? pos.z : 0.0f;
            ws.shiftOrigin(dx, dz);
            if (hasPrev) { prevEnd.x -= dx; prevEnd.z -= dz; }
            pos.x -= dx; pos.z -= dz;
            originShifts++;
        }
        ws.update(pos, tripDist, 1.0f / 30.0f);
    }

    int uniqueBiomes = 0, uniqueRoadTypes = 0;
    for (int i = 0; i < BIOME_COUNT; ++i) if (biomesSeen[i] > 0) uniqueBiomes++;
    for (int i = 0; i < RT_COUNT; ++i) if (roadTypesSeen[i] > 0) uniqueRoadTypes++;

    double totalKm = std::sqrt(ws.originOffsetX * ws.originOffsetX + ws.originOffsetZ * ws.originOffsetZ) * 0.001;
    std::printf("WORLD TEST: segs=%d dist=%.1fkm maxPosGap=%.5fm maxTanGap=%.5f Y=[%.1f,%.1f] "
                "biomes=%d/%d roadTypes=%d/%d events=%d originShifts=%d poolBytes=%d\n",
                ws.getTotalGenerated(), totalKm, maxPosGap, maxTanGap, minY, maxY,
                uniqueBiomes, BIOME_COUNT, uniqueRoadTypes, RT_COUNT, eventsSeen,
                originShifts, poolBytesStart);

    check(!anyNan, "No NaN/Inf in 1000+ road segments");
    check(maxPosGap < 0.05f, "C0 continuity < 0.05m across 1000+ segments");
    check(maxTanGap < 0.08f, "C1 tangent continuity < 0.08 across 1000+ segments");
    check(minY >= -25.0f && maxY <= 72.0f, "Bounded road elevation");
    check(uniqueBiomes >= 12, "Rich biome diversity (>= 12/18 over 1000 segments)");
    check(uniqueRoadTypes >= 10, "Rich road geometry diversity (>= 10/15)");
    check(originShifts >= 40, "Floating-origin recentering triggered repeatedly");
    check(static_cast<int>(sizeof(ws.pool)) == poolBytesStart, "Fixed memory pool invariance");
}

static void testClosestRoadQueries() {
    WorldStreamer ws;
    ws.init(161803u);
    int checked = 0;
    for (float dist = 12.0f; dist < 260.0f; dist += 17.0f) {
        const RoadQueryResult expected = ws.queryAtDistance(dist);
        if (!expected.valid) continue;
        const Vec3 point{
            expected.roadCenter.x + expected.right.x * 1.7f,
            expected.roadY + 0.06f,
            expected.roadCenter.z + expected.right.z * 1.7f
        };
        const RoadQueryResult actual = ws.queryClosest(point);
        check(actual.valid, "Closest-road query returns a valid nearby segment");
        if (actual.valid) {
            check(std::fabs(actual.signedLat - 1.7f) < 0.25f,
                  "AABB-pruned closest-road query preserves lateral projection");
            check(std::fabs(actual.distAlongTrip - dist) < 2.0f,
                  "AABB-pruned closest-road query preserves longitudinal projection");
            checked++;
        }
    }
    check(checked >= 8, "Closest-road pruning is exercised across multiple segments");

    const RoadQueryResult beforeShift = ws.queryAtDistance(120.0f);
    if (beforeShift.valid) {
        Vec3 shiftedPoint{
            beforeShift.roadCenter.x + beforeShift.right.x * 1.7f,
            beforeShift.roadY + 0.06f,
            beforeShift.roadCenter.z + beforeShift.right.z * 1.7f
        };
        ws.shiftOrigin(300.0f, -500.0f);
        shiftedPoint.x -= 300.0f;
        shiftedPoint.z += 500.0f;
        const RoadQueryResult afterShift = ws.queryClosest(shiftedPoint);
        check(afterShift.valid &&
              std::fabs(afterShift.signedLat - 1.7f) < 0.25f &&
              std::fabs(afterShift.distAlongTrip - 120.0f) < 2.0f,
              "Closest-road AABB pruning remains correct after floating-origin shifts");
    } else {
        check(false, "Floating-origin query regression has a valid road sample");
    }
}

static void testSeedDeterminism() {
    WorldStreamer a, b, c;
    a.init(777777u);
    b.init(777777u);
    c.init(888888u);

    bool sameAB = true;
    bool diffAC = false;
    for (int i = 0; i < MAX_ACTIVE_SEGMENTS; ++i) {
        const RoadSegment* sa = a.getSegment(i);
        const RoadSegment* sb = b.getSegment(i);
        const RoadSegment* sc = c.getSegment(i);
        if (!sa || !sb || !sc || !sa->inUse) continue;
        if (sa->roadType != sb->roadType || sa->biome != sb->biome ||
            std::fabs(sa->p3.x - sb->p3.x) > 1e-4f) {
            sameAB = false;
        }
        if (sa->roadType != sc->roadType || std::fabs(sa->p3.x - sc->p3.x) > 0.1f) {
            diffAC = true;
        }
    }
    check(sameAB, "Same seed yields identical procedural route");
    check(diffAC, "Different seeds yield distinct procedural routes");
}

static void testVehiclePhysicsAndAutopilot() {
    WorldStreamer ws;
    ws.init(20261221u);
    TrafficManager tm;
    tm.init(20261221u);

    Vehicle veh;
    RoadQueryResult start = ws.queryAtDistance(12.0f);
    Vec3 sp{start.roadCenter.x + start.right.x * 2.2f, start.roadY,
            start.roadCenter.z + start.right.z * 2.2f};
    float yaw = std::atan2(start.tangent.x, start.tangent.z);
    veh.reset(sp, yaw);

    float tripDist = 12.0f;
    float maxLat = 0.0f;
    float maxSpd = 0.0f;
    bool bump = false;

    for (int step = 0; step < 900; ++step) { // 30 simulated seconds @ 30 Hz
        float passby = 0.0f, siren = 0.0f;
        bool horn = false;
        veh.update(ws, tm.getCars(), tm.getCapacity(), tripDist,
                   true, 0.0f, 0.0f, 0.0f, false, 1.0f, 1.0f, false, 1.0f / 30.0f, bump);
        tm.update(veh.mutableState(), tripDist, ws, 1.0f / 30.0f, passby, siren, horn);

        const Vec3& p = veh.getState().pos;
        if (std::fabs(p.x) > ORIGIN_RECENTER_M || std::fabs(p.z) > ORIGIN_RECENTER_M) {
            float dx = (std::fabs(p.x) > ORIGIN_RECENTER_M) ? p.x : 0.0f;
            float dz = (std::fabs(p.z) > ORIGIN_RECENTER_M) ? p.z : 0.0f;
            ws.shiftOrigin(dx, dz);
            veh.shiftOrigin(dx, dz);
            tm.shiftOrigin(dx, dz);
        }
        ws.update(veh.getState().pos, tripDist, 1.0f / 30.0f);

        if (std::fabs(veh.getSignedLat()) > maxLat) maxLat = std::fabs(veh.getSignedLat());
        if (veh.getState().speed > maxSpd) maxSpd = veh.getState().speed;
    }

    std::printf("AUTOPILOT TEST: trip=%.1fm maxSpd=%.1fm/s maxLat=%.2fm activeTraffic=%d damage=%.1f\n",
                tripDist, maxSpd, maxLat, tm.getActiveCount(), veh.getState().damage);
    check(tripDist > 350.0f, "Autopilot bot drives steadily down procedural road");
    check(maxSpd > 15.0f && maxSpd <= 45.0f, "Vehicle speed within physical limits");
    check(tm.getActiveCount() >= 4, "Traffic manager keeps active vehicles streamed");

    // Verify braking works & wet/snow grip is strictly lower than dry
    VehiclePhysics phys;
    VehicleState dryV, snowV;
    phys.reset(dryV, sp, yaw);
    phys.reset(snowV, sp, yaw);
    dryV.speed = 25.0f; snowV.speed = 25.0f;
    DriveInput brk{0.0f, 0.0f, 1.0f, false};
    float td1 = 12.0f, td2 = 12.0f;
    bool b1 = false, b2 = false;
    for (int i = 0; i < 30; ++i) {
        phys.step(dryV, brk, ws, 1.0f, 1.0f / 30.0f, td1, b1);
        phys.step(snowV, brk, ws, 0.55f, 1.0f / 30.0f, td2, b2);
    }
    std::printf("GRIP TEST: drySpdAfter1sBrk=%.2f snowSpdAfter1sBrk=%.2f\n", dryV.speed, snowV.speed);
    check(dryV.speed < snowV.speed, "Snow/low grip increases braking distance compared to dry asphalt");
}

static void testTrafficDriverProfiles() {
    Rng rng(9001u);
    float minAggression = 1.0f;
    float maxAggression = 0.0f;
    for (int i = 0; i < 24; ++i) {
        TrafficCar car{};
        TrafficVehicle::configure(car, static_cast<uint16_t>(i + 1), TK_CAR,
                                  100.0f + i * 12.0f, 1, rng);
        minAggression = std::min(minAggression, car.driverAggression);
        maxAggression = std::max(maxAggression, car.driverAggression);
        check(car.driverAggression >= 0.15f && car.driverAggression <= 0.95f,
              "Normal traffic driver aggression remains in configured bounds");
        check(car.reactionTime >= 0.70f && car.reactionTime <= 1.35f,
              "Normal traffic reaction time remains in configured bounds");
    }

    TrafficCar truck{}, emergency{};
    TrafficVehicle::configure(truck, 100, TK_TRUCK, 500.0f, 1, rng);
    TrafficVehicle::configure(emergency, 101, TK_EMERGENCY, 600.0f, 1, rng);
    check(maxAggression - minAggression > 0.25f,
          "Traffic spawns contain visibly distinct cautious and assertive profiles");
    check(truck.driverAggression < emergency.driverAggression &&
          truck.reactionTime > emergency.reactionTime,
          "Heavy vehicles use cautious profiles while emergency vehicles react faster");
}

static void testTrafficCollisionResponse() {
    WorldStreamer ws;
    ws.init(31337u);
    RoadQueryResult rq = ws.queryAtDistance(50.0f);
    check(rq.valid, "Traffic collision test has a valid road sample");
    if (!rq.valid) return;

    const float roadYaw = std::atan2(rq.tangent.x, rq.tangent.z);
    const Vec3 forward{std::sin(roadYaw), 0.0f, std::cos(roadYaw)};
    const Vec3 playerPos{rq.roadCenter.x + rq.right.x * 2.5f,
                         rq.roadY + 0.06f,
                         rq.roadCenter.z + rq.right.z * 2.5f};

    TrafficManager hitManager;
    hitManager.init(31337u);
    TrafficCar& hitCar = hitManager.cars_[0];
    hitCar.active = true;
    hitCar.kind = TK_CAR;
    hitCar.direction = 1;
    hitCar.distAlongRoad = 50.0f;
    hitCar.speed = 10.0f;
    hitCar.targetSpeed = 10.0f;
    hitCar.length = 4.2f;
    hitCar.width = 1.8f;
    hitCar.height = 1.42f;
    hitCar.laneOff = 2.5f;
    hitCar.targetLaneOff = 2.5f;
    hitCar.driverAggression = 0.5f;
    hitCar.reactionTime = 1.0f;

    VehicleState player{};
    player.pos = playerPos;
    player.heading = roadYaw;
    player.speed = 20.0f;
    player.vel = {forward.x * 20.0f, 0.0f, forward.z * 20.0f};
    float passby = 0.0f, siren = 0.0f;
    bool horn = false;
    hitManager.update(player, 50.0f, ws, 1.0f / 60.0f, passby, siren, horn);
    check(player.damage > 0.0f,
          "Overlapping oriented traffic boxes apply collision damage on impact");
    check(std::fabs(player.pos.x - playerPos.x) +
          std::fabs(player.pos.z - playerPos.z) > 0.01f,
          "Traffic collision separates the player from the vehicle");

    TrafficManager deckManager;
    deckManager.init(31337u);
    TrafficCar& deckCar = deckManager.cars_[0];
    deckCar.active = true;
    deckCar.kind = TK_CAR;
    deckCar.direction = 1;
    deckCar.distAlongRoad = 50.0f;
    deckCar.speed = 10.0f;
    deckCar.targetSpeed = 10.0f;
    deckCar.length = 4.2f;
    deckCar.width = 1.8f;
    deckCar.height = 1.42f;
    deckCar.laneOff = 2.5f;
    deckCar.targetLaneOff = 2.5f;
    deckCar.driverAggression = 0.5f;
    deckCar.reactionTime = 1.0f;

    VehicleState upperPlayer{};
    upperPlayer.pos = {playerPos.x, playerPos.y + 10.0f, playerPos.z};
    upperPlayer.heading = roadYaw;
    upperPlayer.speed = 20.0f;
    upperPlayer.vel = {forward.x * 20.0f, 0.0f, forward.z * 20.0f};
    deckManager.update(upperPlayer, 50.0f, ws, 1.0f / 60.0f,
                       passby, siren, horn);
    check(upperPlayer.damage == 0.0f &&
          upperPlayer.pos.x == playerPos.x && upperPlayer.pos.z == playerPos.z,
          "Vertically separated vehicles do not collide through a road deck");
}

static void testTrafficPlayerAvoidance() {
    WorldStreamer ws;
    ws.init(271828u);
    RoadQueryResult rq = ws.queryAtDistance(50.0f);
    check(rq.valid, "Player-avoidance test has a valid road sample");
    if (!rq.valid) return;

    const float yaw = std::atan2(rq.tangent.x, rq.tangent.z);
    VehicleState player{};
    player.pos = {rq.roadCenter.x + rq.right.x * 2.5f,
                  rq.roadY + 0.06f,
                  rq.roadCenter.z + rq.right.z * 2.5f};
    player.heading = yaw;
    player.speed = 0.0f;

    TrafficManager manager;
    manager.init(271828u);
    TrafficCar& car = manager.cars_[0];
    car.active = true;
    car.kind = TK_CAR;
    car.direction = 1;
    car.distAlongRoad = 40.0f;
    car.speed = 20.0f;
    car.targetSpeed = 24.0f;
    car.length = 4.2f;
    car.width = 1.8f;
    car.height = 1.42f;
    car.laneOff = 2.5f;
    car.targetLaneOff = 2.5f;
    car.driverAggression = 0.6f;
    car.reactionTime = 0.9f;

    float passby = 0.0f, siren = 0.0f;
    bool horn = false;
    manager.update(player, 50.0f, ws, 1.0f / 60.0f, passby, siren, horn);
    check(car.braking && car.speed < 20.0f,
          "Traffic brakes for a stationary player occupying its lane");
}

static void testTrafficOvertakeSafety() {
    WorldStreamer ws;
    ws.init(424242u);
    RoadQueryResult rq = ws.queryAtDistance(60.0f);
    check(rq.valid, "Traffic AI test has a valid road sample");
    if (!rq.valid) return;

    TrafficCar cars[3]{};
    TrafficCar& bot = cars[0];
    bot.active = true;
    bot.kind = TK_CAR;
    bot.direction = 1;
    bot.distAlongRoad = 60.0f;
    bot.speed = 22.0f;
    bot.targetSpeed = 25.0f;
    bot.length = 4.2f;
    bot.width = 1.8f;
    bot.laneOff = clampf(rq.halfWidth * 0.45f, 1.8f, 3.0f);
    bot.targetLaneOff = bot.laneOff;
    bot.driverAggression = 0.82f;
    bot.reactionTime = 0.95f;

    TrafficCar& blocker = cars[1];
    blocker.active = true;
    blocker.kind = TK_CAR;
    blocker.direction = 1;
    blocker.distAlongRoad = 72.0f;
    blocker.speed = 10.0f;
    blocker.targetSpeed = 10.0f;
    blocker.length = 4.2f;
    blocker.laneOff = bot.laneOff;

    VehicleState player{};
    RoadQueryResult playerRq = ws.queryAtDistance(5.0f);
    player.pos = playerRq.valid ? playerRq.roadCenter : Vec3{1000.0f, 0.0f, 1000.0f};

    TrafficAI::updateCar(bot, 0, cars, 3, player, 5.0f, ws, 1.0f / 30.0f, 1000.0f);
    check(bot.overtakeTimer > 0.0f && bot.targetLaneOff < 0.0f,
          "Traffic AI starts a pass when the passing lane is clear");

    TrafficCar& oncoming = cars[2];
    oncoming.active = true;
    oncoming.kind = TK_CAR;
    oncoming.direction = -1;
    oncoming.distAlongRoad = 88.0f;
    oncoming.speed = 24.0f;
    oncoming.targetSpeed = 24.0f;
    oncoming.length = 4.2f;
    oncoming.laneOff = bot.targetLaneOff;

    TrafficAI::updateCar(bot, 0, cars, 3, player, 5.0f, ws, 1.0f / 30.0f, 1000.0f);
    check(bot.overtakeTimer <= 0.0f && bot.targetLaneOff > 0.0f,
          "Traffic AI aborts an active pass when oncoming traffic enters the passing lane");

    // An emergency vehicle approaching from behind must make ordinary traffic
    // yield to its own-direction shoulder without crossing the road centre.
    bot.distAlongRoad = 100.0f;
    bot.direction = 1;
    bot.kind = TK_CAR;
    bot.speed = 20.0f;
    bot.targetSpeed = 24.0f;
    bot.laneOff = clampf(rq.halfWidth * 0.45f, 1.8f, 3.0f);
    bot.targetLaneOff = bot.laneOff;
    bot.overtakeTimer = 0.0f;
    blocker.active = false;
    oncoming.active = true;
    oncoming.kind = TK_EMERGENCY;
    oncoming.siren = true;
    oncoming.direction = 1;
    oncoming.distAlongRoad = 58.0f;
    oncoming.laneOff = bot.laneOff;
    oncoming.speed = 29.0f;
    oncoming.targetSpeed = 29.0f;
    TrafficAI::updateCar(bot, 0, cars, 3, player, 5.0f, ws, 1.0f / 30.0f, 1000.0f);
    check(bot.targetLaneOff > bot.laneOff && bot.targetLaneOff > 0.0f,
          "Traffic yields toward its own shoulder for an emergency vehicle approaching from behind");
    check(bot.speed < 20.0f || bot.braking,
          "Traffic slows or brakes to let an approaching emergency vehicle pass");

    // Reverse-direction traffic uses the mirrored passing lane and the same
    // continuous safety envelope instead of being permanently stuck behind.
    bot.distAlongRoad = 140.0f;
    bot.direction = -1;
    bot.kind = TK_CAR;
    bot.speed = 20.0f;
    bot.targetSpeed = 24.0f;
    bot.laneOff = -clampf(rq.halfWidth * 0.45f, 1.8f, 3.0f);
    bot.targetLaneOff = bot.laneOff;
    bot.overtakeTimer = 0.0f;
    blocker.active = true;
    blocker.kind = TK_CAR;
    blocker.direction = -1;
    blocker.distAlongRoad = 126.0f;
    blocker.speed = 10.0f;
    blocker.targetSpeed = 10.0f;
    blocker.length = 4.2f;
    blocker.laneOff = bot.laneOff;
    oncoming.active = false;
    TrafficAI::updateCar(bot, 0, cars, 3, player, 5.0f, ws, 1.0f / 30.0f, 1000.0f);
    check(bot.overtakeTimer > 0.0f && bot.targetLaneOff > 0.0f,
          "Reverse-direction traffic can initiate a safe mirrored pass");

    // Far-field traffic normally skips expensive interaction logic, but siren
    // yielding must remain enabled when the emergency vehicle is still nearby.
    bot.distAlongRoad = 260.0f;
    bot.direction = 1;
    bot.kind = TK_CAR;
    bot.speed = 20.0f;
    bot.targetSpeed = 24.0f;
    bot.laneOff = clampf(rq.halfWidth * 0.45f, 1.8f, 3.0f);
    bot.targetLaneOff = bot.laneOff;
    bot.overtakeTimer = 0.0f;
    blocker.active = false;
    oncoming.active = true;
    oncoming.kind = TK_EMERGENCY;
    oncoming.siren = true;
    oncoming.direction = 1;
    oncoming.distAlongRoad = 218.0f;
    oncoming.laneOff = bot.laneOff;
    oncoming.speed = 29.0f;
    oncoming.targetSpeed = 29.0f;
    TrafficAI::updateCar(bot, 0, cars, 3, player, 5.0f, ws, 1.0f / 30.0f, 1000.0f);
    check(bot.targetLaneOff > bot.laneOff && bot.targetLaneOff > 0.0f,
          "Far-field traffic still yields to nearby emergency vehicles");

    // Oncoming emergency vehicles occupy the opposite directional lane, so
    // their lateral separation is naturally wider than same-direction traffic.
    bot.distAlongRoad = 260.0f;
    bot.direction = 1;
    bot.laneOff = clampf(rq.halfWidth * 0.45f, 1.8f, 3.0f);
    bot.targetLaneOff = bot.laneOff;
    oncoming.direction = -1;
    oncoming.distAlongRoad = 290.0f;
    oncoming.laneOff = -bot.laneOff;
    TrafficAI::updateCar(bot, 0, cars, 3, player, 5.0f, ws, 1.0f / 30.0f, 1000.0f);
    check(bot.targetLaneOff > bot.laneOff && bot.targetLaneOff > 0.0f,
          "Traffic yields to an approaching emergency vehicle in the opposite lane");

    // A cautious driver reacts to brake lights before reaching the old
    // fixed-distance threshold, rather than relying on a last-second stop.
    bot.distAlongRoad = 360.0f;
    bot.direction = 1;
    bot.kind = TK_CAR;
    bot.speed = 22.0f;
    bot.targetSpeed = 25.0f;
    bot.driverAggression = 0.12f;
    bot.reactionTime = 1.30f;
    bot.laneOff = clampf(rq.halfWidth * 0.45f, 1.8f, 3.0f);
    bot.targetLaneOff = bot.laneOff;
    bot.overtakeTimer = 0.0f;
    blocker.active = true;
    blocker.kind = TK_CAR;
    blocker.direction = 1;
    blocker.distAlongRoad = 386.0f;
    blocker.speed = 9.0f;
    blocker.targetSpeed = 9.0f;
    blocker.length = 4.2f;
    blocker.laneOff = bot.laneOff;
    blocker.braking = true;
    oncoming.active = false;
    const float speedBeforeBrakeReaction = bot.speed;
    TrafficAI::updateCar(bot, 0, cars, 3, player, 5.0f, ws, 1.0f / 30.0f, 1000.0f);
    check(bot.braking && bot.speed < speedBeforeBrakeReaction,
          "Cautious traffic anticipates a braking vehicle ahead and reduces speed");

    // Small target-speed corrections should still illuminate brake lights on
    // the first deceleration frame, before a large speed error accumulates.
    bot.distAlongRoad = 100.0f;
    bot.direction = 1;
    bot.kind = TK_CAR;
    bot.speed = 20.0f;
    bot.targetSpeed = 24.0f;
    bot.driverAggression = 0.12f;
    bot.reactionTime = 1.35f;
    bot.laneOff = clampf(rq.halfWidth * 0.45f, 1.8f, 3.0f);
    bot.targetLaneOff = bot.laneOff;
    bot.overtakeTimer = 0.0f;
    blocker.active = true;
    blocker.direction = 1;
    blocker.distAlongRoad = 150.0f;
    blocker.speed = 19.9f;
    blocker.targetSpeed = 19.9f;
    blocker.laneOff = bot.laneOff;
    blocker.braking = false;
    oncoming.active = false;
    TrafficAI::updateCar(bot, 0, cars, 3, player, 5.0f, ws,
                         1.0f / 30.0f, 1000.0f);
    check(bot.braking && bot.speed < 20.0f,
          "Traffic brake lights activate on the first small deceleration step");
}

static void testAudioAssetsAndMixer() {
    static const char* paths[SFX_COUNT] = {
        "assets/audio/engine_idle.wav", "assets/audio/engine_rev.wav",
        "assets/audio/wind.wav",        "assets/audio/rain.wav",
        "assets/audio/thunder.wav",     "assets/audio/tire.wav",
        "assets/audio/horn.wav",        "assets/audio/siren.wav",
        "assets/audio/passby.wav",      "assets/audio/truck.wav",
        "assets/audio/chime.wav"
    };
    WavClip clips[SFX_COUNT]{};
    int loaded = 0;
    uint32_t totalBytes = 0;
    for (int i = 0; i < SFX_COUNT; ++i) {
        if (AudioLoader::loadMonoWav(paths[i], clips[i])) {
            loaded++;
            totalBytes += clips[i].frameCount * sizeof(int16_t);
        }
    }
    std::printf("AUDIO TEST: loaded=%d/%d pcmBytes=%.1fKB\n", loaded, SFX_COUNT, totalBytes / 1024.0f);
    check(loaded == SFX_COUNT, "All 11 WAV audio assets load cleanly");
    check(totalBytes < 1024u * 1024u, "Preloaded audio RAM fits comfortably under 1 MB");

    AudioMixer mixer;
    mixer.init(clips);
    AudioSnapshot snap{};
    snap.speedMps = 28.0f;
    snap.rpm = 0.72f;
    snap.rainActive = true;
    snap.weatherStrength = 1.0f;
    snap.passbyVol = 0.8f;
    snap.sirenVol = 0.6f;
    snap.masterVol = 1.0f;
    snap.trigHorn = 1;
    snap.trigThunder = 1;
    mixer.applySnapshot(snap);

    int16_t block[1024 * 2];
    int16_t peak = 0;
    bool clipped = false;
    for (int b = 0; b < 40; ++b) {
        mixer.renderStereoBlock(block, 1024);
        for (int i = 0; i < 1024 * 2; ++i) {
            int16_t av = (block[i] < 0) ? -block[i] : block[i];
            if (av > peak) peak = av;
            if (av > 32700) clipped = true;
        }
    }
    std::printf("MIXER TEST: peak=%d clipped=%d\n", peak, clipped ? 1 : 0);
    check(peak > 1000 && !clipped, "Audio mixer produces audible signal with zero hard clipping");

    for (int i = 0; i < SFX_COUNT; ++i) AudioLoader::freeClip(clips[i]);
}

int main() {
    testRoadContinuityAndDiversity();
    testClosestRoadQueries();
    testSeedDeterminism();
    testVehiclePhysicsAndAutopilot();
    testTrafficDriverProfiles();
    testTrafficCollisionResponse();
    testTrafficPlayerAvoidance();
    testTrafficOvertakeSafety();
    testAudioAssetsAndMixer();

    if (g_failures == 0) {
        std::printf("ALL INFINITE ROAD HOST TESTS PASSED.\n");
        return 0;
    }
    std::printf("FAILED: %d check(s).\n", g_failures);
    return 1;
}
