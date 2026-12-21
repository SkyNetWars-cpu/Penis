#pragma once
#include "../Types.h"
#include <cstdint>

namespace ir {

struct VertTCV {
    float u, v;
    uint32_t color;
    float x, y, z;
};

struct VertCV {
    uint32_t color;
    float x, y, z;
};

class PSPGU {
public:
    void init();
    void shutdown();
    void beginFrame(uint32_t clearColor, float fogNear, float fogFar, uint32_t fogColor);
    void endFrame();
    void setCamera(const Vec3& eye, const Vec3& target, const Vec3& up, float fovDeg, float aspect, float nearZ, float farZ);
    void begin2D();
    void end2D();

    // Chunked draws staying safely inside PSP GE 16-bit vertex count limit
    void drawTrianglesTCV(const VertTCV* verts, int count, int& ioDrawCalls, int& ioVerts, int& ioTris);
    void drawTrianglesCV(const VertCV* verts, int count, int& ioDrawCalls, int& ioVerts, int& ioTris);
    void drawLinesCV(const VertCV* verts, int count, int& ioDrawCalls, int& ioVerts);

    // 2D primitives
    void drawRect2D(float x, float y, float w, float h, uint32_t color);
    void drawGradient2D(float x, float y, float w, float h, uint32_t cTop, uint32_t cBot);

private:
    static constexpr int LIST_SIZE = 256 * 1024;
    void* fbp0_ = nullptr;
    void* fbp1_ = nullptr;
    void* zbp_ = nullptr;
    bool initialized_ = false;
};

} // namespace ir
