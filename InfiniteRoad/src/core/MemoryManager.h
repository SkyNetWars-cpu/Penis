#pragma once
#include "../Types.h"
#include <cstdint>

namespace ir {

class MemoryManager {
public:
    static constexpr uint32_t ARENA_CAPACITY = 64u * 1024u; // Small scratch arena (no gameplay malloc!)

    void init();
    void resetScratch();
    void* allocScratch(uint32_t bytes, uint32_t align = 16u);
    void reportStaticUsage(uint32_t staticBytes, uint32_t poolBytes, uint32_t vramBytes);

    const MemoryStats& getStats() const { return stats_; }

private:
    alignas(16) uint8_t arena_[ARENA_CAPACITY]{};
    uint32_t offset_ = 0;
    MemoryStats stats_{};
};

} // namespace ir
