#pragma once

#include "modules.h"
#include "profile.h"
#include "stream_adapter.h"

#include PILOT_POLY_HEADER
#include PILOT_MOD_HEADER
#include PILOT_GEN_HEADER

namespace eurorack_pilot {

namespace events {
inline constexpr int kBend = Count;
inline constexpr int kTempo = Count + 1;
inline constexpr int kScreenChannel = 16;
using elements_synth::EngineEvent;

inline EngineEvent NoteEvent(int channel, int pitch, int velocity, int note_id = -1) {
    const auto type = velocity > 0 ? EngineEvent::kNoteOn : EngineEvent::kNoteOff;
    // Reserve the low keys for channel/pitch fallback and the screen. The key
    // travels in the event's own field for a note's number.
    const auto key = note_id >= 0 ? 4096u + static_cast<std::uint32_t>(note_id)
                                  : static_cast<std::uint32_t>(channel * 128 + pitch);
    EngineEvent event;
    event.type = type;
    event.index = static_cast<std::uint8_t>(pitch);
    event.data = static_cast<std::uint8_t>(velocity);
    event.channel = static_cast<std::uint8_t>(channel);
    event.id = static_cast<std::int32_t>(key);
    return event;
}

inline EngineEvent Parameter(int index, float value) {
    EngineEvent event;
    event.type = EngineEvent::kControl;
    event.index = static_cast<std::uint8_t>(index);
    event.value = value;
    return event;
}
} // namespace events

// Composition point. Only this class knows all five rack modules.
class Rack final : public elements_synth::QuantumEngine {
public:
    static_assert(kRate == elements_synth::StreamAdapter::kInternalRate);
    static_assert(kQuantum == elements_synth::StreamAdapter::kQuantum);
    static_assert(events::kTempo < elements_synth::StreamAdapter::kControlKinds);

    bool Prepare() {
        effect_ = MakeEffect();
        return effect_ && voices_.Prepare();
    }

    void Reset(const std::array<float, Count>& values) {
        values_ = values;
        pitch_bend_ = 0.0f;
        tempo_ = 120.0;
        voices_.Reset();
        effect_->Reset();
        modulation_.Reset();
        generator_.Reset();
    }

    void HandleEvent(const events::EngineEvent& event) override {
        using events::EngineEvent;
        switch(event.type) {
        case EngineEvent::kControl:
            SetControl(event.index, event.value);
            break;
        case EngineEvent::kNoteOn: {
            const Note note{Key(event), event.index, event.data & 0x7f};
            if(GenerateNotes())
                generator_.Strike(note);
            else
                voices_.Strike(note);
            break;
        }
        case EngineEvent::kNoteOff:
            if(GenerateNotes())
                generator_.Release(Key(event));
            else
                voices_.Release(Key(event));
            break;
        case EngineEvent::kAllNotesOff:
            voices_.Reset();
            generator_.Reset();
            break;
        case EngineEvent::kPitchBend:
            pitch_bend_ = event.value;
            break;
        }
    }

    void Render(float* left, float* right) override {
        if(GenerateNotes()) {
            generator_.Tick(tempo_, [this](Note note) { voices_.Strike(note); },
                            [this](std::uint32_t key) { voices_.Release(key); });
        }
        const float base = values_[Timbre];
        const float timbre = profile::modulation ? modulation_.Tick(base, values_[ModDepth]) : base;
        const float semitones = 24.0f * (values_[Tune] - 0.5f) + pitch_bend_;
        const Tone tone{semitones, timbre, values_[Decay],
                        std::span<const float, kEngineSlots>(values_.data() + kEngineFirst, kEngineSlots)};
        AudioBlock left_block(left, kQuantum), right_block(right, kQuantum);
        voices_.Render(tone, left_block, right_block);
        effect_->Render(left_block, right_block, values_[FxMix],
                        std::span<const float, kFxSlots>(values_.data() + kFxFirst, kFxSlots));
        for(int i = 0; i < kQuantum; ++i) {
            left[i] *= values_[Output];
            right[i] *= values_[Output];
        }
    }

private:
    bool GenerateNotes() const { return profile::generator && values_[Generate] >= 0.5f; }

    static std::uint32_t Key(const events::EngineEvent& event) {
        return static_cast<std::uint32_t>(event.id);
    }

    void SetControl(int index, float value) {
        if(index == events::kBend) {
            pitch_bend_ = 4.0f * (value - 0.5f);
        } else if(index == events::kTempo) {
            tempo_ = value;
        } else if(index < Count) {
            const bool was_generating = GenerateNotes();
            values_[index] = value;
            if(was_generating != GenerateNotes()) {
                voices_.Reset();
                generator_.Reset();
            }
        }
    }

    VoiceBank<profile::voices> voices_;
    std::unique_ptr<Effect> effect_;
    Modulator modulation_;
    Generator generator_;
    Values values_ = Defaults();
    float pitch_bend_ = 0;
    double tempo_ = 120.0;
};

} // namespace eurorack_pilot
