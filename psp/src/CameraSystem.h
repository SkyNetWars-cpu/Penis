#pragma once
#include "CityGenerator.h"
#include "types.h"

namespace ac {

class CameraSystem {
public:
    CameraMode mode = CAM_FOLLOW;
    float x = 1580.0f, y = 1260.0f;
    float targetX = 1580.0f, targetY = 1260.0f;
    float zoom = 0.72f, targetZoom = 0.72f;
    float idleTimer = 99.0f;
    int districtIdx = 3;
    float districtTimer = 0.0f;
    float shake = 0.0f;

    void setMode(CameraMode m);
    void cycleMode(int dir);
    void panBy(float dx, float dy);
    void zoomBy(float factor);
    void addShake(float amount);
    void update(float dt, const Vehicle& taxi, const CityGenerator& city,
                const CityEvent* focusEvent, float simTime);
    const char* getModeLabel() const;
};

} // namespace ac
