#include "Camera.h"
#include "../core/Math.h"

namespace ir {

void ThirdPersonCamera::reset(const VehicleState& v) {
    smoothYaw_ = v.heading;
    orbitYawOffset_ = 0.0f;
    orbitPitchOffset_ = 0.0f;
    float s = fastSin(v.heading);
    float c = fastCos(v.heading);
    pos_ = {v.pos.x - s * 8.6f, v.pos.y + 3.4f, v.pos.z - c * 8.6f};
    target_ = {v.pos.x + s * 6.0f, v.pos.y + 1.35f, v.pos.z + c * 6.0f};
}

void ThirdPersonCamera::cycleMode() {
    mode_ = static_cast<CameraMode>((static_cast<int>(mode_) + 1) % CAM_COUNT);
    if (mode_ != CAM_FREE_ORBIT) {
        orbitYawOffset_ = 0.0f;
        orbitPitchOffset_ = 0.0f;
    }
}

const char* ThirdPersonCamera::getModeNameRu() const {
    switch (mode_) {
        case CAM_CHASE:       return "Слежение";
        case CAM_LOW_ACTION:  return "Низкая";
        case CAM_HIGH_SCENIC: return "Обзорная";
        case CAM_FREE_ORBIT:  return "Свободная";
        default:              return "Слежение";
    }
}

void ThirdPersonCamera::update(const VehicleState& v, const WorldStreamer& world,
                               const GameSettings& settings,
                               float freeOrbitStickX, float freeOrbitStickY, float dt) {
    dt = clampf(dt, 0.001f, 0.05f);

    // Gentle curve anticipation using angular velocity
    float targetYaw = wrapAngle(v.heading + v.angularVel * 0.14f);
    smoothYaw_ = wrapAngle(smoothYaw_ + angleDiff(smoothYaw_, targetYaw) * clampf(dt * 4.8f, 0.0f, 1.0f));

    float baseDist = clampf(settings.camDist, 9.5f, 15.0f);
    float baseHeight = clampf(settings.camHeight, 3.2f, 7.0f);
    float lookAhead = 7.5f;

    if (mode_ == CAM_LOW_ACTION) {
        baseDist = std::max(9.5f, settings.camDist * 0.95f);
        baseHeight = std::max(3.2f, settings.camHeight * 0.82f);
        lookAhead = 9.0f;
    } else if (mode_ == CAM_HIGH_SCENIC) {
        baseDist = settings.camDist * 1.48f;
        baseHeight = settings.camHeight * 1.65f;
        lookAhead = 12.0f;
    } else if (mode_ == CAM_FREE_ORBIT) {
        orbitYawOffset_ = wrapAngle(orbitYawOffset_ + freeOrbitStickX * settings.analogSens * 2.1f * dt);
        orbitPitchOffset_ = clampf(orbitPitchOffset_ + freeOrbitStickY * settings.analogSens * 1.4f * dt, -0.45f, 1.25f);
        baseDist = std::max(9.5f, settings.camDist);
        baseHeight = clampf(settings.camHeight + orbitPitchOffset_ * 3.0f, 3.2f, 10.5f);
        lookAhead = 2.0f;
    }

    // Dynamic acceleration / braking distance kick
    float speedKick = clampf(v.speed / 36.0f, 0.0f, 1.0f) * 1.4f + clampf(v.accel * 0.045f, -0.6f, 0.8f);
    float camYaw = wrapAngle(smoothYaw_ + (mode_ == CAM_FREE_ORBIT ? orbitYawOffset_ : 0.0f));
    float s = fastSin(camYaw);
    float c = fastCos(camYaw);
    float fs = fastSin(v.heading);
    float fc = fastCos(v.heading);

    Vec3 desiredPos{
        v.pos.x - s * (baseDist + speedKick),
        v.pos.y + baseHeight + v.pitch * 0.8f,
        v.pos.z - c * (baseDist + speedKick)
    };

    // Prevent camera from clipping below terrain or through tunnel roof
    RoadQueryResult cq = world.queryClosest(desiredPos);
    if (cq.valid) {
        float floorY = cq.isBridge ? (cq.roadY + 1.0f) : (std::max(cq.terrainY, cq.roadY) + 1.15f);
        if (desiredPos.y < floorY) desiredPos.y = floorY;
        if (cq.isTunnel) {
            float maxRoofY = cq.roadY + 4.9f;
            if (desiredPos.y > maxRoofY) desiredPos.y = maxRoofY;
        }
    }

    Vec3 desiredTarget{
        v.pos.x + fs * lookAhead,
        v.pos.y + 1.35f,
        v.pos.z + fc * lookAhead
    };

    float posBlend = clampf(dt * (mode_ == CAM_FREE_ORBIT ? 12.0f : 7.2f), 0.0f, 1.0f);
    float tgtBlend = clampf(dt * 9.5f, 0.0f, 1.0f);
    pos_ = vlerp(pos_, desiredPos, posBlend);
    target_ = vlerp(target_, desiredTarget, tgtBlend);
}

void ThirdPersonCamera::shiftOrigin(float dx, float dz) {
    pos_.x -= dx; pos_.z -= dz;
    target_.x -= dx; target_.z -= dz;
}

Vec3 ThirdPersonCamera::getForward() const {
    return vnorm(vsub(target_, pos_));
}

} // namespace ir
