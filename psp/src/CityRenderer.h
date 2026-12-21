#pragma once
#include "GameCore.h"
#include "Textures.h"

namespace ac {

class CityRenderer {
public:
    void init();
    void shutdown();
    void render(const GameCore& core);

private:
    ProceduralTextures tex_;
    bool initialized_ = false;
    float camX_ = 1580.0f, camZ_ = 1260.0f, zoom_ = 0.72f;
    float cullX_ = 740.0f, cullFrontZ_ = 820.0f, cullBackZ_ = 520.0f;

    bool inView(float x, float z, float pad = 40.0f) const;
    void bindTexture(const ProcTexture& t, bool repeat, bool nearest = false);
    void flushBatches(const LightingPalette& light);

    // 3D batch scene builders (zero per-object draw calls!)
    void buildGroundAndRiver(const GameCore& core, const LightingPalette& light);
    void buildRiverBoats(const GameCore& core, const LightingPalette& light);
    void buildRoadsAndRoundabout(const GameCore& core);
    void buildSidewalksAndParks(const GameCore& core);
    void buildSkidsAndCrosswalks(const GameCore& core);
    void buildBuildings(const GameCore& core, const LightingPalette& light);
    void buildProps(const GameCore& core, const LightingPalette& light);
    void buildTrafficLights(const GameCore& core);
    void buildEventMarkers(const GameCore& core);
    void buildVehicles(const GameCore& core, const LightingPalette& light);
    void buildPedestrians(const GameCore& core);
    void buildGlowsAndParticles(const GameCore& core, const LightingPalette& light);
    void buildRain(const GameCore& core);

    // 2D batched overlays (HUD, Cyrillic subtitles, Garage drawer)
    void buildHUD(const GameCore& core, const LightingPalette& light);
    void buildDialogueBox(const GameCore& core);
    void buildGarageDrawer(const GameCore& core);
};

} // namespace ac
