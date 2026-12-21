#pragma once
#include <cstdint>

namespace ir {

class LODManager {
public:
    static uint8_t selectPropLOD(float distSq);
    static bool shouldRenderProp(float distSq, bool isLandmark);
    static int roadSampleStep(float distSq);
};

} // namespace ir
