#pragma once
#include "RoadNetwork.h"
#include "types.h"

namespace ac {

class CityGenerator {
public:
    RoadNetwork network;
    Building buildings[MAX_BUILDINGS];
    int buildingCount = 0;

    Sidewalk sidewalks[MAX_SIDEWALKS];
    int sidewalkCount = 0;

    ParkArea parks[MAX_PARKS];
    int parkCount = 0;

    Rect parkingLots[MAX_PARKING_LOTS];
    int parkingLotCount = 0;

    PropObject props[MAX_PROPS];
    int propCount = 0;

    PointOfInterest pois[MAX_POIS];
    int poiCount = 0;

    Bridge bridges[3];
    DistrictBounds districts[6];

    void generate(uint32_t seed = 2006);
    DistrictId getDistrictAt(float x, float y) const;
    const char* getDistrictName(DistrictId id) const;
    Vec2 getDistrictCenter(DistrictId id) const;

private:
    void addProp(PropKind k, float x, float y, float r, float angle, uint32_t c1 = 0, uint32_t c2 = 0);
    void addPOI(const char* name, POIKind kind, DistrictId d, float x, float y,
                float curbX, float curbY, float heading, int nodeId, uint32_t accent);
};

} // namespace ac
