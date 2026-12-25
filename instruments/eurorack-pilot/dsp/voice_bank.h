#pragma once

#include "modules.h"

#include <cstdint>

namespace eurorack_pilot {

// Note identity is assigned by the sender. Hardware MIDI, screen keys,
// and generated notes can therefore release their own voices independently.
template <std::size_t NumVoices>
class VoiceBank {
public:
    bool Prepare() {
        for(auto& slot : slots_) {
            slot.voice = MakeVoice();
            if(!slot.voice || !slot.voice->Prepare())
                return false;
        }
        return true;
    }

    void Reset() {
        for(auto& slot : slots_) {
            slot.voice->Reset();
            slot.key = kFree;
            slot.age = 0;
            slot.rendering = false;
        }
        next_age_ = 0;
    }

    void Strike(Note note) {
        auto matching = std::find_if(slots_.begin(), slots_.end(),
                                     [note](const Slot& slot) { return slot.key == note.key; });
        auto& slot = matching != slots_.end() ? *matching : *std::min_element(
            slots_.begin(), slots_.end(), [](const Slot& a, const Slot& b) {
                if((a.key == kFree) != (b.key == kFree))
                    return a.key == kFree;
                return a.age < b.age;
            });
        if(slot.rendering && slot.key != note.key)
            slot.voice->Reset();
        slot.voice->Strike(note.pitch, note.velocity);
        slot.key = note.key;
        slot.age = ++next_age_;
        slot.rendering = true;
    }

    void Release(std::uint32_t key) {
        for(auto& slot : slots_) {
            if(slot.key == key) {
                slot.voice->Release();
                slot.key = kFree;
                return;
            }
        }
    }

    void Render(const Tone& tone, AudioBlock left, AudioBlock right) {
        std::fill(left.begin(), left.end(), 0.0f);
        std::fill(right.begin(), right.end(), 0.0f);
        // Raw voice sum. Output gain and clipping are separate rack stages.
        std::array<float, kQuantum> voice_left{}, voice_right{};
        for(auto& slot : slots_) {
            if(!slot.rendering)
                continue;
            slot.voice->Render(tone, voice_left, voice_right);
            for(int i = 0; i < kQuantum; ++i) {
                left[i] += voice_left[i];
                right[i] += voice_right[i];
            }
        }
    }

private:
    static constexpr std::uint32_t kFree = UINT32_MAX;
    struct Slot {
        std::unique_ptr<Voice> voice;
        std::uint32_t key = kFree;
        std::uint64_t age = 0;
        bool rendering = false;
    };

    std::array<Slot, NumVoices> slots_{};
    std::uint64_t next_age_ = 0;
};

} // namespace eurorack_pilot
