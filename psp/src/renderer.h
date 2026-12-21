#pragma once
#include "simulation.h"

namespace ac {

class PspRenderer {
public:
    void init();
    void shutdown();
    void render(const Simulation& sim);

private:
    void drawQuad(float x, float y, float w, float h, uint32_t color);
    void drawRotatedQuad(float cx, float cy, float len, float wid, float angle, uint32_t color);
    void drawLine(float x1, float y1, float x2, float y2, uint32_t color);
    void drawCircle(float cx, float cy, float r, uint32_t color, int segs = 14);
    void drawRoads(const Simulation& sim);
    void drawRiverAndBridges(const Simulation& sim);
    void drawBuildings(const Simulation& sim);
    void drawVehicles(const Simulation& sim);
    void drawPedestrians(const Simulation& sim);
    void drawTrafficLights(const Simulation& sim);
    void drawWeatherAndMood(const Simulation& sim);
    void drawHUD(const Simulation& sim);

    // World -> 480x272 screen projection
    float sx(float wx) const { return (wx - camX_) * zoom_ + 240.0f; }
    float sy(float wy) const { return (wy - camY_) * zoom_ + 136.0f; }

    float camX_ = 1580.0f;
    float camY_ = 1260.0f;
    float zoom_ = 0.56f;
    bool initialized_ = false;
};

} // namespace ac
