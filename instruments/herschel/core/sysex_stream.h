#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <span>
#include <vector>

namespace taureon::herschel {

using Bytes = std::vector<std::uint8_t>;
using ByteView = std::span<const std::uint8_t>;

// Cuts a MIDI byte stream into complete SysEx messages (F0 … F7).
//
// Real-time bytes (F8–FF) may appear anywhere and are skipped; the UB-Xa D sends
// MIDI clock over USB by default. Any other status byte ends an unfinished message.
// A message never grows beyond kMaxMessage, whatever the device sends.
class SysexStream {
  public:
    static constexpr std::size_t kMaxMessage = 64 * 1024;

    struct Counters {
        std::uint64_t messages = 0;
        std::uint64_t truncated = 0; // a new status byte or Reset() came before F7
        std::uint64_t oversized = 0; // longer than kMaxMessage, thrown away
    };

    using Sink = std::function<void(ByteView message)>;

    void Feed(ByteView bytes, const Sink& sink);
    // Gives up on an unfinished message, for example after a reception error.
    void Reset();

    bool InMessage() const { return state_ != State::kIdle; }
    const Counters& counters() const { return counters_; }

  private:
    enum class State { kIdle, kCollecting, kDiscarding };

    State state_ = State::kIdle;
    Bytes message_;
    Counters counters_;
};

} // namespace taureon::herschel
