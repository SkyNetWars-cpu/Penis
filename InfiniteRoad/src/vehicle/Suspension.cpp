#include "Suspension.h"
#include "../core/Math.h"

namespace ir {

void Suspension::reset(VehicleState& v, float groundY) const {
    for (int i = 0; i < 4; ++i) {
        v.wheels[i].compression = 0.35f;
        v.wheels[i].prevCompression = 0.35f;
        v.wheels[i].velocity = 0.0f;
        v.wheels[i].groundY = groundY;
        v.wheels[i].spinAngle = 0.0f;
        v.wheels[i].grounded = true;
    }
    v.rideHeight = REST_LENGTH + WHEEL_RADIUS * 0.45f;
    v.verticalVel = 0.0f;
    v.pitch = 0.0f;
    v.roll = 0.0f;
}

void Suspension::update(VehicleState& v, const WorldStreamer& world, float dt,
                        bool& outBumpTrigger) const {
    outBumpTrigger = false;
    const float sinH = fastSin(v.heading);
    const float cosH = fastCos(v.heading);
    const Vec3 fwd{sinH, 0.0f, cosH};
    const Vec3 right{cosH, 0.0f, -sinH};

    // FL, FR, RL, RR offsets relative to vehicle center
    const float halfL = WHEEL_BASE * 0.5f;
    const float halfW = TRACK_WIDTH * 0.5f;
    const float localX[4] = {-halfW,  halfW, -halfW,  halfW};
    const float localZ[4] = { halfL,  halfL, -halfL, -halfL};

    float sumGroundY = 0.0f;
    int groundedCount = 0;
    float maxCompJump = 0.0f;

    for (int i = 0; i < 4; ++i) {
        Vec3 wp{
            v.pos.x + right.x * localX[i] + fwd.x * localZ[i],
            v.pos.y,
            v.pos.z + right.z * localX[i] + fwd.z * localZ[i]
        };

        RoadQueryResult rq = world.queryClosest(wp);
        float targetY = v.pos.y;
        float bumpVal = 0.0f;
        if (rq.valid) {
            bool onRoad = (std::fabs(rq.signedLat) <= rq.halfWidth + 1.25f) || rq.isBridge;
            targetY = onRoad ? rq.roadY : rq.terrainY;
            bumpVal = onRoad ? rq.bump : (rq.bump * 2.5f + 0.03f * fastSin(wp.x * 1.4f + wp.z * 0.9f));
        }

        // Micro-undulation scaled by wheel speed so suspension visibly works
        float speedFactor = clampf(std::fabs(v.speed) / 14.0f, 0.0f, 1.0f);
        targetY += bumpVal * (0.4f + 0.6f * speedFactor);

        WheelState& w = v.wheels[i];
        w.prevCompression = w.compression;
        w.groundY = targetY;

        float chassisCornerY = v.pos.y + REST_LENGTH -
                               (localZ[i] / halfL) * (v.pitch * 0.65f) +
                               (localX[i] / halfW) * (v.roll * 0.55f);
        float distToGround = chassisCornerY - targetY;
        float targetComp = clampf(1.0f - (distToGround / (REST_LENGTH * 1.45f)), 0.0f, 1.0f);

        float force = (targetComp - w.compression) * SPRING_K - w.velocity * DAMP_C;
        w.velocity += force * dt;
        w.compression = clampf(w.compression + w.velocity * dt, 0.0f, 1.0f);
        w.grounded = (distToGround <= REST_LENGTH * 1.40f);

        if (w.grounded) {
            sumGroundY += targetY;
            groundedCount++;
        }

        float jump = w.compression - w.prevCompression;
        if (jump > maxCompJump) maxCompJump = jump;

        // Spin tire strictly from longitudinal speed
        w.spinAngle = wrapAngle(w.spinAngle + (v.speed / WHEEL_RADIUS) * dt);
    }

    if (maxCompJump > 0.24f && std::fabs(v.speed) > 8.0f) {
        outBumpTrigger = true;
    }

    // Chassis vertical follow with smooth gravity settle
    // If every wheel loses contact, never use the airborne chassis height as
    // its own ground reference. That creates a self-sustaining hover state.
    float avgGroundY = 0.0f;
    if (groundedCount > 0) {
        avgGroundY = sumGroundY / static_cast<float>(groundedCount);
    } else {
        RoadQueryResult centerRq = world.queryClosest(v.pos);
        if (centerRq.valid) {
            bool centerOnRoad = std::fabs(centerRq.signedLat) <= centerRq.halfWidth + 1.25f ||
                                centerRq.isBridge || centerRq.isTunnel;
            avgGroundY = centerOnRoad ? centerRq.roadY : centerRq.terrainY;
        } else {
            avgGroundY = v.pos.y - REST_LENGTH;
        }
    }
    float avgCompression = 0.35f;
    if (groundedCount > 0) {
        float compSum = 0.0f;
        for (int i = 0; i < 4; ++i) compSum += v.wheels[i].compression;
        avgCompression = compSum * 0.25f;
    }
    // A more compressed spring supports the chassis upward; this closes the
    // feedback loop between wheel travel and body ride height instead of
    // letting the body hover at a fixed offset above the road.
    float desiredY = avgGroundY + 0.06f +
                     (avgCompression - 0.35f) * REST_LENGTH * 0.42f;
    float yErr = desiredY - v.pos.y;
    float vertAccel = yErr * 34.0f - v.verticalVel * 8.2f;
    v.verticalVel += vertAccel * dt;
    v.pos.y += v.verticalVel * dt;

    // Prevent sinking through road/terrain on steep crests or dips
    if (v.pos.y < avgGroundY - 0.18f) {
        v.pos.y = avgGroundY - 0.18f;
        if (v.verticalVel < 0.0f) v.verticalVel = 0.0f;
    } else if (v.pos.y > avgGroundY + 0.95f) {
        v.verticalVel -= 9.81f * dt;
    }

    // Dynamic body pitch (wheel compression diff + accel/brake load transfer)
    float frontComp = 0.5f * (v.wheels[0].compression + v.wheels[1].compression);
    float rearComp  = 0.5f * (v.wheels[2].compression + v.wheels[3].compression);
    float leftComp  = 0.5f * (v.wheels[0].compression + v.wheels[2].compression);
    float rightComp = 0.5f * (v.wheels[1].compression + v.wheels[3].compression);

    float latAccel = v.speed * v.angularVel;
    float targetPitch = clampf((frontComp - rearComp) * 0.10f - v.accel * 0.0085f, -0.10f, 0.10f);
    float targetRoll  = clampf((leftComp - rightComp) * 0.10f + latAccel * 0.0065f, -0.11f, 0.11f);

    float blend = clampf(dt * 9.0f, 0.0f, 1.0f);
    v.pitch = lerpf(v.pitch, targetPitch, blend);
    v.roll  = lerpf(v.roll,  targetRoll,  blend);
}

} // namespace ir
