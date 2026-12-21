#include "TrafficVehicle.h"
#include <algorithm>

namespace ir {

void TrafficVehicle::configure(TrafficCar& car, uint16_t id, TrafficKind kind,
                               float startDist, int8_t direction, Rng& rng) {
    car = TrafficCar{};
    car.active = true;
    car.id = id;
    car.kind = kind;
    car.distAlongRoad = startDist;
    car.direction = (direction >= 0) ? 1 : -1;
    car.siren = false;
    car.sirenPhase = rng.range(0.0f, TWO_PI_F);
    car.overtakeTimer = 0.0f;
    car.driverAggression = rng.range(0.15f, 0.95f);
    car.reactionTime = rng.range(0.70f, 1.35f);
    if (kind == TK_TRUCK || kind == TK_BUS) {
        car.driverAggression *= 0.72f;
        car.reactionTime = std::max(car.reactionTime, 1.05f);
    } else if (kind == TK_EMERGENCY) {
        car.driverAggression = 0.90f;
        car.reactionTime = 0.65f;
    }

    static const uint32_t carColors[] = {
        abgr(198, 52, 48),   // crimson
        abgr(54, 108, 178),  // cobalt
        abgr(218, 222, 226), // silver-white
        abgr(72, 134, 92),   // forest green
        abgr(168, 128, 66),  // warm bronze
        abgr(68, 72, 82),    // charcoal
        abgr(142, 74, 122),  // plum
        abgr(214, 168, 62)   // ochre
    };

    switch (kind) {
        case TK_CAR:
            car.length = 4.2f; car.width = 1.78f; car.height = 1.42f;
            car.targetSpeed = rng.range(18.0f, 25.5f);
            car.color = carColors[rng.rangeInt(0, 7)];
            car.color2 = shadeColor(car.color, 0.72f);
            break;
        case TK_TAXI:
            car.length = 4.35f; car.width = 1.80f; car.height = 1.46f;
            car.targetSpeed = rng.range(19.0f, 26.0f);
            car.color = abgr(235, 192, 46);
            car.color2 = abgr(38, 38, 42);
            break;
        case TK_TRUCK:
            car.length = 7.4f; car.width = 2.38f; car.height = 3.05f;
            car.targetSpeed = rng.range(12.5f, 17.5f);
            car.color = abgr(185, 188, 192);
            car.color2 = carColors[rng.rangeInt(0, 5)];
            break;
        case TK_VAN:
            car.length = 5.1f; car.width = 1.96f; car.height = 2.08f;
            car.targetSpeed = rng.range(15.5f, 21.5f);
            car.color = (rng.next01() < 0.5f) ? abgr(222, 224, 226) : abgr(74, 108, 148);
            car.color2 = shadeColor(car.color, 0.80f);
            break;
        case TK_BUS:
            car.length = 9.2f; car.width = 2.46f; car.height = 2.92f;
            car.targetSpeed = rng.range(13.0f, 18.0f);
            car.color = (rng.next01() < 0.5f) ? abgr(216, 118, 46) : abgr(62, 128, 168);
            car.color2 = abgr(232, 232, 228);
            break;
        case TK_EMERGENCY:
            car.length = 4.65f; car.width = 1.88f; car.height = 1.66f;
            car.targetSpeed = rng.range(24.0f, 30.5f);
            car.color = abgr(236, 238, 244);
            car.color2 = (rng.next01() < 0.5f) ? abgr(38, 92, 210) : abgr(214, 48, 48);
            car.siren = true;
            break;
        default:
            car.length = 4.2f; car.width = 1.78f; car.height = 1.42f;
            car.targetSpeed = 20.0f;
            car.color = abgr(180, 180, 180);
            car.color2 = abgr(90, 90, 90);
            break;
    }
    car.speed = car.targetSpeed * 0.85f;
    car.laneOff = (car.direction > 0) ? 2.55f : -2.55f;
    car.targetLaneOff = car.laneOff;
}

} // namespace ir
