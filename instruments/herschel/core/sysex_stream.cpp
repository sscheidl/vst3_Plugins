#include "sysex_stream.h"

namespace taureon::herschel {

void SysexStream::Reset() {
    if(state_ == State::kCollecting)
        ++counters_.truncated;
    state_ = State::kIdle;
    message_.clear();
}

void SysexStream::Feed(ByteView bytes, const Sink& sink) {
    for(const std::uint8_t byte : bytes) {
        if(byte >= 0xF8)
            continue;
        if(byte == 0xF0) {
            Reset();
            state_ = State::kCollecting;
            message_.push_back(byte);
            continue;
        }
        if(byte == 0xF7) {
            if(state_ == State::kCollecting) {
                message_.push_back(byte);
                state_ = State::kIdle;
                ++counters_.messages;
                // Moved out first: the sink may call Reset().
                const Bytes complete = std::move(message_);
                message_ = {};
                if(sink)
                    sink(complete);
            }
            state_ = State::kIdle;
            continue;
        }
        if(byte >= 0x80) {
            Reset();
            continue;
        }
        if(state_ != State::kCollecting)
            continue;
        if(message_.size() >= kMaxMessage - 1) { // one byte stays reserved for F7
            ++counters_.oversized;
            message_ = {};
            state_ = State::kDiscarding;
            continue;
        }
        message_.push_back(byte);
    }
}

} // namespace taureon::herschel
