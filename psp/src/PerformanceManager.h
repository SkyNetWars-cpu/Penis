#pragma once
#include "types.h"

namespace ac {

class PerformanceManager {
public:
    static constexpr int GRID_W = 16;
    static constexpr int GRID_H = 12;
    static constexpr float CELL_SIZE = 240.0f;

    int fps = 30;
    float accum_ = 0.0f;
    int frames_ = 0;

    void recordFrame(float dtReal);
    void rebuildVehicleGrid(const Vehicle* vehicles, int count);
    int getNearbyVehicles(float x, float y, int* outIdx, int maxOut) const;
    void updateLOD(Vehicle* vehicles, int vCount, Pedestrian* peds, int pCount, float camX, float camY) const;

private:
    int cellHeads_[GRID_W * GRID_H];
    int nextInCell_[MAX_VEHICLES];
};

} // namespace ac
