#include "Game.h"
#include "Math.h"
#include <pspkernel.h>
#include <psprtc.h>
#include <cstring>

namespace ir {

static inline float ticksToMs(uint64_t t0, uint64_t t1, uint32_t freq) {
    return (freq > 0) ? (static_cast<float>(t1 - t0) * 1000.0f / static_cast<float>(freq)) : 0.0f;
}

void Game::init(uint32_t seed) {
    memory_.init();
    perf_.reset();
    rng_ = Rng(seed ^ 0xA2B3C4D5u);

    settings_.autopilot = true;    // Bot drives smoothly by default
    settings_.analogSens = 1.0f;
    settings_.camDist = 11.5f;
    settings_.camHeight = 4.4f;
    settings_.masterVolume = 0.85f;
    settings_.paused = false;
    settings_.menuIndex = 0;

    world_.init(seed);
    RoadQueryResult startQ = world_.queryAtDistance(12.0f);
    Vec3 sp{0.0f, 0.0f, 12.0f};
    float startYaw = 0.0f;
    if (startQ.valid) {
        float lane = clampf(startQ.halfWidth * 0.44f, 1.8f, 3.0f);
        sp = {startQ.roadCenter.x + startQ.right.x * lane, startQ.roadY,
              startQ.roadCenter.z + startQ.right.z * lane};
        startYaw = std::atan2(startQ.tangent.x, startQ.tangent.z);
    }
    tripDist_ = 12.0f;
    vehicle_.reset(sp, startYaw);
    traffic_.init(seed);
    timeOfDay_.init(9.5f);
    weather_.init(seed);
    camera_.reset(vehicle_.getState());
    std::memset(particles_, 0, sizeof(particles_));

    gu_.init();
    textures_.init();
    renderer_.init();
    audio_.init();

    // Update memory budget tracking
    uint32_t poolBytes = sizeof(world_.pool) + sizeof(traffic_.cars_) + sizeof(particles_) +
                         renderer_.getBufferBytes() + audio_.getAudioRamBytes();
    memory_.reportStaticUsage(poolBytes + 256u * 1024u, sizeof(world_.pool),
                              VRAM_TEX_OFFSET + textures_.getVramUsedBytes());
}

void Game::shutdown() {
    audio_.shutdown();
    gu_.shutdown();
}

void Game::spawnParticle(uint8_t kind, const Vec3& pos, const Vec3& vel, float size, float maxLife, uint32_t col) {
    for (int i = 0; i < MAX_PARTICLES; ++i) {
        if (!particles_[i].active) {
            particles_[i] = {true, kind, pos, vel, maxLife, maxLife, size, col};
            return;
        }
    }
}

void Game::updateParticles(float dt) {
    for (int i = 0; i < MAX_PARTICLES; ++i) {
        Particle& p = particles_[i];
        if (!p.active) continue;
        p.life -= dt;
        if (p.life <= 0.0f) { p.active = false; continue; }
        p.pos = vadd(p.pos, vmul(p.vel, dt));
        p.size += dt * 0.45f;
    }
}

void Game::maybeShiftOrigin() {
    const Vec3& p = vehicle_.getState().pos;
    float dx = 0.0f, dz = 0.0f;
    if (std::fabs(p.x) > ORIGIN_RECENTER_M) dx = p.x;
    if (std::fabs(p.z) > ORIGIN_RECENTER_M) dz = p.z;
    if (dx == 0.0f && dz == 0.0f) return;

    world_.shiftOrigin(dx, dz);
    vehicle_.shiftOrigin(dx, dz);
    traffic_.shiftOrigin(dx, dz);
    camera_.shiftOrigin(dx, dz);
    weather_.shiftOrigin(dx, dz);
    for (int i = 0; i < MAX_PARTICLES; ++i) {
        if (particles_[i].active) {
            particles_[i].pos.x -= dx;
            particles_[i].pos.z -= dz;
        }
    }
    originRecenterCount_++;
}

static const char* eventTitleRu(EventType t) {
    switch (t) {
        case EV_ACCIDENT:      return "ДТП ВПЕРЕДИ";
        case EV_BREAKDOWN:     return "ПОЛОМКА НА ОБОЧИНЕ";
        case EV_ROADWORKS:     return "ДОРОЖНЫЕ РАБОТЫ";
        case EV_POLICE_PATROL: return "ПАТРУЛЬ ПОЛИЦИИ";
        case EV_AMBULANCE:     return "СКОРАЯ ПОМОЩЬ";
        case EV_TRAFFIC_JAM:   return "ПЛОТНЫЙ ТРАФИК";
        case EV_ANIMALS:       return "ЖИВОТНЫЕ У ДОРОГИ";
        case EV_BLOCKED_LANE:  return "ПОЛОСА ПЕРЕКРЫТА";
        case EV_HAZARD_CARGO:  return "ОПАСНЫЙ ГРУЗ";
        case EV_UNUSUAL_SCENE: return "ОСОБАЯ СИТУАЦИЯ";
        case EV_FALLEN_OBJECT: return "ПРЕПЯТСТВИЕ";
        case EV_ROADSIDE_STOP: return "СТОЯНКА У ДОРОГИ";
        default:               return "";
    }
}

void Game::updateEventBanner(float dt, bool& outChime) {
    outChime = false;
    if (eventBannerTimer_ > 0.0f) {
        eventBannerTimer_ -= dt;
        if (eventBannerTimer_ <= 0.0f) eventBannerRu_ = "";
    }
    for (int i = 0; i < world_.getPoolSize(); ++i) {
        const RoadSegment* seg = world_.getSegment(i);
        if (!seg || !seg->inUse || seg->state != SEG_ACTIVE || !seg->event.active) continue;
        float ahead = seg->cumulativeStartDist + seg->event.sPos - tripDist_;
        if (ahead > 12.0f && ahead < 85.0f && seg->id != lastActiveEventSeg_) {
            lastActiveEventSeg_ = seg->id;
            eventBannerRu_ = eventTitleRu(seg->event.type);
            eventBannerTimer_ = 3.5f;
            outChime = true;
            break;
        }
    }
}

bool Game::stepAndRender(const InputState& in, float dt) {
    if (in.requestExit) return false;
    if (in.togglePause) settings_.paused = !settings_.paused;
    if (in.cycleCamera) camera_.cycleMode();

    bool menuExit = false;
    if (settings_.paused) {
        menu_.handleInput(settings_, in.menuUp, in.menuDown, in.menuLeft, in.menuRight, in.menuConfirm, menuExit);
        if (menuExit) return false;
    } else if (in.toggleAutopilot) {
        settings_.autopilot = !settings_.autopilot;
    }

    uint64_t tStart = 0, tGen = 0, tPhys = 0, tRen = 0;
    uint32_t tickFreq = sceRtcGetTickResolution();
    sceRtcGetCurrentTick(&tStart);
    memory_.resetScratch();

    AudioFlags af{};
    af.horn = in.horn;

    BiomeId curBiome = world_.getCurrentBiome();
    RoadQueryResult curQ = world_.queryClosest(vehicle_.getState().pos);
    WeatherKind targetWeather = WEATHER_SUNNY;
    if (curQ.valid) {
        curBiome = curQ.biome;
        const RoadSegment* seg = world_.getSegment(curQ.segPoolIdx);
        if (seg) targetWeather = seg->localWeather;
    }

    LightingState light = timeOfDay_.evaluate(world_.getBiomes().get(curBiome).fogColor,
                                              weather_.getCurrent(), weather_.getStrength());

    if (!settings_.paused) {
        timeOfDay_.update(dt);
        bool thunder = false;
        weather_.update(targetWeather, camera_.getPos(), dt, thunder);
        af.thunder = thunder;

        // World streaming (strictly non-blocking FSM budget!)
        world_.update(vehicle_.getState().pos, tripDist_, dt);
        sceRtcGetCurrentTick(&tGen);

        // Physics + Autopilot / Manual driving
        bool bump = false;
        float freeX = (camera_.getMode() == CAM_FREE_ORBIT) ? in.analogX : 0.0f;
        float freeY = (camera_.getMode() == CAM_FREE_ORBIT) ? in.analogY : 0.0f;
        float steer = (camera_.getMode() == CAM_FREE_ORBIT) ? 0.0f : in.analogX;

        vehicle_.update(world_, traffic_.getCars(), traffic_.getCapacity(),
                        tripDist_, settings_.autopilot, steer, in.throttle, in.brake,
                        in.handbrake, settings_.analogSens, weather_.getGripFactor(),
                        light.headlightsOn, dt, bump);
        af.bump = bump;

        // Traffic simulation
        bool tHorn = false;
        traffic_.update(vehicle_.mutableState(), tripDist_, world_, dt, af.passbyVol, af.sirenVol, tHorn);
        if (tHorn) af.horn = true;

        // Tire dust / snow / smoke particles
        particleTimer_ += dt;
        const VehicleState& vs = vehicle_.getState();
        if (particleTimer_ > 0.07f && std::fabs(vs.speed) > 7.0f && (vs.offRoadFactor > 0.2f || vs.braking)) {
            particleTimer_ = 0.0f;
            uint32_t pCol = vs.braking ? abgr(212, 212, 216) : abgr(178, 158, 126);
            spawnParticle(vs.braking ? 0 : 1,
                          {vs.pos.x + rng_.range(-0.7f, 0.7f), vs.pos.y + 0.18f, vs.pos.z + rng_.range(-0.7f, 0.7f)},
                          {rng_.range(-0.6f, 0.6f), rng_.range(0.6f, 1.4f), rng_.range(-0.6f, 0.6f)},
                          0.45f, 0.55f, pCol);
        }
        updateParticles(dt);

        bool evChime = false;
        updateEventBanner(dt, evChime);
        af.eventChime = evChime;

        // Keep floating-point coordinates bounded forever
        maybeShiftOrigin();
        camera_.update(vehicle_.getState(), world_, settings_, freeX, freeY, dt);
        sceRtcGetCurrentTick(&tPhys);
    } else {
        tGen = tStart;
        tPhys = tStart;
    }

    audio_.pushSnapshot(vehicle_.getState(), weather_.getCurrent(), weather_.getStrength(),
                        af, settings_.masterVolume, settings_.paused);

    PerfStats pStats = perf_.getStats();
    pStats.activeTraffic = traffic_.getActiveCount();
    renderer_.renderScene(gu_, textures_, world_, vehicle_.getState(),
                          traffic_.getCars(), traffic_.getCapacity(),
                          particles_, MAX_PARTICLES, weather_, light, camera_, pStats);

    hud_.render(gu_, textures_, vehicle_.getState(), tripDist_,
                timeOfDay_.getHour(), world_.getBiomes().get(curBiome).nameRu,
                weather_.getNameRu(), camera_.getModeNameRu(), settings_.autopilot,
                vehicle_.getSurfaceGrip(), vehicle_.getSignedLat(), pStats, eventBannerRu_);

    if (settings_.paused) {
        menu_.render(gu_, textures_, hud_, settings_);
    }

    gu_.endFrame();
    sceRtcGetCurrentTick(&tRen);

    float frameMs = ticksToMs(tStart, tRen, tickFreq);
    float genMs   = ticksToMs(tStart, tGen, tickFreq);
    float physMs  = ticksToMs(tGen,   tPhys, tickFreq);
    float renMs   = ticksToMs(tPhys,  tRen, tickFreq);
    perf_.setTimings(genMs, physMs, renMs);
    perf_.setRenderCounters(pStats.drawCalls, pStats.vertices, pStats.triangles,
                            pStats.activeProps, pStats.activeTraffic, pStats.activeEvents);
    perf_.recordFrame(frameMs * 0.001f);
    return true;
}

} // namespace ir
