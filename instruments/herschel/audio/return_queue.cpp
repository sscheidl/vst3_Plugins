#include "return_queue.h"

#include <algorithm>
#include <cmath>

namespace taureon::herschel {

namespace {
constexpr std::uint32_t kMask = ReturnQueue::kCapacity - 1;
constexpr double kCapturePeriod = 0.010; // seconds, what Windows uses in shared mode
} // namespace

std::uint32_t ReturnQueue::TargetFill(double sample_rate, std::uint32_t max_block) {
    const double periods = 2.0 * std::ceil(std::max(sample_rate, 0.0) * kCapturePeriod);
    const double fill = std::min(periods + max_block, double{kCapacity / 4});
    return static_cast<std::uint32_t>(fill);
}

void ReturnQueue::Restart(std::uint32_t target_fill) {
    target_.store(target_fill, std::memory_order_relaxed);
    underruns_ = 0;
    skips_ = 0;
    dropped_ = 0;
    generation_.fetch_add(1, std::memory_order_release);
}

void ReturnQueue::Push(const float* frames, std::uint32_t count) {
    const std::uint32_t head = head_.load(std::memory_order_relaxed);
    const std::uint32_t room = kCapacity - (head - tail_.load(std::memory_order_acquire));
    const std::uint32_t taken = std::min(count, room);
    for(std::uint32_t i = 0; i < taken; ++i) {
        const std::size_t at = 2 * std::size_t{(head + i) & kMask};
        frames_[at] = frames[2 * std::size_t{i}];
        frames_[at + 1] = frames[2 * std::size_t{i} + 1];
    }
    head_.store(head + taken, std::memory_order_release);
    if(taken < count)
        dropped_.fetch_add(count - taken, std::memory_order_relaxed);
}

bool ReturnQueue::Read(float* left, float* right, std::uint32_t count) {
    const std::uint32_t generation = generation_.load(std::memory_order_acquire);
    const std::uint32_t head = head_.load(std::memory_order_acquire);
    std::uint32_t tail = tail_.load(std::memory_order_relaxed);
    if(generation != seen_generation_) {
        seen_generation_ = generation;
        playing_ = false;
        tail = head;
    }
    const std::uint32_t target = std::max(target_.load(std::memory_order_relaxed), count);
    std::uint32_t fill = head - tail;

    if(fill > 2 * target || (!playing_ && fill >= target)) {
        if(playing_)
            skips_.fetch_add(1, std::memory_order_relaxed);
        tail = head - target;
        fill = target;
        playing_ = true;
        fade_in_ = 0;
    }
    if(!playing_) {
        tail_.store(tail, std::memory_order_release);
        std::fill_n(left, count, 0.0f);
        std::fill_n(right, count, 0.0f);
        return false;
    }

    const std::uint32_t available = std::min(fill, count);
    float peak = 0.0f;
    for(std::uint32_t i = 0; i < available; ++i) {
        float gain = 1.0f;
        if(fade_in_ < kFade)
            gain = static_cast<float>(fade_in_++) / kFade;
        if(available < count) // the end is in sight
            gain *= std::min(1.0f, static_cast<float>(available - i) / kFade);
        const std::size_t at = 2 * std::size_t{(tail + i) & kMask};
        left[i] = gain * frames_[at];
        right[i] = gain * frames_[at + 1];
        peak = std::max({peak, std::abs(left[i]), std::abs(right[i])});
    }
    if(available < count) {
        std::fill(left + available, left + count, 0.0f);
        std::fill(right + available, right + count, 0.0f);
        underruns_.fetch_add(1, std::memory_order_relaxed);
        playing_ = false;
    }
    tail_.store(tail + available, std::memory_order_release);
    if(peak > peak_.load(std::memory_order_relaxed))
        peak_.store(peak, std::memory_order_relaxed);
    return peak > 0.0f;
}

ReturnQueue::Counters ReturnQueue::counters() const {
    return {underruns_.load(), skips_.load(), dropped_.load()};
}

float ReturnQueue::TakePeak() {
    return peak_.exchange(0.0f);
}

} // namespace taureon::herschel
