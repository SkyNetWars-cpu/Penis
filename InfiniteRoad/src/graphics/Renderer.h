#pragma once
#include "../Types.h"
#include "../world/WorldStreamer.h"
#include "../environment/WeatherSystem.h"
#include "PSPGU.h"
#include "TextureManager.h"
#include "Culling.h"
#include "Camera.h"

namespace ir {

class Renderer {
public:
    void init();
    void renderScene(PSPGU& gu, const TextureManager& tex, const WorldStreamer& world,
                     const VehicleState& player, const TrafficCar* traffic, int trafficCount,
                     const Particle* particles, int particleCount,
                     const WeatherSystem& weather, const LightingState& light,
                     const ThirdPersonCamera& cam, PerfStats& ioPerf);

    uint32_t getBufferBytes() const;

private:
    Culling culling_;

    void emitQuadTCV(VertTCV* buf, int& count, int cap,
                     const Vec3& a, const Vec3& b, const Vec3& c, const Vec3& d,
                     float u0, float v0, float u1, float v1, uint32_t col);
    void emitQuadCV(VertCV* buf, int& count, int cap,
                    const Vec3& a, const Vec3& b, const Vec3& c, const Vec3& d,
                    uint32_t col);
    void emitBoxCV(VertCV* buf, int& count, int cap,
                   const Vec3& center, float hx, float hy, float hz,
                   float yaw, float pitch, float roll, uint32_t col);
    void emitBoxTCV(VertTCV* buf, int& count, int cap,
                    const Vec3& center, float hx, float hy, float hz,
                    float yaw, uint32_t col, float uvScale);
    void emitPyramidCV(VertCV* buf, int& count, int cap,
                       const Vec3& base, float r, float h, float yaw, uint32_t col);
    void emitPyramidTCV(VertTCV* buf, int& count, int cap,
                        const Vec3& base, float r, float h, float yaw, uint32_t col);
    void emitProp(const PropInstance& p, float ambient, bool lampsOn, uint8_t lod);
    void emitVehicle(const VehicleState& v, float ambient);
    void emitTrafficCar(const TrafficCar& tc, float ambient, bool headlightsOn);
    void emitEvent(const RoadEvent& ev, float ambient, float timeSec);
};

} // namespace ir
