#include <pspkernel.h>
#include <pspctrl.h>
#include <psppower.h>
#include <pspdisplay.h>
#include <psprtc.h>
#include <cstring>

#include "simulation.h"
#include "renderer.h"
#include "audio.h"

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
    // Full 333 MHz CPU / 166 MHz bus clock for locked 30 FPS city simulation
    scePowerSetClockFrequency(333, 333, 166);
    setupCallbacks();

    sceCtrlSetSamplingCycle(0);
    sceCtrlSetSamplingMode(PSP_CTRL_MODE_ANALOG);

    static ac::Simulation sim;
    static ac::PspRenderer renderer;
    static ac::PspAudio audio;

    sim.init();
    renderer.init();
    audio.init();

    uint64_t prevTick = 0;
    uint32_t tickRes = sceRtcGetTickResolution();
    sceRtcGetCurrentTick(&prevTick);

    unsigned int prevButtons = 0;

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
        unsigned int pressed = pad.Buttons & ~prevButtons;
        prevButtons = pad.Buttons;

        // Analog stick & D-Pad smooth observer camera pan
        float ax = (static_cast<int>(pad.Lx) - 128) / 128.0f;
        float ay = (static_cast<int>(pad.Ly) - 128) / 128.0f;
        float panX = (pad.Buttons & PSP_CTRL_RIGHT) ? 1.0f : (pad.Buttons & PSP_CTRL_LEFT) ? -1.0f : (ax > 0.25f || ax < -0.25f ? ax : 0.0f);
        float panY = (pad.Buttons & PSP_CTRL_DOWN) ? 1.0f : (pad.Buttons & PSP_CTRL_UP) ? -1.0f : (ay > 0.25f || ay < -0.25f ? ay : 0.0f);
        if (panX != 0.0f || panY != 0.0f) {
            float spd = 380.0f / sim.camZoom;
            sim.panCamera(panX * spd * dt, panY * spd * dt);
        }

        // Buttons mapping
        if (pressed & PSP_CTRL_LTRIGGER) sim.cycleCameraMode(-1);
        if (pressed & PSP_CTRL_RTRIGGER) sim.cycleCameraMode(1);
        if (pressed & PSP_CTRL_CROSS) sim.paused = !sim.paused;
        if (pressed & PSP_CTRL_CIRCLE) sim.cycleWeather();
        if (pressed & PSP_CTRL_SQUARE) sim.triggerEvent();
        if (pressed & PSP_CTRL_TRIANGLE) {
            sim.simSpeed = (sim.simSpeed < 1.5f) ? 2.0f : (sim.simSpeed < 3.0f ? 4.0f : 1.0f);
        }
        if (pressed & PSP_CTRL_START) {
            sim.camMode = ac::CAM_FOLLOW;
            sim.camZoom = 0.56f;
            sim.camIdle = 99.0f;
        }

        sim.step(dt);
        renderer.render(sim);
        audio.update(sim);
    }

    audio.shutdown();
    renderer.shutdown();
    sceKernelExitGame();
    return 0;
}
