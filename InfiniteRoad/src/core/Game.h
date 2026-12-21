#pragma once
#include "../Types.h"
#include "../core/MemoryManager.h"
#include "../core/PerformanceMonitor.h"
#include "../world/WorldStreamer.h"
#include "../vehicle/Vehicle.h"
#include "../traffic/TrafficManager.h"
#include "../environment/TimeOfDay.h"
#include "../environment/WeatherSystem.h"
#include "../graphics/Camera.h"
#include "../graphics/PSPGU.h"
#include "../graphics/TextureManager.h"
#include "../graphics/Renderer.h"
#include "../audio/AudioManager.h"
#include "../ui/HUD.h"
#include "../ui/Menu.h"

namespace ir {

struct InputState {
    float analogX;
    float analogY;
    float throttle;
    float brake;
    bool handbrake;
    bool horn;
    bool toggleAutopilot;
    bool cycleCamera;
    bool togglePause;
    bool menuUp;
    bool menuDown;
    bool menuLeft;
    bool menuRight;
    bool menuConfirm;
    bool requestExit;
};

class Game {
public:
    void init(uint32_t seed);
    void shutdown();
    bool stepAndRender(const InputState& in, float dt);

    const MemoryStats& getMemoryStats() const { return memory_.getStats(); }
    const PerfStats& getPerfStats() const { return perf_.getStats(); }
    GameSettings& settings() { return settings_; }

private:
    MemoryManager memory_;
    PerformanceMonitor perf_;
    WorldStreamer world_;
    Vehicle vehicle_;
    TrafficManager traffic_;
    TimeOfDay timeOfDay_;
    WeatherSystem weather_;
    ThirdPersonCamera camera_;
    PSPGU gu_;
    TextureManager textures_;
    Renderer renderer_;
    AudioManager audio_;
    HUD hud_;
    Menu menu_;

    GameSettings settings_{};
    Particle particles_[MAX_PARTICLES]{};
    float tripDist_ = 0.0f;
    float particleTimer_ = 0.0f;
    int originRecenterCount_ = 0;
    uint32_t lastActiveEventSeg_ = 0xFFFFFFFFu;
    const char* eventBannerRu_ = "";
    float eventBannerTimer_ = 0.0f;
    Rng rng_{987654321u};

    void spawnParticle(uint8_t kind, const Vec3& pos, const Vec3& vel, float size, float maxLife, uint32_t col);
    void updateParticles(float dt);
    void maybeShiftOrigin();
    void updateEventBanner(float dt, bool& outChime);
};

} // namespace ir
