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

    void bindTexture(const ProcTexture& t, bool repeat, bool nearest = false);

    // True 3D PSP GU / GUM primitives (Y-up world: x=worldX, y=height, z=worldY)
    void drawFlatQuad3D(float cx, float y, float cz, float len, float wid, float angleY,
                        float uScale, float vScale, uint32_t color, bool textured);
    void drawBox3D(float cx, float y0, float cz, float sx, float sy, float sz,
                   uint32_t colTop, uint32_t colSide, uint32_t colFront, bool texSides = false);
    void drawDisc3D(float cx, float y, float cz, float r, uint32_t color, int segs = 16);
    void drawGlow3D(float cx, float y, float cz, float r, uint32_t color);
    void drawPyramid3D(float cx, float y0, float cz, float r, float h, uint32_t colLight, uint32_t colDark);
    void drawLine3D(float x1, float y1, float z1, float x2, float y2, float z2, uint32_t color);

    // 2D overlay helpers (HUD, Cyrillic subtitles, Garage drawer)
    void drawQuad2D(float x, float y, float w, float h, uint32_t color);
    void drawTexQuad2D(float x, float y, float w, float h, float u0, float v0, float u1, float v1, uint32_t color);
    void drawTextUTF8(float x, float y, float scale, uint32_t color, const char* text);

    // Scene passes
    void drawGroundAndRiver3D(const GameCore& core, const LightingPalette& light);
    void drawRoadsAndRoundabout3D(const GameCore& core);
    void drawSidewalksAndParks3D(const GameCore& core);
    void drawSkidsAndCrosswalks3D(const GameCore& core);
    void drawBuildings3D(const GameCore& core, const LightingPalette& light);
    void drawProps3D(const GameCore& core, const LightingPalette& light);
    void drawTrafficLights3D(const GameCore& core, const LightingPalette& light);
    void drawEventMarkers3D(const GameCore& core);
    void drawVehicles3D(const GameCore& core, const LightingPalette& light);
    void drawPedestrians3D(const GameCore& core);
    void drawGlowsAndParticles3D(const GameCore& core, const LightingPalette& light);
    void drawRain3D(const GameCore& core);

    void drawHUD(const GameCore& core, const LightingPalette& light);
    void drawDialogueBox(const GameCore& core);
    void drawGarageDrawer(const GameCore& core);
};

} // namespace ac
