#pragma once
#include "../Types.h"
#include "../graphics/PSPGU.h"
#include "../graphics/TextureManager.h"

namespace ir {

class HUD {
public:
    void drawText(const TextureManager& tex, float x, float y, float scale,
                  uint32_t color, const char* utf8) const;
    void render(PSPGU& gu, const TextureManager& tex,
                const VehicleState& v, float totalTripMeters,
                float hour, const char* biomeNameRu, const char* weatherNameRu,
                const char* camModeRu, bool autopilot, float surfaceGrip, float signedLat,
                const PerfStats& perf, const char* eventBannerRu) const;
};

} // namespace ir
