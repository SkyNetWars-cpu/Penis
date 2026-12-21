#include "BiomeGenerator.h"
#include "../core/Math.h"

namespace ir {

static const uint8_t BIOME_NEIGHBORS[BIOME_COUNT][5] = {
    {BIOME_MIXED_FOREST, BIOME_HILLS, BIOME_MOUNTAINS, BIOME_WINTER, BIOME_RIVER_VALLEY},       // Coniferous
    {BIOME_MIXED_FOREST, BIOME_PLAINS, BIOME_FARMLAND, BIOME_RIVER_VALLEY, BIOME_VILLAGE},      // Deciduous
    {BIOME_CONIFEROUS_FOREST, BIOME_DECIDUOUS_FOREST, BIOME_HILLS, BIOME_LAKESIDE, BIOME_SUBURB}, // Mixed
    {BIOME_FARMLAND, BIOME_DRY_STEPPE, BIOME_DECIDUOUS_FOREST, BIOME_SUBURB, BIOME_HILLS},      // Plains
    {BIOME_MOUNTAINS, BIOME_PLAINS, BIOME_MIXED_FOREST, BIOME_VILLAGE, BIOME_RIVER_VALLEY},     // Hills
    {BIOME_CANYON, BIOME_CONIFEROUS_FOREST, BIOME_WINTER, BIOME_HILLS, BIOME_RIVER_VALLEY},     // Mountains
    {BIOME_SEMI_DESERT, BIOME_MOUNTAINS, BIOME_DRY_STEPPE, BIOME_ABANDONED, BIOME_HILLS},       // Canyon
    {BIOME_DRY_STEPPE, BIOME_CANYON, BIOME_COASTAL, BIOME_ABANDONED, BIOME_PLAINS},             // Semi-desert
    {BIOME_PLAINS, BIOME_SEMI_DESERT, BIOME_FARMLAND, BIOME_CANYON, BIOME_ABANDONED},           // Dry steppe
    {BIOME_PLAINS, BIOME_VILLAGE, BIOME_DECIDUOUS_FOREST, BIOME_SUBURB, BIOME_RIVER_VALLEY},    // Farmland
    {BIOME_VILLAGE, BIOME_INDUSTRIAL, BIOME_PLAINS, BIOME_MIXED_FOREST, BIOME_FARMLAND},        // Suburb
    {BIOME_FARMLAND, BIOME_SUBURB, BIOME_HILLS, BIOME_LAKESIDE, BIOME_RIVER_VALLEY},            // Village
    {BIOME_SUBURB, BIOME_ABANDONED, BIOME_COASTAL, BIOME_PLAINS, BIOME_RIVER_VALLEY},           // Industrial
    {BIOME_LAKESIDE, BIOME_SUBURB, BIOME_SEMI_DESERT, BIOME_VILLAGE, BIOME_INDUSTRIAL},         // Coastal
    {BIOME_RIVER_VALLEY, BIOME_COASTAL, BIOME_MIXED_FOREST, BIOME_VILLAGE, BIOME_CONIFEROUS_FOREST}, // Lakeside
    {BIOME_LAKESIDE, BIOME_HILLS, BIOME_CONIFEROUS_FOREST, BIOME_DECIDUOUS_FOREST, BIOME_FARMLAND}, // River valley
    {BIOME_CONIFEROUS_FOREST, BIOME_MOUNTAINS, BIOME_LAKESIDE, BIOME_VILLAGE, BIOME_ABANDONED}, // Winter
    {BIOME_INDUSTRIAL, BIOME_SEMI_DESERT, BIOME_DRY_STEPPE, BIOME_CANYON, BIOME_WINTER},        // Abandoned
};

void BiomeGenerator::init() {
    auto set = [this](BiomeId id, const char* name, uint32_t gCol, uint32_t sCol, uint32_t fCol,
                      uint32_t fA, uint32_t fB, uint32_t cCol,
                      float amp, float freq, float treeD, float bldD, float rockD, float w,
                      uint8_t ws, uint8_t wc, uint8_t wr, uint8_t wf, uint8_t wn,
                      bool water, bool lamps, SurfaceKind surf, PropType t1, PropType t2) {
        BiomeProfile& p = profiles_[id];
        p.id = id;
        p.nameRu = name;
        p.groundColor = gCol;
        p.shoulderColor = sCol;
        p.fogColor = fCol;
        p.foliageA = fA;
        p.foliageB = fB;
        p.cliffColor = cCol;
        p.terrainAmp = amp;
        p.terrainFreq = freq;
        p.treeDensity = treeD;
        p.buildingDensity = bldD;
        p.rockDensity = rockD;
        p.preferredWidth = w;
        p.weatherWeights[0] = ws;
        p.weatherWeights[1] = wc;
        p.weatherWeights[2] = wr;
        p.weatherWeights[3] = wf;
        p.weatherWeights[4] = wn;
        p.hasWater = water;
        p.hasLamps = lamps;
        p.defaultSurface = surf;
        p.primaryTree = t1;
        p.secondaryTree = t2;
    };

    set(BIOME_CONIFEROUS_FOREST, "ХВОЙНЫЙ ЛЕС",     abgr(52, 82, 46),  abgr(98, 92, 74),  abgr(162, 184, 178), abgr(34, 78, 42),  abgr(46, 98, 52),  abgr(96, 100, 104), 9.0f, 0.018f, 0.92f, 0.08f, 0.25f, 10.6f, 38, 28, 18, 14, 2,  false, false, SURF_ASPHALT,     PROP_PINE,      PROP_PINE);
    set(BIOME_DECIDUOUS_FOREST,  "ЛИСТВЕННЫЙ ЛЕС",  abgr(74, 108, 48), abgr(112, 102, 80),abgr(178, 198, 186), abgr(72, 128, 48), abgr(156, 146, 48),abgr(112, 108, 96), 7.5f, 0.016f, 0.88f, 0.10f, 0.18f, 10.6f, 42, 26, 20, 12, 0,  false, false, SURF_ASPHALT,     PROP_OAK,       PROP_BIRCH);
    set(BIOME_MIXED_FOREST,      "СМЕШАННЫЙ ЛЕС",   abgr(62, 98, 46),  abgr(104, 96, 78), abgr(170, 192, 184), abgr(42, 92, 46),  abgr(118, 134, 52),abgr(102, 102, 100),8.5f, 0.017f, 0.90f, 0.10f, 0.20f, 10.8f, 40, 28, 20, 12, 0,  false, false, SURF_ASPHALT,     PROP_PINE,      PROP_BIRCH);
    set(BIOME_PLAINS,            "РАВНИНЫ",         abgr(98, 132, 62), abgr(132, 120, 92),abgr(188, 210, 224), abgr(84, 126, 54), abgr(116, 146, 68),abgr(126, 120, 108),3.2f, 0.010f, 0.22f, 0.12f, 0.12f, 11.4f, 56, 24, 14, 6,  0,  false, false, SURF_ASPHALT,     PROP_OAK,       PROP_BUSH);
    set(BIOME_HILLS,             "ХОЛМЫ",           abgr(84, 118, 56), abgr(120, 110, 86),abgr(182, 200, 214), abgr(62, 108, 48), abgr(118, 136, 58),abgr(116, 112, 104),16.0f,0.016f, 0.48f, 0.14f, 0.35f, 10.8f, 44, 28, 16, 12, 0,  false, false, SURF_ASPHALT,     PROP_OAK,       PROP_PINE);
    set(BIOME_MOUNTAINS,         "ГОРЫ",            abgr(92, 98, 96),  abgr(118, 116, 112),abgr(184, 198, 216),abgr(44, 78, 46),  abgr(148, 154, 160),abgr(108, 112, 122),32.0f,0.022f, 0.42f, 0.06f, 0.88f, 9.8f,  30, 26, 16, 18, 10, false, false, SURF_ASPHALT,     PROP_PINE,      PROP_DEAD_TREE);
    set(BIOME_CANYON,            "СКАЛЫ И УЩЕЛЬЯ",  abgr(158, 94, 64), abgr(168, 120, 84),abgr(218, 186, 162), abgr(128, 118, 62),abgr(172, 108, 72),abgr(136, 76, 48), 30.0f,0.024f, 0.14f, 0.06f, 0.96f, 10.0f, 64, 22, 6,  8,  0,  false, false, SURF_GRAVEL,      PROP_DEAD_TREE, PROP_BUSH);
    set(BIOME_SEMI_DESERT,       "ПОЛУПУСТЫНЯ",     abgr(188, 154, 102),abgr(176, 146, 98),abgr(224, 206, 174),abgr(136, 134, 72),abgr(168, 152, 86),abgr(158, 122, 82), 6.5f, 0.012f, 0.12f, 0.12f, 0.48f, 11.4f, 76, 16, 4,  4,  0,  false, false, SURF_ASPHALT,     PROP_DEAD_TREE, PROP_PALM);
    set(BIOME_DRY_STEPPE,        "СУХАЯ СТЕПЬ",     abgr(156, 140, 78),abgr(148, 132, 86),abgr(214, 208, 184), abgr(122, 118, 60),abgr(162, 146, 82),abgr(134, 118, 94), 4.0f, 0.011f, 0.16f, 0.14f, 0.25f, 11.6f, 68, 22, 6,  4,  0,  false, false, SURF_ASPHALT,     PROP_BUSH,      PROP_DEAD_TREE);
    set(BIOME_FARMLAND,          "ПОЛЯ И ФЕРМЫ",    abgr(118, 142, 58),abgr(136, 120, 88),abgr(192, 212, 220), abgr(82, 124, 48), abgr(184, 162, 62),abgr(124, 114, 96), 2.8f, 0.009f, 0.28f, 0.42f, 0.08f, 10.8f, 52, 26, 16, 6,  0,  false, false, SURF_ASPHALT,     PROP_OAK,       PROP_BIRCH);
    set(BIOME_SUBURB,            "ПРИГОРОД",        abgr(78, 112, 58), abgr(142, 142, 144),abgr(188, 198, 210),abgr(58, 108, 52), abgr(86, 128, 62), abgr(122, 124, 128),2.6f, 0.010f, 0.52f, 0.78f, 0.06f, 12.2f, 44, 30, 18, 8,  0,  false, true,  SURF_ASPHALT,     PROP_OAK,       PROP_BIRCH);
    set(BIOME_VILLAGE,           "ПОСЕЛЕНИЕ",       abgr(84, 118, 56), abgr(132, 124, 108),abgr(186, 200, 212),abgr(68, 118, 52), abgr(138, 142, 64),abgr(118, 112, 104),4.5f, 0.012f, 0.48f, 0.86f, 0.10f, 10.2f, 42, 28, 20, 10, 0,  false, true,  SURF_COBBLESTONE, PROP_OAK,       PROP_BIRCH);
    set(BIOME_INDUSTRIAL,        "ПРОМЗОНА",        abgr(96, 98, 100), abgr(116, 112, 108),abgr(168, 172, 176),abgr(82, 92, 62),  abgr(102, 104, 72),abgr(96, 94, 92),   2.2f, 0.010f, 0.12f, 0.88f, 0.18f, 12.4f, 30, 40, 18, 12, 0,  false, true,  SURF_CONCRETE,    PROP_DEAD_TREE, PROP_BUSH);
    set(BIOME_COASTAL,           "ПОБЕРЕЖЬЕ",       abgr(194, 178, 134),abgr(156, 152, 138),abgr(174, 212, 232),abgr(72, 132, 64), abgr(94, 148, 72), abgr(132, 126, 114),5.0f, 0.013f, 0.42f, 0.24f, 0.36f, 11.2f, 54, 24, 14, 8,  0,  true,  true,  SURF_ASPHALT,     PROP_PALM,      PROP_PALM);
    set(BIOME_LAKESIDE,          "ОЗЁРНЫЙ КРАЙ",    abgr(64, 106, 62), abgr(114, 112, 98),abgr(170, 202, 218), abgr(48, 102, 54), abgr(76, 126, 64), abgr(108, 112, 116),6.0f, 0.014f, 0.68f, 0.22f, 0.28f, 10.8f, 40, 26, 18, 16, 0,  true,  false, SURF_ASPHALT,     PROP_BIRCH,     PROP_PINE);
    set(BIOME_RIVER_VALLEY,      "РЕЧНАЯ ДОЛИНА",   abgr(68, 112, 54), abgr(112, 108, 92),abgr(176, 202, 212), abgr(52, 108, 48), abgr(88, 132, 56), abgr(106, 108, 112),10.0f,0.015f, 0.72f, 0.20f, 0.34f, 10.8f, 40, 28, 20, 12, 0,  true,  false, SURF_ASPHALT,     PROP_OAK,       PROP_PINE);
    set(BIOME_WINTER,            "ЗИМНИЙ РЕГИОН",   abgr(218, 228, 238),abgr(186, 198, 212),abgr(206, 220, 236),abgr(68, 96, 86), abgr(188, 204, 218),abgr(132, 142, 156),11.0f,0.017f, 0.66f, 0.16f, 0.36f, 10.4f, 22, 26, 0,  16, 36, false, false, SURF_SNOW,        PROP_PINE,      PROP_DEAD_TREE);
    set(BIOME_ABANDONED,         "ЗАБРОШЕННЫЕ МЕСТА",abgr(112, 108, 86),abgr(126, 116, 98),abgr(166, 168, 162),abgr(96, 98, 62),  abgr(122, 104, 72),abgr(104, 98, 92),  5.8f, 0.015f, 0.34f, 0.56f, 0.42f, 10.4f, 24, 38, 16, 22, 0,  false, false, SURF_GRAVEL,      PROP_DEAD_TREE, PROP_BUSH);
}

const BiomeProfile& BiomeGenerator::get(BiomeId id) const {
    int idx = static_cast<int>(id);
    if (idx < 0 || idx >= BIOME_COUNT) idx = 0;
    return profiles_[idx];
}

bool BiomeGenerator::areNeighbors(BiomeId a, BiomeId b) const {
    if (a == b) return true;
    int ia = static_cast<int>(a);
    for (int i = 0; i < 5; ++i) {
        if (BIOME_NEIGHBORS[ia][i] == static_cast<uint8_t>(b)) return true;
    }
    return false;
}

BiomeId BiomeGenerator::pickNextBiome(BiomeId current, int segmentsInBiome, Rng& rng) const {
    // Stay in a biome naturally for 4..7 segments (720 m .. 1.5 km) before transitioning to a neighbor
    if (segmentsInBiome < 4) return current;
    if (segmentsInBiome < 7 && rng.next01() < 0.55f) return current;
    int idx = rng.rangeInt(0, 4);
    return static_cast<BiomeId>(BIOME_NEIGHBORS[static_cast<int>(current)][idx]);
}

WeatherKind BiomeGenerator::rollWeatherForBiome(BiomeId id, WeatherKind current, Rng& rng) const {
    // Keep weather coherent most of the time so changes feel natural
    if (rng.next01() < 0.65f) return current;
    const BiomeProfile& p = get(id);
    int total = 0;
    for (int i = 0; i < WEATHER_COUNT; ++i) total += p.weatherWeights[i];
    if (total <= 0) return WEATHER_SUNNY;
    int roll = rng.rangeInt(0, total - 1);
    for (int i = 0; i < WEATHER_COUNT; ++i) {
        roll -= p.weatherWeights[i];
        if (roll < 0) return static_cast<WeatherKind>(i);
    }
    return WEATHER_SUNNY;
}

} // namespace ir
