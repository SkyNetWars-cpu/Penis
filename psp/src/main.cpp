#include <pspkernel.h>
#include <pspctrl.h>
#include <psppower.h>
#include <psprtc.h>
#include <cstring>

#include "AudioManager.h"
#include "CityRenderer.h"
#include "GameCore.h"
#include "SaveSystem.h"

PSP_MODULE_INFO("AutonomousCity", 0, 1, 0);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER | THREAD_ATTR_VFPU);

static bool g_running = true;

int exitCallback(int, int, void*) {
    g_running = false;
    return 0;
}

int callbackThread(SceSize, void*) {
    int cbid = sceKernelCreateCallback("ExitCallback", exitCallback, nullptr);
    sceKernelRegisterExitCallback(cbid);
    sceKernelSleepThreadCB();
    return 0;
}

void setupCallbacks() {
    int thid = sceKernelCreateThread("update_thread", callbackThread, 0x11, 0xFA0, 0, nullptr);
    if (thid >= 0) sceKernelStartThread(thid, 0, nullptr);
}

int main() {
    scePowerSetClockFrequency(333, 333, 166);
    setupCallbacks();

    sceCtrlSetSamplingCycle(0);
    sceCtrlSetSamplingMode(PSP_CTRL_MODE_ANALOG);

    static ac::GameCore core;
    static ac::CityRenderer renderer;
    static ac::AudioManager audio;
    static ac::SaveSystem saveSys;

    ac::EconomyData loaded{};
    bool hasSave = saveSys.load(loaded);
    core.init(hasSave ? &loaded : nullptr);
    renderer.init();
    audio.init();

    uint64_t prevTick = 0;
    uint32_t tickRes = sceRtcGetTickResolution();
    sceRtcGetCurrentTick(&prevTick);
    unsigned int prevBtns = 0;

    while (g_running) {
        uint64_t curTick = 0;
        sceRtcGetCurrentTick(&curTick);
        float dt = static_cast<float>(curTick - prevTick) / static_cast<float>(tickRes);
        prevTick = curTick;
        if (dt > 0.06f) dt = 0.06f;
        if (dt < 0.001f) dt = 0.033f;

        SceCtrlData pad;
        std::memset(&pad, 0, sizeof(pad));
        sceCtrlPeekBufferPositive(&pad, 1);
        unsigned int pressed = pad.Buttons & ~prevBtns;
        prevBtns = pad.Buttons;

        if (core.garageOpen) {
            if (pressed & PSP_CTRL_UP) core.selectedUpgrade = (core.selectedUpgrade + ac::UPG_COUNT - 1) % ac::UPG_COUNT;
            if (pressed & PSP_CTRL_DOWN) core.selectedUpgrade = (core.selectedUpgrade + 1) % ac::UPG_COUNT;
            if (pressed & PSP_CTRL_CROSS) core.buySelectedUpgrade();
            if (pressed & PSP_CTRL_TRIANGLE || pressed & PSP_CTRL_CIRCLE) core.garageOpen = false;
        } else {
            float ax = (static_cast<int>(pad.Lx) - 128) / 128.0f;
            float ay = (static_cast<int>(pad.Ly) - 128) / 128.0f;
            float px = (pad.Buttons & PSP_CTRL_RIGHT) ? 1.0f : (pad.Buttons & PSP_CTRL_LEFT) ? -1.0f : ((ax > 0.25f || ax < -0.25f) ? ax : 0.0f);
            float py = (pad.Buttons & PSP_CTRL_DOWN) ? 1.0f : (pad.Buttons & PSP_CTRL_UP) ? -1.0f : ((ay > 0.25f || ay < -0.25f) ? ay : 0.0f);
            if (px != 0.0f || py != 0.0f) {
                float spd = 380.0f / core.camera.zoom;
                core.camera.panBy(px * spd * dt, py * spd * dt);
            }

            if (pressed & PSP_CTRL_LTRIGGER) core.camera.cycleMode(-1);
            if (pressed & PSP_CTRL_RTRIGGER) core.camera.cycleMode(1);
            if (pressed & PSP_CTRL_CROSS) core.paused = !core.paused;
            if (pressed & PSP_CTRL_CIRCLE) { core.weather.cycleNext(); core.pushNotif(core.weather.getLabel(), 0, 3.0f); }
            if (pressed & PSP_CTRL_SQUARE) core.triggerRandomEvent();
            if (pressed & PSP_CTRL_TRIANGLE) core.garageOpen = true;
            if (pressed & PSP_CTRL_SELECT) core.cycleSimSpeed();
            if (pressed & PSP_CTRL_START) core.camera.setMode(ac::CAM_FOLLOW);
        }

        core.step(dt);
        if (core.saveDirty) {
            saveSys.save(core.economy.data);
            core.saveDirty = false;
        }

        renderer.render(core);
        audio.update(core, dt);
    }

    saveSys.save(core.economy.data);
    audio.shutdown();
    renderer.shutdown();
    sceKernelExitGame();
    return 0;
}
