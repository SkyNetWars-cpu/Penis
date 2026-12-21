#pragma once
#include "../Types.h"

namespace ir {

class PerformanceMonitor {
public:
    void reset();
    void recordFrame(float dt);
    void setTimings(float genMs, float physicsMs, float renderMs);
    void setRenderCounters(int drawCalls, int vertices, int triangles, int activeProps, int activeTraffic, int activeEvents);

    const PerfStats& getStats() const { return stats_; }

private:
    PerfStats stats_{};
    float accumTime_ = 0.0f;
    int frameCount_ = 0;
};

} // namespace ir
