#include "PerformanceMonitor.h"
#include <cstring>

namespace ir {

void PerformanceMonitor::reset() {
    std::memset(&stats_, 0, sizeof(stats_));
    accumTime_ = 0.0f;
    frameCount_ = 0;
    stats_.fps = 30;
}

void PerformanceMonitor::recordFrame(float dt) {
    stats_.frameMs = dt * 1000.0f;
    accumTime_ += dt;
    frameCount_++;
    if (accumTime_ >= 0.5f) {
        stats_.fps = static_cast<int>(frameCount_ / accumTime_ + 0.5f);
        accumTime_ = 0.0f;
        frameCount_ = 0;
    }
}

void PerformanceMonitor::setTimings(float genMs, float physicsMs, float renderMs) {
    stats_.genMs = genMs;
    stats_.physicsMs = physicsMs;
    stats_.renderMs = renderMs;
}

void PerformanceMonitor::setRenderCounters(int drawCalls, int vertices, int triangles,
                                           int activeProps, int activeTraffic, int activeEvents) {
    stats_.drawCalls = drawCalls;
    stats_.vertices = vertices;
    stats_.triangles = triangles;
    stats_.activeProps = activeProps;
    stats_.activeTraffic = activeTraffic;
    stats_.activeEvents = activeEvents;
}

} // namespace ir
