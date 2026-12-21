#pragma once
#include "CityGenerator.h"
#include "NavigationSystem.h"
#include "PassengerSystem.h"
#include "PedestrianManager.h"
#include "types.h"

namespace ac {

struct DispatchResult {
    bool newOrder;
    bool tripComplete;
    bool cancelled;
    bool refueled;
    bool serviced;
    bool doorEvent;
    int payout;
    int tip;
    char msg[48];
};

class TaxiDispatch {
public:
    TaxiMissionState state = TM_IDLE;
    PassengerOrder order{};
    bool hasPullOver = false;
    Vec2 pullOver{0, 0};
    float speedPrefMult = 1.0f;
    bool forceStop = false;
    float waitTimer = 0.0f;
    int gasPoi = -1;
    int servicePoi = -1;

    DispatchResult update(float dt, Vehicle& taxi, const CityGenerator& city,
                          const NavigationSystem& nav, PedestrianManager& pedMgr,
                          TimePhase phase, float simTime, const EconomyData& eco,
                          bool hardBrakeNow, FastRng& rng);

    const char* getMissionLabel() const;

private:
    PassengerSystem ps_;
    void routeTo(Vehicle& taxi, const PointOfInterest& poi, const RoadNetwork& net,
                 const NavigationSystem& nav, float simTime, uint8_t navLvl) const;
    int findNearestPOI(const Vehicle& taxi, const CityGenerator& city, POIKind kind) const;
};

} // namespace ac
