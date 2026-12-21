#include "CameraSystem.h"
#include "MathUtil.h"
#include <cmath>

namespace ac {

void CameraSystem::setMode(CameraMode m) {
    mode = m;
    idleTimer = 99.0f;
    if (m == CAM_OVERVIEW) {
        targetZoom = 0.145f;
        targetX = WORLD_W * 0.5f;
        targetY = WORLD_H * 0.5f;
    } else if (m == CAM_FOLLOW) {
        targetZoom = 0.72f;
    } else if (m == CAM_DISTRICT) {
        districtIdx = (districtIdx + 1) % 6;
        districtTimer = 0.0f;
        targetZoom = 0.42f;
    } else if (m == CAM_CINEMATIC) {
        targetZoom = 0.62f;
    } else {
        targetZoom = 0.68f;
    }
}

void CameraSystem::cycleMode(int dir) {
    int next = (static_cast<int>(mode) + dir + 5) % 5;
    setMode(static_cast<CameraMode>(next));
}

void CameraSystem::panBy(float dx, float dy) {
    targetX = clampf(targetX + dx, 180.0f, WORLD_W - 180.0f);
    targetY = clampf(targetY + dy, 160.0f, WORLD_H - 160.0f);
    x = targetX;
    y = targetY;
    idleTimer = 0.0f;
}

void CameraSystem::zoomBy(float factor) {
    targetZoom = clampf(targetZoom * factor, 0.14f, 1.45f);
    idleTimer = 0.0f;
}

void CameraSystem::addShake(float amount) {
    shake = clampf(shake + amount, 0.0f, 10.0f);
}

void CameraSystem::update(float dt, const Vehicle& taxi, const CityGenerator& city,
                          const CityEvent* focusEvent, float simTime) {
    shake = (shake > dt * 26.0f) ? (shake - dt * 26.0f) : 0.0f;
    idleTimer += dt;

    if (idleTimer > 11.0f) {
        switch (mode) {
            case CAM_FOLLOW:
                targetX = taxi.phys.x + taxi.phys.vx * 0.42f;
                targetY = taxi.phys.y + taxi.phys.vy * 0.42f;
                break;
            case CAM_OVERVIEW:
                targetX = WORLD_W * 0.5f;
                targetY = WORLD_H * 0.5f;
                break;
            case CAM_DISTRICT: {
                districtTimer += dt;
                if (districtTimer > 14.0f) { districtTimer = 0.0f; districtIdx = (districtIdx + 1) % 6; }
                Vec2 c = city.getDistrictCenter(static_cast<DistrictId>(districtIdx));
                targetX = c.x + std::sin(simTime * 0.2f) * 80.0f;
                targetY = c.y + std::cos(simTime * 0.17f) * 55.0f;
                break;
            }
            case CAM_EVENT:
                if (focusEvent) { targetX = focusEvent->x; targetY = focusEvent->y; }
                else { targetX = taxi.phys.x; targetY = taxi.phys.y; }
                break;
            case CAM_CINEMATIC:
                targetX = taxi.phys.x + std::cos(simTime * 0.26f) * 95.0f;
                targetY = taxi.phys.y + std::sin(simTime * 0.22f) * 65.0f;
                targetZoom = 0.60f + std::sin(simTime * 0.18f) * 0.14f;
                break;
        }
    }

    float damp = clampf(dt * 4.2f, 0.0f, 1.0f);
    x = clampf(x + (targetX - x) * damp, 180.0f, WORLD_W - 180.0f);
    y = clampf(y + (targetY - y) * damp, 140.0f, WORLD_H - 140.0f);
    zoom += (targetZoom - zoom) * clampf(dt * 4.8f, 0.0f, 1.0f);
}

const char* CameraSystem::getModeLabel() const {
    switch (mode) {
        case CAM_FOLLOW: return "TAXI";
        case CAM_OVERVIEW: return "OVERVIEW";
        case CAM_DISTRICT: return "DISTRICT";
        case CAM_EVENT: return "EVENT";
        case CAM_CINEMATIC: return "CINEMA";
        default: return "TAXI";
    }
}

} // namespace ac
