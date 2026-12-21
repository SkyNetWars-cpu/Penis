#pragma once
#include "city.h"
#include <cstdint>

namespace ac {

constexpr int MAX_VEHICLES = 36;
constexpr int MAX_PEDS = 64;
constexpr int MAX_ROUTE = 32;

enum VehicleKind : uint8_t {
    VK_PLAYER_TAXI = 0,
    VK_SEDAN,
    VK_TAXI,
    VK_BUS,
    VK_TRUCK,
    VK_VAN,
    VK_POLICE,
    VK_AMBULANCE
};

enum WeatherKind : uint8_t {
    WK_SUNNY = 0,
    WK_CLOUDY,
    WK_RAIN,
    WK_STORM,
    WK_FOG
};

enum CameraMode : uint8_t {
    CAM_FOLLOW = 0,
    CAM_OVERVIEW,
    CAM_DISTRICT,
    CAM_EVENT,
    CAM_CINEMATIC
};

enum TaxiState : uint8_t {
    TS_IDLE = 0,
    TS_TO_PICKUP,
    TS_BOARDING,
    TS_TO_DROPOFF,
    TS_ALIGHTING,
    TS_REFUEL
};

struct Vehicle {
    bool active;
    VehicleKind kind;
    float x, y, vx, vy, speed, heading, angularVel, steerAngle;
    float length, width, maxSpeed, accelPower, brakePower;
    float fuel, damage, pitch, roll;
    float doorOpen; // 0..1
    bool braking;
    bool siren;
    bool crashed;
    uint8_t blinker; // 0=none, 1=left, 2=right, 3=hazard
    float blinkerTimer;
    uint32_t color;
    int edgeId;
    int route[MAX_ROUTE];
    int routeLen;
    int routeIdx;
    float stuckTimer;
    float rerouteCd;
};

struct Pedestrian {
    bool active;
    float x, y, tx, ty, speed, heading, phase;
    uint32_t shirtColor;
    bool hasUmbrella;
    uint32_t umbrellaColor;
};

struct RainDrop {
    float x, y, len, speed;
};

class Simulation {
public:
    CityWorld city;
    Vehicle vehicles[MAX_VEHICLES];
    Pedestrian peds[MAX_PEDS];
    RainDrop rain[96];

    float simTime = 0.0f;
    float dayMinutes = 4 * 1440 + 17 * 60 + 40; // Friday 17:40
    WeatherKind weather = WK_CLOUDY;
    float wetness = 0.25f;
    float rainIntensity = 0.0f;
    float lightningFlash = 0.0f;

    CameraMode camMode = CAM_FOLLOW;
    float camX = 1580.0f, camY = 1260.0f;
    float camZoom = 0.56f; // Fits 480x272 generously like Chinatown Wars!
    float camTargetX = 1580.0f, camTargetY = 1260.0f;
    float camIdle = 99.0f;

    TaxiState taxiState = TS_IDLE;
    int activePickupPoi = -1;
    int activeDropoffPoi = -1;
    float missionTimer = 0.0f;
    int balance = 1450;
    int completedTrips = 0;

    bool paused = false;
    float simSpeed = 1.0f;

    float eventTimer = 18.0f;
    float eventX = 0.0f, eventY = 0.0f;
    float eventRemaining = 0.0f;
    char statusMsg[48];

    void init();
    void step(float dt);
    void panCamera(float dx, float dy);
    void cycleCameraMode(int dir);
    void cycleWeather();
    void triggerEvent();
    const Vehicle& getTaxi() const { return vehicles[0]; }
    bool isNight() const;
    float getLampIntensity() const;

private:
    void spawnTraffic();
    void assignRoute(Vehicle& v, int targetNode);
    void updateTaxiDispatch(float dt);
    void updateVehicle(Vehicle& v, float dt);
    void updatePeds(float dt);
    void setStatus(const char* msg);
};

} // namespace ac
