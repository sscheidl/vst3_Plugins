#pragma once

#include "modules.h"
#include "latest_value.h"

#include "base/source/fstreamer.h"

#include <atomic>
#include <bit>
#include <cstdint>
#include <cmath>
#include <mutex>

namespace eurorack_pilot {

inline bool ReadValues(Steinberg::IBStream* input, Values& values) {
    if(!input)
        return false;
    Steinberg::IBStreamer stream(input, kLittleEndian);
    Steinberg::int32 version = 0;
    if(!stream.readInt32(version) || version != 1)
        return false;
    Values read{};
    for(float& value : read) {
        if(!stream.readFloat(value) || !std::isfinite(value) || value < 0.0f || value > 1.0f)
            return false;
    }
    read[Generate] = read[Generate] >= 0.5f ? 1.0f : 0.0f;
    values = read;
    return true;
}

inline bool WriteValues(Steinberg::IBStream* output, const Values& values) {
    if(!output)
        return false;
    Steinberg::IBStreamer stream(output, kLittleEndian);
    if(!stream.writeInt32(1))
        return false;
    for(float value : values) {
        if(!stream.writeFloat(value))
            return false;
    }
    return true;
}

// A loaded patch is published as one snapshot. Automation that was already
// in flight belongs to the old generation, even if it writes after the load.
class ParameterState {
public:
    static_assert(std::atomic<std::uint64_t>::is_always_lock_free);

    void Load(const Values& values) {
        const std::lock_guard lock(mutex_);
        base_ = values;
        pending_.Publish({values, ++generation_});
    }

    Values Current() const {
        const std::lock_guard lock(mutex_);
        auto values = base_;
        for(std::size_t i = 0; i < values.size(); ++i) {
            const auto entry = live_[i].load(std::memory_order_relaxed);
            if((entry >> 32) == generation_)
                values[i] = std::bit_cast<float>(static_cast<std::uint32_t>(entry));
        }
        return values;
    }

    bool Take(Values& values) {
        Loaded next;
        if(!pending_.Take(next))
            return false;
        adopted_ = next.generation;
        values = next.values;
        return true;
    }

    void Automate(int index, float value) {
        const auto entry = (static_cast<std::uint64_t>(adopted_) << 32)
                           | std::bit_cast<std::uint32_t>(value);
        live_[index].store(entry, std::memory_order_relaxed);
    }

private:
    struct Loaded {
        Values values{};
        std::uint32_t generation = 0;
    };

    mutable std::mutex mutex_;
    Values base_ = Defaults();
    std::uint32_t generation_ = 1;
    elements_synth::LatestValue<Loaded> pending_;
    std::array<std::atomic<std::uint64_t>, Count> live_{};
    std::uint32_t adopted_ = 1;
};

} // namespace eurorack_pilot
