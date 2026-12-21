#pragma once
#include "../Types.h"
#include "../world/WorldStreamer.h"

namespace ir {

class ThirdPersonCamera {
public:
    void reset(const VehicleState& v);
    void cycleMode();
    CameraMode getMode() const { return mode_; }
    const char* getModeNameRu() const;

    void update(const VehicleState& v, const WorldStreamer& world,
                const GameSettings& settings, float freeOrbitStickX, float freeOrbitStickY,
                float dt);
    void shiftOrigin(float dx, float dz);

    const Vec3& getPos() const { return pos_; }
    const Vec3& getTarget() const { return target_; }
    Vec3 getForward() const;

private:
    CameraMode mode_ = CAM_CHASE;
    Vec3 pos_{0.0f, 3.8f, -9.0f};
    Vec3 target_{0.0f, 1.4f, 4.0f};
    float smoothYaw_ = 0.0f;
    float orbitYawOffset_ = 0.0f;
    float orbitPitchOffset_ = 0.0f;
};

} // namespace ir
