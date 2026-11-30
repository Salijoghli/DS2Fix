#pragma once
// Remembers which XInput slots have no controller, so calls for those slots can be answered without asking
// XInput. On an empty slot XInputGetState / XInputGetCapabilities look for a device each time and can take
// milliseconds (Microsoft's docs warn against polling empty slots every frame); a connected pad answers fast.
// Pure logic (time is passed in) so it can be unit tested; thread-safe through atomics.

#include <atomic>
#include <cstdint>

namespace input {
class EmptySlotCache {
public:
    static constexpr unsigned kSlots = 4;           // XUSER_MAX_COUNT
    static constexpr uint64_t kRetryMs = 2000;      // an empty slot is asked again after this (hot-plug latency)
    static constexpr uint64_t kStaggerMs = 250;     // at most one real call for an empty slot per this interval

    // True if the real XInput function should be called for `slot`. Unknown and connected slots always pass,
    // so a connected pad never waits. A known-empty slot passes once its retry time is due and no other
    // empty slot was re-checked within kStaggerMs, so re-checks never bunch up in one frame.
    bool ShouldCall(unsigned slot, uint64_t nowMs) {
        if (slot >= kSlots) return true;
        uint64_t retry = retryAt_[slot].load(std::memory_order_relaxed);
        if (retry == 0 || nowMs < retry) return retry == 0;
        uint64_t next = nextRecheck_.load(std::memory_order_relaxed);
        if (nowMs < next) return false;
        // Only one caller wins the re-check token; a racing caller just answers from the cache this time.
        return nextRecheck_.compare_exchange_strong(next, nowMs + kStaggerMs, std::memory_order_relaxed);
    }

    // Records the real call's outcome. Returns true if the slot was not already known empty and now is.
    bool Record(unsigned slot, bool notConnected, uint64_t nowMs) {
        if (slot >= kSlots) return false;
        if (!notConnected) {
            retryAt_[slot].store(0, std::memory_order_relaxed);
            return false;
        }
        return retryAt_[slot].exchange(nowMs + kRetryMs, std::memory_order_relaxed) == 0;
    }

    bool Empty(unsigned slot) const {
        return slot < kSlots && retryAt_[slot].load(std::memory_order_relaxed) != 0;
    }

    // A device was plugged in or removed: make empty slots due now. They stay staggered, so a system that
    // reports device changes constantly still gets at most one empty-slot call per kStaggerMs.
    void DevicesChanged() {
        for (auto& r : retryAt_) {
            uint64_t v = r.load(std::memory_order_relaxed);
            if (v != 0) r.compare_exchange_strong(v, 1, std::memory_order_relaxed);
        }
        nextRecheck_.store(0, std::memory_order_relaxed);
    }

private:
    std::atomic<uint64_t> retryAt_[kSlots] = {};  // 0 = connected or not asked yet; else when to ask again
    std::atomic<uint64_t> nextRecheck_{0};
};
}  // namespace input
