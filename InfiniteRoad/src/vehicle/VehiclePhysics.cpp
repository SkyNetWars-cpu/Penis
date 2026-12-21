#include "VehiclePhysics.h"
#include "../core/Math.h"

namespace ir {

static constexpr float MAX_SPEED_MPS   = 44.0f; // ~158 km/h comfortable road-trip top speed
static constexpr float MAX_REV_MPS     = -9.5f;
static constexpr float ENGINE_ACCEL    = 11.2f;
static constexpr float BRAKE_DECEL     = 22.5f;
static constexpr float AERO_DRAG       = 0.0029f;
static constexpr float ROLLING_DRAG    = 0.42f;
static constexpr float OFFROAD_DRAG    = 2.85f;
static constexpr float MAX_STEER_RAD   = 0.56f;

void VehiclePhysics::reset(VehicleState& v, const Vec3& pos, float heading) {
    v = VehicleState{};
    v.pos = pos;
    v.heading = heading;
    v.gear = 1;
    v.rpm = 0.18f;
    v.lightsOn = false;
    suspension_.reset(v, pos.y);
    lastGrip_ = 1.0f;
    lastSignedLat_ = 0.0f;
}

float VehiclePhysics::surfaceGripFactor(SurfaceKind s) const {
    switch (s) {
        case SURF_ASPHALT:     return 1.00f;
        case SURF_CONCRETE:    return 0.96f;
        case SURF_COBBLESTONE: return 0.84f;
        case SURF_WET_ASPHALT: return 0.72f;
        case SURF_GRAVEL:      return 0.64f;
        case SURF_SNOW:        return 0.50f;
        default:               return 0.95f;
    }
}

void VehiclePhysics::updateGearbox(VehicleState& v, float dt) const {
    float absSpd = std::fabs(v.speed);
    if (v.speed < -0.5f) {
        v.gear = -1;
        v.rpm = clampf(0.22f + absSpd / 11.0f, 0.20f, 0.95f);
        return;
    }

    // 6-speed smooth automatic shift thresholds (m/s)
    const float up[6]   = {0.0f, 7.2f, 13.5f, 20.5f, 27.5f, 34.5f};
    const float span[6] = {7.2f, 7.6f, 8.2f,  8.8f,  9.5f, 12.5f};

    int targetGear = 1;
    for (int g = 5; g >= 1; --g) {
        if (absSpd >= up[g]) { targetGear = g + 1; break; }
    }
    v.gear = static_cast<int8_t>(clampf(static_cast<float>(targetGear), 1.0f, 6.0f));

    int idx = v.gear - 1;
    float base = up[idx];
    float targetRpm = clampf(0.20f + (absSpd - base) / span[idx] * 0.74f + v.throttle * 0.14f,
                             0.16f, 0.98f);
    v.rpm = lerpf(v.rpm, targetRpm, clampf(dt * 8.0f, 0.0f, 1.0f));
}

void VehiclePhysics::step(VehicleState& v, const DriveInput& in, const WorldStreamer& world,
                          float weatherGrip, float dt, float& outTripDist, bool& outBump) {
    dt = clampf(dt, 0.001f, 0.05f);
    v.throttle = clampf(in.throttle, 0.0f, 1.0f);
    v.brake    = clampf(in.brake, 0.0f, 1.0f);
    v.braking  = (v.brake > 0.12f) || in.handbrake;

    // Query road & terrain directly beneath vehicle
    RoadQueryResult rq = world.queryClosest(v.pos);
    float surfGrip = rq.valid ? surfaceGripFactor(rq.surface) : 0.92f;
    float latDist = rq.valid ? std::fabs(rq.signedLat) : 0.0f;
    lastSignedLat_ = rq.valid ? rq.signedLat : 0.0f;

    float roadHalf = rq.valid ? rq.halfWidth : 5.5f;
    bool offRoad = rq.valid && !rq.isBridge && !rq.isTunnel && (latDist > roadHalf + 0.85f);
    v.offRoadFactor = offRoad ? clampf((latDist - (roadHalf + 0.85f)) / 4.0f, 0.0f, 1.0f) : 0.0f;
    if (offRoad) surfGrip *= lerpf(1.0f, 0.68f, v.offRoadFactor);

    lastGrip_ = clampf(surfGrip * weatherGrip, 0.32f, 1.05f);

    // Steering response scales cleanly with speed (stable at highway speed!)
    float absSpd = std::fabs(v.speed);
    float spdAtten = 1.0f / (1.0f + absSpd * 0.036f);
    float targetSteer = clampf(in.steer, -1.0f, 1.0f) * MAX_STEER_RAD * spdAtten;
    v.steerAngle = lerpf(v.steerAngle, targetSteer, clampf(dt * 10.5f, 0.0f, 1.0f));

    // Longitudinal acceleration, aerodynamic drag, rolling & off-road resistance, slope gravity
    float prevSpeed = v.speed;
    float driveForce = v.throttle * ENGINE_ACCEL * (1.0f - 0.58f * clampf(absSpd / MAX_SPEED_MPS, 0.0f, 1.0f));
    float slopeSin = rq.valid ? clampf(rq.tangent.y, -0.35f, 0.35f) : 0.0f;
    float accel = driveForce - slopeSin * 6.8f;

    if (v.brake > 0.01f) {
        if (v.speed > 0.4f) {
            accel -= v.brake * BRAKE_DECEL * lastGrip_;
        } else {
            // Smooth reverse if held stationary
            accel -= v.brake * 6.5f;
        }
    }
    if (in.handbrake && v.speed > 0.3f) {
        accel -= 16.0f * lastGrip_;
    }

    float sign = (v.speed >= 0.0f) ? 1.0f : -1.0f;
    float drag = AERO_DRAG * v.speed * absSpd + sign * (ROLLING_DRAG + OFFROAD_DRAG * v.offRoadFactor);
    if (absSpd < 0.25f && v.throttle < 0.02f && v.brake < 0.02f) {
        v.speed = 0.0f;
        accel = 0.0f;
    } else {
        v.speed += (accel - drag) * dt;
    }
    v.speed = clampf(v.speed, MAX_REV_MPS, MAX_SPEED_MPS);
    v.accel = clampf((v.speed - prevSpeed) / dt, -28.0f, 20.0f);

    // Bicycle-model turning rate with lateral grip limit
    float turnRate = (v.speed / Suspension::WHEEL_BASE) * std::tan(v.steerAngle);
    float maxYawRate = (9.81f * lastGrip_ * (in.handbrake ? 1.35f : 1.0f)) / (absSpd + 4.5f);
    turnRate = clampf(turnRate, -maxYawRate, maxYawRate);
    v.angularVel = lerpf(v.angularVel, turnRate, clampf(dt * 11.0f, 0.0f, 1.0f));
    v.heading = wrapAngle(v.heading + v.angularVel * dt);

    // Velocity vector with subtle lateral slip on low-grip surfaces (wet/snow/gravel)
    Vec3 fwd{fastSin(v.heading), 0.0f, fastCos(v.heading)};
    Vec3 desiredVel{fwd.x * v.speed, 0.0f, fwd.z * v.speed};
    float latGripRate = clampf(dt * (4.2f + 7.5f * lastGrip_ * (in.handbrake ? 0.55f : 1.0f)), 0.0f, 1.0f);
    v.vel.x = lerpf(v.vel.x, desiredVel.x, latGripRate);
    v.vel.z = lerpf(v.vel.z, desiredVel.z, latGripRate);
    v.vel.y = 0.0f;

    v.pos.x += v.vel.x * dt;
    v.pos.z += v.vel.z * dt;

    // Soft guardrail boundary on bridges/tunnels and far off-road envelope (18 m)
    if (rq.valid) {
        float limit = (rq.isBridge || rq.isTunnel) ? (rq.halfWidth - 0.95f) : (rq.halfWidth + 14.0f);
        float dx = v.pos.x - rq.roadCenter.x;
        float dz = v.pos.z - rq.roadCenter.z;
        float newLat = dx * rq.right.x + dz * rq.right.z;
        if (std::fabs(newLat) > limit) {
            float push = (newLat > 0.0f) ? (limit - newLat) : (-limit - newLat);
            v.pos.x += rq.right.x * push;
            v.pos.z += rq.right.z * push;

            float impactSpd = std::fabs(v.speed);
            if (impactSpd > 6.0f && (rq.isBridge || rq.isTunnel)) {
                v.damage = clampf(v.damage + impactSpd * 0.09f, 0.0f, 100.0f);
                v.speed *= 0.88f;
            }
            // Gently align heading along corridor so the car never gets pinned
            float roadYaw = std::atan2(rq.tangent.x, rq.tangent.z);
            v.heading = wrapAngle(v.heading + angleDiff(v.heading, roadYaw) * clampf(dt * 5.0f, 0.0f, 1.0f));
        }

        // Track forward distance traveled along the streamed road
        if (rq.distAlongTrip > outTripDist) {
            outTripDist = rq.distAlongTrip;
        }
    }

    updateGearbox(v, dt);
    suspension_.update(v, world, dt, outBump);
}

} // namespace ir
