#include "AntiRepeatSystem.h"
#include <cstring>

namespace ir {

void AntiRepeatSystem::reset() {
    std::memset(history_, 0, sizeof(history_));
    head_ = 0;
    count_ = 0;
    avgPenalty_ = 0.0f;
}

float AntiRepeatSystem::scorePenalty(const HistoryEntry& c) const {
    if (count_ == 0) return 0.0f;
    float penalty = 0.0f;
    for (int age = 0; age < count_; ++age) {
        int idx = (head_ - 1 - age + HISTORY_SIZE) % HISTORY_SIZE;
        const HistoryEntry& h = history_[idx];
        // More recent segments receive exponentially stronger similarity penalty
        float recency = 1.0f / (1.0f + age * 0.24f);
        float sim = 0.0f;
        if (h.roadType == c.roadType)     sim += 2.6f;
        if (h.biome == c.biome)           sim += 0.7f;
        if (h.floraHash == c.floraHash)   sim += 1.0f;
        if (h.densityBin == c.densityBin) sim += 0.8f;
        if (h.colorBin == c.colorBin)     sim += 0.9f;
        if (h.infraMask == c.infraMask)   sim += 1.1f;
        if (h.weather == c.weather)       sim += 0.4f;
        if (c.eventType != EV_NONE && h.eventType == c.eventType) sim += 3.5f;
        penalty += sim * recency;
    }
    return penalty;
}

void AntiRepeatSystem::record(const HistoryEntry& entry) {
    float p = scorePenalty(entry);
    avgPenalty_ = (count_ == 0) ? p : (avgPenalty_ * 0.92f + p * 0.08f);
    history_[head_] = entry;
    head_ = (head_ + 1) % HISTORY_SIZE;
    if (count_ < HISTORY_SIZE) count_++;
}

} // namespace ir
