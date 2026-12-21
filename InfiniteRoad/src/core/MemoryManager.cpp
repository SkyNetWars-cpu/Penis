#include "MemoryManager.h"
#include <cstring>

namespace ir {

void MemoryManager::init() {
    offset_ = 0;
    std::memset(&stats_, 0, sizeof(stats_));
    stats_.ramArenaCap = ARENA_CAPACITY;
    stats_.vramCapBytes = VRAM_SIZE_BYTES;
}

void MemoryManager::resetScratch() {
    offset_ = 0;
    stats_.ramArenaUsed = 0;
}

void* MemoryManager::allocScratch(uint32_t bytes, uint32_t align) {
    if (align < 4u) align = 4u;
    uint32_t alignedOff = (offset_ + (align - 1u)) & ~(align - 1u);
    if (alignedOff + bytes > ARENA_CAPACITY) return nullptr;
    void* ptr = &arena_[alignedOff];
    offset_ = alignedOff + bytes;
    stats_.ramArenaUsed = offset_;
    return ptr;
}

void MemoryManager::reportStaticUsage(uint32_t staticBytes, uint32_t poolBytes, uint32_t vramBytes) {
    stats_.ramStaticBytes = staticBytes;
    stats_.ramPoolBytes = poolBytes;
    stats_.vramUsedBytes = vramBytes;
}

} // namespace ir
