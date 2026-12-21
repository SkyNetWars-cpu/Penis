#include "Menu.h"
#include "../core/Math.h"
#include <cstdio>

namespace ir {

void Menu::handleInput(GameSettings& s, bool upPressed, bool downPressed,
                       bool leftPressed, bool rightPressed, bool confirmPressed,
                       bool& outRequestExit) {
    outRequestExit = false;
    if (upPressed) s.menuIndex = (s.menuIndex + ITEM_COUNT - 1) % ITEM_COUNT;
    if (downPressed) s.menuIndex = (s.menuIndex + 1) % ITEM_COUNT;

    int delta = rightPressed ? 1 : (leftPressed ? -1 : 0);
    switch (s.menuIndex) {
        case 0: // Resume
            if (confirmPressed) s.paused = false;
            break;
        case 1: // Autopilot / Manual
            if (confirmPressed || delta != 0) s.autopilot = !s.autopilot;
            break;
        case 2: // Analog sensitivity
            if (delta != 0) s.analogSens = clampf(s.analogSens + delta * 0.1f, 0.5f, 2.0f);
            break;
        case 3: // Camera distance
            if (delta != 0) s.camDist = clampf(s.camDist + delta * 0.5f, 9.5f, 15.0f);
            break;
        case 4: // Camera height
            if (delta != 0) s.camHeight = clampf(s.camHeight + delta * 0.3f, 3.2f, 7.0f);
            break;
        case 5: // Master volume
            if (delta != 0) s.masterVolume = clampf(s.masterVolume + delta * 0.1f, 0.0f, 1.0f);
            break;
        case 6: // Exit to XMB
            if (confirmPressed) outRequestExit = true;
            break;
        default:
            break;
    }
}

void Menu::render(PSPGU& gu, const TextureManager& tex, const HUD& hud,
                  const GameSettings& s) const {
    gu.begin2D();
    gu.drawRect2D(0, 0, SCR_W, SCR_H, abgr(8, 12, 18, 172));
    gu.drawRect2D(104, 38, 272, 198, abgr(18, 24, 34, 232));
    gu.drawRect2D(104, 38, 272, 26, abgr(238, 178, 56, 225));
    hud.drawText(tex, 152, 47, 1.25f, abgr(18, 20, 24), "INFINITE ROAD");

    char lines[ITEM_COUNT][48];
    std::snprintf(lines[0], sizeof(lines[0]), "ПРОДОЛЖИТЬ");
    std::snprintf(lines[1], sizeof(lines[1]), "РЕЖИМ: %s", s.autopilot ? "АВТОПИЛОТ" : "РУЧНОЕ");
    std::snprintf(lines[2], sizeof(lines[2]), "ЧУВСТВ. СТИКА: %.1f", s.analogSens);
    std::snprintf(lines[3], sizeof(lines[3]), "ДИСТ. КАМЕРЫ: %.1f M", s.camDist);
    std::snprintf(lines[4], sizeof(lines[4]), "ВЫСОТА КАМЕРЫ: %.1f M", s.camHeight);
    std::snprintf(lines[5], sizeof(lines[5]), "ГРОМКОСТЬ: %d%%", static_cast<int>(s.masterVolume * 100.0f + 0.5f));
    std::snprintf(lines[6], sizeof(lines[6]), "ВЫХОД В XMB");

    for (int i = 0; i < ITEM_COUNT; ++i) {
        float y = 76.0f + i * 21.0f;
        bool sel = (i == s.menuIndex);
        if (sel) gu.drawRect2D(114, y - 3.0f, 252, 17.0f, abgr(58, 76, 104, 220));
        hud.drawText(tex, 126, y + 1.0f, 0.95f, sel ? abgr(255, 224, 112) : abgr(224, 230, 236), lines[i]);
    }

    hud.drawText(tex, 126, 221, 0.72f, abgr(165, 175, 190), "X:ВЫБРАТЬ  LEFT/RIGHT:МЕНЯТЬ  START:НАЗАД");
    gu.end2D();
}

} // namespace ir
