#include "PSPGU.h"
#include <pspgu.h>
#include <pspgum.h>
#include <pspdisplay.h>
#include <pspkernel.h>
#include <cstring>

namespace ir {

static unsigned int __attribute__((aligned(16))) g_guList[256 * 1024 / 4];

void PSPGU::init() {
    if (initialized_) return;
    fbp0_ = reinterpret_cast<void*>(0);
    fbp1_ = reinterpret_cast<void*>(VRAM_FB_BYTES);
    zbp_  = reinterpret_cast<void*>(VRAM_FB_BYTES * 2u);

    sceGuInit();
    sceGuStart(GU_DIRECT, g_guList);

    sceGuDrawBuffer(GU_PSM_5650, fbp0_, BUF_W);
    sceGuDispBuffer(SCR_W, SCR_H, fbp1_, BUF_W);
    sceGuDepthBuffer(zbp_, BUF_W);

    sceGuOffset(2048 - (SCR_W / 2), 2048 - (SCR_H / 2));
    sceGuViewport(2048, 2048, SCR_W, SCR_H);
    sceGuDepthRange(65535, 0);
    sceGuScissor(0, 0, SCR_W, SCR_H);
    sceGuEnable(GU_SCISSOR_TEST);
    sceGuDepthFunc(GU_GEQUAL);
    sceGuEnable(GU_DEPTH_TEST);
    sceGuFrontFace(GU_CW);
    sceGuShadeModel(GU_SMOOTH);
    sceGuDisable(GU_CULL_FACE);
    sceGuEnable(GU_CLIP_PLANES);
    sceGuEnable(GU_BLEND);
    sceGuBlendFunc(GU_ADD, GU_SRC_ALPHA, GU_ONE_MINUS_SRC_ALPHA, 0, 0);
    sceGuTexFunc(GU_TFX_MODULATE, GU_TCC_RGBA);
    sceGuFinish();
    sceGuSync(0, 0);

    sceDisplayWaitVblankStart();
    sceGuDisplay(GU_TRUE);
    initialized_ = true;
}

void PSPGU::shutdown() {
    if (!initialized_) return;
    sceGuTerm();
    initialized_ = false;
}

void PSPGU::beginFrame(uint32_t clearColor, float fogNear, float fogFar, uint32_t fogColor) {
    sceGuStart(GU_DIRECT, g_guList);
    sceGuClearColor(clearColor);
    sceGuClearDepth(0);
    sceGuClear(GU_COLOR_BUFFER_BIT | GU_DEPTH_BUFFER_BIT);
    sceGuEnable(GU_DEPTH_TEST);
    sceGuEnable(GU_FOG);
    sceGuFog(fogNear, fogFar, fogColor);
}

void PSPGU::endFrame() {
    sceGuFinish();
    sceGuSync(0, 0);
    sceDisplayWaitVblankStart();
    sceGuSwapBuffers();
}

void PSPGU::setCamera(const Vec3& eye, const Vec3& target, const Vec3& up,
                      float fovDeg, float aspect, float nearZ, float farZ) {
    sceGumMatrixMode(GU_PROJECTION);
    sceGumLoadIdentity();
    sceGumPerspective(fovDeg, aspect, nearZ, farZ);

    sceGumMatrixMode(GU_VIEW);
    sceGumLoadIdentity();
    ScePspFVector3 e{eye.x, eye.y, eye.z};
    ScePspFVector3 t{target.x, target.y, target.z};
    ScePspFVector3 u{up.x, up.y, up.z};
    sceGumLookAt(&e, &t, &u);

    sceGumMatrixMode(GU_MODEL);
    sceGumLoadIdentity();
}

void PSPGU::begin2D() {
    // Restore depth writes after translucent 3D passes before drawing overlays.
    sceGuDepthMask(GU_TRUE);
    sceGuDisable(GU_DEPTH_TEST);
    sceGuDisable(GU_FOG);
    sceGuEnable(GU_BLEND);
    sceGuBlendFunc(GU_ADD, GU_SRC_ALPHA, GU_ONE_MINUS_SRC_ALPHA, 0, 0);
}

void PSPGU::end2D() {
    sceGuEnable(GU_DEPTH_TEST);
}

void PSPGU::drawTrianglesTCV(const VertTCV* verts, int count, int& ioDrawCalls, int& ioVerts, int& ioTris) {
    if (count < 3) return;
    constexpr int MAX_CHUNK = 3000;
    for (int offset = 0; offset < count; offset += MAX_CHUNK) {
        int n = count - offset;
        if (n > MAX_CHUNK) n = MAX_CHUNK;
        n -= (n % 3);
        if (n <= 0) break;

        VertTCV* gpu = static_cast<VertTCV*>(sceGuGetMemory(static_cast<int>(n * sizeof(VertTCV))));
        std::memcpy(gpu, verts + offset, static_cast<size_t>(n * sizeof(VertTCV)));
        sceGumDrawArray(GU_TRIANGLES,
                        GU_TEXTURE_32BITF | GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_3D,
                        n, nullptr, gpu);
        ioDrawCalls++;
        ioVerts += n;
        ioTris += n / 3;
    }
}

void PSPGU::drawTrianglesCV(const VertCV* verts, int count, int& ioDrawCalls, int& ioVerts, int& ioTris) {
    if (count < 3) return;
    constexpr int MAX_CHUNK = 3000;
    for (int offset = 0; offset < count; offset += MAX_CHUNK) {
        int n = count - offset;
        if (n > MAX_CHUNK) n = MAX_CHUNK;
        n -= (n % 3);
        if (n <= 0) break;

        VertCV* gpu = static_cast<VertCV*>(sceGuGetMemory(static_cast<int>(n * sizeof(VertCV))));
        std::memcpy(gpu, verts + offset, static_cast<size_t>(n * sizeof(VertCV)));
        sceGumDrawArray(GU_TRIANGLES,
                        GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_3D,
                        n, nullptr, gpu);
        ioDrawCalls++;
        ioVerts += n;
        ioTris += n / 3;
    }
}

void PSPGU::drawLinesCV(const VertCV* verts, int count, int& ioDrawCalls, int& ioVerts) {
    if (count < 2) return;
    count -= (count % 2);
    VertCV* gpu = static_cast<VertCV*>(sceGuGetMemory(static_cast<int>(count * sizeof(VertCV))));
    std::memcpy(gpu, verts, static_cast<size_t>(count * sizeof(VertCV)));
    sceGumDrawArray(GU_LINES,
                    GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_3D,
                    count, nullptr, gpu);
    ioDrawCalls++;
    ioVerts += count;
}

void PSPGU::drawRect2D(float x, float y, float w, float h, uint32_t color) {
    drawGradient2D(x, y, w, h, color, color);
}

void PSPGU::drawGradient2D(float x, float y, float w, float h, uint32_t cTop, uint32_t cBot) {
    sceGuDisable(GU_TEXTURE_2D);
    VertCV* v = static_cast<VertCV*>(sceGuGetMemory(static_cast<int>(6 * sizeof(VertCV))));
    v[0] = {cTop, x,     y,     0.0f};
    v[1] = {cTop, x + w, y,     0.0f};
    v[2] = {cBot, x + w, y + h, 0.0f};
    v[3] = {cTop, x,     y,     0.0f};
    v[4] = {cBot, x + w, y + h, 0.0f};
    v[5] = {cBot, x,     y + h, 0.0f};
    sceGuDrawArray(GU_TRIANGLES, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_2D, 6, nullptr, v);
}

} // namespace ir
