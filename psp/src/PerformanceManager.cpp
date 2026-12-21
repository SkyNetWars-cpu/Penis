#include "PerformanceManager.h"
#include "MathUtil.h"

namespace ac {

void PerformanceManager::recordFrame(float dtReal) {
    accum_ += dtReal;
    frames_++;
    if (accum_ >= 0.45f) {
        fps = static_cast<int>(static_cast<float>(frames_) / accum_ + 0.5f);
        accum_ = 0.0f;
        frames_ = 0;
    }
}

void PerformanceManager::rebuildVehicleGrid(const Vehicle* vehicles, int count) {
    for (int i = 0; i < GRID_W * GRID_H; ++i) cellHeads_[i] = -1;
    for (int i = 0; i < count; ++i) {
        nextInCell_[i] = -1;
        if (!vehicles[i].active) continue;
        int cx = static_cast<int>(vehicles[i].phys.x / CELL_SIZE);
        int cy = static_cast<int>(vehicles[i].phys.y / CELL_SIZE);
        if (cx < 0) cx = 0;
        if (cx >= GRID_W) cx = GRID_W - 1;
        if (cy < 0) cy = 0;
        if (cy >= GRID_H) cy = GRID_H - 1;
        int cell = cy * GRID_W + cx;
        nextInCell_[i] = cellHeads_[cell];
        cellHeads_[cell] = i;
    }
}

int PerformanceManager::getNearbyVehicles(float x, float y, int* outIdx, int maxOut) const {
    int cx = static_cast<int>(x / CELL_SIZE);
    int cy = static_cast<int>(y / CELL_SIZE);
    int found = 0;
    for (int oy = -1; oy <= 1; ++oy) {
        int ny = cy + oy;
        if (ny < 0 || ny >= GRID_H) continue;
        for (int ox = -1; ox <= 1; ++ox) {
            int nx = cx + ox;
            if (nx < 0 || nx >= GRID_W) continue;
            int idx = cellHeads_[ny * GRID_W + nx];
            while (idx >= 0 && found < maxOut) {
                outIdx[found++] = idx;
                idx = nextInCell_[idx];
            }
        }
    }
    return found;
}

void PerformanceManager::updateLOD(Vehicle* vehicles, int vCount, Pedestrian* peds, int pCount,
                                   float camX, float camY) const {
    for (int i = 0; i < vCount; ++i) {
        if (!vehicles[i].active) continue;
        if (vehicles[i].isPlayerTaxi) { vehicles[i].lodZone = 0; continue; }
        float d = distf(vehicles[i].phys.x, vehicles[i].phys.y, camX, camY);
        vehicles[i].lodZone = (d < 560.0f) ? 0 : (d < 1050.0f) ? 1 : (d < 1700.0f) ? 2 : 3;
    }
    for (int i = 0; i < pCount; ++i) {
        if (!peds[i].active) continue;
        float d = distf(peds[i].x, peds[i].y, camX, camY);
        peds[i].lodZone = (d < 500.0f) ? 0 : (d < 920.0f) ? 1 : (d < 1450.0f) ? 2 : 3;
    }
}

} // namespace ac
