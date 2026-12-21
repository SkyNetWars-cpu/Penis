#include "TerrainGenerator.h"
#include "../core/Math.h"

namespace ir {

float TerrainGenerator::sampleWorldHeight(float x, float z, const BiomeProfile& prevB, const BiomeProfile& curB,
                                          float blend, uint32_t seed) const {
    float amp = lerpf(prevB.terrainAmp, curB.terrainAmp, blend);
    float freq = lerpf(prevB.terrainFreq, curB.terrainFreq, blend);
    float n = fbm2D(x * freq, z * freq, seed, 2) * 2.0f - 1.0f;
    return n * amp;
}

void TerrainGenerator::populateSegmentTerrain(RoadSegment& seg, const BiomeGenerator& biomes) const {
    const BiomeProfile& prevB = biomes.get(seg.prevBiome);
    const BiomeProfile& curB = biomes.get(seg.biome);

    for (int i = 0; i < SEG_SAMPLES; ++i) {
        RoadSample& s = seg.samples[i];
        float t = static_cast<float>(i) / static_cast<float>(SEG_SAMPLES - 1);
        float blend = clampf(lerpf(seg.biomeBlend - 0.25f, seg.biomeBlend, t), 0.0f, 1.0f);

        float edgeDist = s.halfWidth + 24.0f;
        Vec3 leftPt  = vsub(s.pos, vmul(s.right, edgeDist));
        Vec3 rightPt = vadd(s.pos, vmul(s.right, edgeDist));

        if (seg.isBridge) {
            // Valley / river depressed cleanly beneath bridge deck!
            s.leftTerrainY  = s.pos.y - 10.5f;
            s.rightTerrainY = s.pos.y - 10.5f;
        } else if (seg.isTunnel) {
            // Tall mountain mass arching safely over tunnel roof
            s.leftTerrainY  = s.pos.y + 18.0f + std::fabs(sampleWorldHeight(leftPt.x, leftPt.z, prevB, curB, blend, 777u)) * 0.4f;
            s.rightTerrainY = s.pos.y + 18.0f + std::fabs(sampleWorldHeight(rightPt.x, rightPt.z, prevB, curB, blend, 777u)) * 0.4f;
        } else {
            float hl = sampleWorldHeight(leftPt.x, leftPt.z, prevB, curB, blend, 777u);
            float hr = sampleWorldHeight(rightPt.x, rightPt.z, prevB, curB, blend, 777u);
            // Smooth embankment keeps outer slopes believable and NEVER pierces the road surface
            float minRel = (curB.hasWater) ? -3.8f : -4.5f;
            float maxRel = curB.terrainAmp * 0.72f + 1.5f;
            s.leftTerrainY  = s.pos.y + clampf(hl * 0.65f, minRel, maxRel);
            s.rightTerrainY = s.pos.y + clampf(hr * 0.65f, minRel, maxRel);
        }
    }
}

} // namespace ir
