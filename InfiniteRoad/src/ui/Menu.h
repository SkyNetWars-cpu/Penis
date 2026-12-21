#pragma once
#include "../Types.h"
#include "../graphics/PSPGU.h"
#include "../graphics/TextureManager.h"
#include "HUD.h"

namespace ir {

class Menu {
public:
    static constexpr int ITEM_COUNT = 7;

    void handleInput(GameSettings& s, bool upPressed, bool downPressed,
                     bool leftPressed, bool rightPressed, bool confirmPressed,
                     bool& outRequestExit);

    void render(PSPGU& gu, const TextureManager& tex, const HUD& hud,
                const GameSettings& s) const;
};

} // namespace ir
