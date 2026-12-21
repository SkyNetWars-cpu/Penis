#include "RoadMeshBuilder.h"

namespace ir {

void RoadMeshBuilder::finalizeSegment(RoadSegment& seg) const {
    float minX = 1e9f, minY = 1e9f, minZ = 1e9f;
    float maxX = -1e9f, maxY = -1e9f, maxZ = -1e9f;
    for (int i = 0; i < SEG_SAMPLES; ++i) {
        const RoadSample& s = seg.samples[i];
        float pad = s.halfWidth + 32.0f;
        float loY = (s.leftTerrainY < s.rightTerrainY ? s.leftTerrainY : s.rightTerrainY);
        float hiY = (s.leftTerrainY > s.rightTerrainY ? s.leftTerrainY : s.rightTerrainY);
        if (s.pos.y < loY) loY = s.pos.y;
        if (s.pos.y + 18.0f > hiY) hiY = s.pos.y + 18.0f;

        if (s.pos.x - pad < minX) minX = s.pos.x - pad;
        if (s.pos.x + pad > maxX) maxX = s.pos.x + pad;
        if (loY - 4.0f < minY) minY = loY - 4.0f;
        if (hiY + 4.0f > maxY) maxY = hiY + 4.0f;
        if (s.pos.z - pad < minZ) minZ = s.pos.z - pad;
        if (s.pos.z + pad > maxZ) maxZ = s.pos.z + pad;
    }
    seg.bboxMin = {minX, minY, minZ};
    seg.bboxMax = {maxX, maxY, maxZ};
}

} // namespace ir
