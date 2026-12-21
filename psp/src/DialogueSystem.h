#pragma once
#include "MathUtil.h"
#include "types.h"
#include <cstdint>

namespace ac {

enum DialogueSpeaker : uint8_t {
    SPK_NONE = 0,
    SPK_DISPATCH,
    SPK_TAXI,
    SPK_PASSENGER
};

struct DialogueLine {
    bool active;
    DialogueSpeaker speaker;
    char speakerLabel[24];
    char clipId[28];
    char text[128];
    float ttl;
    float maxTtl;
    uint8_t voicePitch; // 0=deep male, 1=mid neutral, 2=female/high
    bool isRadio;
};

struct SpeechRequest {
    bool pending;
    DialogueSpeaker speaker;
    uint8_t voicePitch;
    bool isRadio;
    char clipId[28];
    char text[128];
};

class DialogueSystem {
public:
    DialogueLine current{};
    SpeechRequest pendingSpeech{};

    void reset();
    void update(float dt);
    void clearPendingSpeech();

    void say(DialogueSpeaker spk, const char* clipId, const char* text,
             float duration, uint8_t voicePitch, bool isRadio);

    void onShiftStart();
    void onNewOrder(const PassengerOrder& order, const char* pickupName, FastRng& rng);
    void onBoarding(const PassengerOrder& order, const char* destName, FastRng& rng);
    void onHardBrake(const PassengerOrder& order, FastRng& rng);
    void onMidRideChat(const PassengerOrder& order, bool isRaining, bool isNight, bool inTraffic, FastRng& rng);
    void onTripComplete(const PassengerOrder& order, int tip, FastRng& rng);
    void onOrderCancelled();
    void onReroute(const char* reason);
    void onLowFuel();
    void onNeedService();
    void onRefueled();
    void onServiced();
    void onWeather(WeatherType w);
    void onEventAlert(EventKind kind);

private:
    DialogueLine queue_[3]{};
    int queueHead_ = 0;
    int queueCount_ = 0;
    float chatCooldown_ = 16.0f;

    void enqueueOrShow(const DialogueLine& line);
};

} // namespace ac
