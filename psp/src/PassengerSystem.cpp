#include "PassengerSystem.h"

namespace ac {

struct Arch {
    PassengerType type;
    const char* label;
    float fareMult;
    float patience;
    int8_t speedPref;
    int cMin, cMax;
    float lugChance;
};

static const Arch ARCHS[10] = {
    {PT_REGULAR, "REGULAR",      1.00f, 100,  0, 1, 1, 0.20f},
    {PT_LATE,    "RUNNING LATE", 1.35f,  64,  1, 1, 1, 0.10f},
    {PT_WEALTHY, "VIP CLIENT",   1.85f,  88,  0, 1, 1, 0.35f},
    {PT_TOURIST, "TOURIST",      1.30f, 120, -1, 1, 2, 0.85f},
    {PT_NIGHT,   "NIGHT GUEST",  1.45f,  92,  0, 1, 2, 0.05f},
    {PT_LUGGAGE, "HEAVY BAGS",   1.25f,  96, -1, 1, 1, 1.00f},
    {PT_FAMILY,  "FAMILY",       1.40f, 105, -1, 3, 4, 0.50f},
    {PT_FRIENDS, "FRIENDS",      1.50f,  86,  0, 2, 4, 0.10f},
    {PT_NERVOUS, "NERVOUS",      1.15f,  74, -1, 1, 1, 0.15f},
    {PT_HURRIED, "IN A HURRY",   1.45f,  68,  1, 1, 1, 0.10f},
};

static const char* NAMES[12] = {
    "ALEX", "MARIA", "DMITRY", "ANNA", "IGOR", "ELENA",
    "SERGEY", "OLGA", "ARTEM", "MAX", "VIKA", "PAVEL"
};

PassengerOrder PassengerSystem::generate(const PointOfInterest* pois, int poiCount, TimePhase phase,
                                         uint8_t comfortLvl, uint8_t capacityLvl, FastRng& rng) const {
    PassengerOrder o{};
    o.active = true;
    o.pickupPoi = 0;
    o.dropoffPoi = (poiCount > 1) ? 1 : 0;

    for (int t = 0; t < 20; ++t) {
        int idx = rng.rangeInt(0, poiCount - 1);
        if (pois[idx].kind != POI_GAS && pois[idx].kind != POI_SERVICE) { o.pickupPoi = idx; break; }
    }
    for (int t = 0; t < 24; ++t) {
        int idx = rng.rangeInt(0, poiCount - 1);
        if (idx == o.pickupPoi || pois[idx].kind == POI_GAS || pois[idx].kind == POI_SERVICE) continue;
        if (distf(pois[idx].curbX, pois[idx].curbY, pois[o.pickupPoi].curbX, pois[o.pickupPoi].curbY) > 420.0f) {
            o.dropoffPoi = idx;
            break;
        }
    }

    int aIdx = rng.rangeInt(0, 9);
    if (ARCHS[aIdx].type == PT_NIGHT && phase != PHASE_NIGHT && phase != PHASE_EVENING) aIdx = 0;
    const Arch& a = ARCHS[aIdx];

    float d = distf(pois[o.pickupPoi].curbX, pois[o.pickupPoi].curbY,
                    pois[o.dropoffPoi].curbX, pois[o.dropoffPoi].curbY);
    o.baseFare = static_cast<int>((180.0f + d * 0.24f) * a.fareMult * (1.0f + (comfortLvl - 1) * 0.08f));
    o.estimatedFare = o.baseFare;
    o.tipBonus = static_cast<int>(o.baseFare * ((a.type == PT_WEALTHY) ? 0.35f : 0.16f));
    o.type = a.type;
    o.name = NAMES[rng.rangeInt(0, 11)];
    o.typeLabel = a.label;
    o.patience = a.patience;
    o.maxPatience = a.patience;
    o.satisfaction = 95.0f;
    o.speedPref = a.speedPref;
    int maxSeats = 3 + capacityLvl;
    int rawCount = rng.rangeInt(a.cMin, a.cMax);
    o.count = static_cast<uint8_t>((rawCount < maxSeats) ? rawCount : maxSeats);
    o.hasLuggage = (rng.next01() < a.lugChance);
    o.pedIndex = -1;
    o.shirtColor = abgr(static_cast<uint8_t>(rng.rangeInt(60, 240)),
                        static_cast<uint8_t>(rng.rangeInt(60, 220)),
                        static_cast<uint8_t>(rng.rangeInt(60, 240)));
    o.hairColor = abgr(40, 28, 20);
    o.complaintTimer = 0.0f;
    o.complaintText = nullptr;
    return o;
}

} // namespace ac
