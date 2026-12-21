#include "LODManager.h"

namespace ir {

uint8_t LODManager::selectPropLOD(float distSq) {
    if (distSq < 85.0f * 85.0f) return 0;   // Full modular silhouette
    if (distSq < 185.0f * 185.0f) return 1; // Simplified geometry
    return 2;                               // Distant low-poly silhouette
}

bool LODManager::shouldRenderProp(float distSq, bool isLandmark) {
    if (isLandmark) return distSq < 340.0f * 340.0f;
    return distSq < 250.0f * 250.0f;
}

int LODManager::roadSampleStep(float distSq) {
    if (distSq < 190.0f * 190.0f) return 1;
    return 2;
}

} // namespace ir
