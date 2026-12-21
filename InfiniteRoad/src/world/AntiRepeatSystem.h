#pragma once
#include "../Types.h"

namespace ir {

class AntiRepeatSystem {
public:
    void reset();
    float scorePenalty(const HistoryEntry& candidate) const;
    void record(const HistoryEntry& entry);
    int getHistoryCount() const { return count_; }
    float getAveragePenalty() const { return avgPenalty_; }

private:
    HistoryEntry history_[HISTORY_SIZE]{};
    int head_ = 0;
    int count_ = 0;
    float avgPenalty_ = 0.0f;
};

} // namespace ir
