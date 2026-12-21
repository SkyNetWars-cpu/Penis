#include "Game.h"
#include "Math.h"
#include <pspkernel.h>
#include <psppower.h>
#include <pspctrl.h>
#include <psprtc.h>

PSP_MODULE_INFO("InfiniteRoad", 0, 1, 0);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER | THREAD_ATTR_VFPU);
PSP_HEAP_SIZE_KB(16 * 1024); // Leaves safe room on 32 MB PSP Street!

static volatile bool g_running = true;

static int exitCallback(int arg1, int arg2, void* common) {
    (void)arg1; (void)arg2; (void)common;
    g_running = false;
    return 0;
}

static int callbackThread(SceSize args, void* argp) {
    (void)args; (void)argp;
    int cbid = sceKernelCreateCallback("IR_ExitCB", exitCallback, nullptr);
    sceKernelRegisterExitCallback(cbid);
    sceKernelSleepThreadCB();
    return 0;
}

static void setupCallbacks() {
    int thid = sceKernelCreateThread("IR_UpdateThread", callbackThread, 0x11, 0xFA0, 0, nullptr);
    if (thid >= 0) sceKernelStartThread(thid, 0, nullptr);
}

static inline float normalizeAxis(unsigned char v) {
    float f = (static_cast<float>(v) - 128.0f) / 128.0f;
    if (f > -0.14f && f < 0.14f) return 0.0f; // deadzone against worn analog sticks
    return ir::clampf(f, -1.0f, 1.0f);
}

int main() {
    setupCallbacks();
    // Run Sony PSP / PSP Street at full hardware 333 MHz CPU / 166 MHz bus
    scePowerSetClockFrequency(333, 333, 166);

    sceCtrlSetSamplingCycle(0);
    sceCtrlSetSamplingMode(PSP_CTRL_MODE_ANALOG);

    ir::Game game;
    game.init(20261221u);

    uint64_t lastTick = 0;
    uint32_t tickFreq = sceRtcGetTickResolution();
    sceRtcGetCurrentTick(&lastTick);

    unsigned int prevButtons = 0;

    while (g_running) {
        SceCtrlData pad;
        sceCtrlReadBufferPositive(&pad, 1);
        unsigned int pressed = pad.Buttons & ~prevButtons;
        prevButtons = pad.Buttons;

        ir::InputState in{};
        in.analogX = normalizeAxis(pad.Lx);
        in.analogY = normalizeAxis(pad.Ly);
        in.throttle = (pad.Buttons & PSP_CTRL_RTRIGGER) ? 1.0f : 0.0f;
        in.brake    = (pad.Buttons & PSP_CTRL_LTRIGGER) ? 1.0f : 0.0f;
        in.handbrake = (pad.Buttons & PSP_CTRL_CROSS) != 0;
        in.horn      = (pressed & PSP_CTRL_CIRCLE) != 0;
        in.toggleAutopilot = (pressed & PSP_CTRL_SQUARE) != 0;
        in.cycleCamera     = (pressed & PSP_CTRL_TRIANGLE) != 0;
        in.togglePause     = (pressed & PSP_CTRL_START) != 0;
        in.menuUp      = (pressed & PSP_CTRL_UP) != 0;
        in.menuDown    = (pressed & PSP_CTRL_DOWN) != 0;
        in.menuLeft    = (pressed & PSP_CTRL_LEFT) != 0;
        in.menuRight   = (pressed & PSP_CTRL_RIGHT) != 0;
        in.menuConfirm = (pressed & PSP_CTRL_CROSS) != 0;
        // SELECT always provides instant clean exit to XMB
        in.requestExit = (pressed & PSP_CTRL_SELECT) != 0;

        uint64_t nowTick = 0;
        sceRtcGetCurrentTick(&nowTick);
        float dt = (tickFreq > 0) ? (static_cast<float>(nowTick - lastTick) / static_cast<float>(tickFreq)) : (1.0f / 30.0f);
        lastTick = nowTick;
        dt = ir::clampf(dt, 0.008f, 0.05f);

        if (!game.stepAndRender(in, dt)) {
            g_running = false;
        }
    }

    game.shutdown();
    sceKernelExitGame();
    return 0;
}
