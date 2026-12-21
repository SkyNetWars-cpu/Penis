#pragma once
#include "CameraSystem.h"
#include "CityGenerator.h"
#include "DialogueSystem.h"
#include "EconomySystem.h"
#include "EventSystem.h"
#include "NavigationSystem.h"
#include "PedestrianManager.h"
#include "PerformanceManager.h"
#include "TaxiDispatch.h"
#include "TimeSystem.h"
#include "TrafficManager.h"
#include "VehicleAI.h"
#include "VehiclePhysics.h"
#include "WeatherSystem.h"
#include "types.h"

namespace ac {

class GameCore {
public:
    CityGenerator city;
    NavigationSystem nav;
    VehiclePhysics physics;
    VehicleAI ai;
    TrafficManager traffic;
    PedestrianManager pedMgr;
    TaxiDispatch dispatch;
    EventSystem eventSys;
    WeatherSystem weather;
    TimeSystem time;
    CameraSystem camera;
    EconomySystem economy;
    DialogueSystem dialogue;
    PerformanceManager perf;

    Particle particles[MAX_PARTICLES];
    SkidMark skids[MAX_SKIDS];
    int skidHead = 0;
    Notification notifs[MAX_NOTIFS];

    FastRng rng;
    float simTime = 0.0f;
    float simSpeed = 1.0f;
    bool paused = false;
    bool garageOpen = false;
    int selectedUpgrade = 0;
    bool saveDirty = false;
    AudioEventFlags audioFlags{};

    void init(const EconomyData* loadedSave = nullptr);
    void step(float dtReal);
    void pushNotif(const char* text, uint8_t tone, float ttl);
    void applyUpgradesToTaxi();
    void buySelectedUpgrade();
    void triggerRandomEvent();
    void cycleSimSpeed();

private:
    void spawnParticle(uint8_t kind, float x, float y, float vx, float vy, float life, float size, uint32_t col);
    void pushSkid(float x1, float y1, float x2, float y2, float intensity);
};

} // namespace ac
