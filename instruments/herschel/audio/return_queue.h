#pragma once

#include <atomic>
#include <cstdint>
#include <vector>

namespace taureon::herschel {

// Stereo frames on their way from the capture thread (Push) to the host's audio thread
// (Read). One producer, one consumer, no locks, no allocation after construction.
//
// Two devices never run at exactly the same speed. If the queue runs empty or too full,
// the consumer falls silent or skips, counts it, and starts again at the target fill.
// There is no resampling.
class ReturnQueue {
  public:
    static constexpr std::uint32_t kCapacity = 1u << 16; // frames

    struct Counters {
        std::uint64_t underruns = 0; // ran empty while playing
        std::uint64_t skips = 0;     // too full, oldest frames thrown away
        std::uint64_t dropped = 0;   // frames that found no room
    };

    ReturnQueue() : frames_(2 * std::size_t{kCapacity}) {}

    // The number of frames that wait before playback starts, which is the delay this
    // queue adds. Leaves room for one host block and two capture periods.
    static std::uint32_t TargetFill(double sample_rate, std::uint32_t max_block);

    // Any thread, but only while no producer runs: forget everything queued so far.
    void Restart(std::uint32_t target_fill);

    // Capture thread. Interleaved stereo.
    void Push(const float* frames, std::uint32_t count);

    // Audio thread. Always writes `count` frames; returns false if all are silent.
    bool Read(float* left, float* right, std::uint32_t count);

    Counters counters() const;
    float TakePeak(); // highest level read since the last call

  private:
    static constexpr std::uint32_t kFade = 64;

    std::vector<float> frames_;
    std::atomic<std::uint32_t> head_{0};
    std::atomic<std::uint32_t> tail_{0};
    std::atomic<std::uint32_t> target_{0};
    std::atomic<std::uint32_t> generation_{0};
    std::atomic<std::uint64_t> underruns_{0};
    std::atomic<std::uint64_t> skips_{0};
    std::atomic<std::uint64_t> dropped_{0};
    std::atomic<float> peak_{0.0f};

    // Audio thread only.
    std::uint32_t seen_generation_ = 0;
    std::uint32_t fade_in_ = 0; // frames of the fade already played
    bool playing_ = false;
};

} // namespace taureon::herschel
