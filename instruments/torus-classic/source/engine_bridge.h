// Connects the dry engine (layer 2) to the streaming adapter (layer 3): the
// adapter's events become engine calls. Free of VST3 types, so the tests can
// use the same connection the plug-in uses.
//
// One thing is decided here rather than in the engine: Tune sounds in whole
// semitones unless free tuning is on. Both arrive as events and are combined
// when their quantum comes, so the result does not depend on the order in
// which a host block delivered them. The semitone itself is not rounded
// here: a Tune event (TuneEvent) carries the step TuneStep() found in the
// host's double value, beside the value for free tuning.
//
// Since 0.4.0 the modulation (modulation.h) sits here, between the two. Its
// settings, the player's wheel and aftertouch, the gate of the held keys and
// the host's song time arrive as control events like everything else, so
// they act on their quantum. Each quantum the modulation moves on by one
// tick; then every knob whose input is active gets its value plus the
// input's amount as the engine's target. A knob whose input is not active is
// not touched at all: without modulation the engine receives exactly the
// calls it received before, and the output is the same sample for sample.
#pragma once

#include "dry_engine.h"
#include "modulation.h"
#include "parameters.h"
#include "stream_adapter.h"

#include <array>
#include <cmath>

namespace torus_classic {

// The control indices among the adapter's control events, after the engine's
// own controls: the free-tuning switch, the number of voices, then the
// modulation: its settings (one index each, in the order of ModSetting), what
// the player does, and the song time. Controls of one quantum are handled in
// the order of their indices: the tempo and the position before the switch
// that starts the song.
constexpr unsigned kTuneFreeControl = kControlCount;
constexpr unsigned kPolyphonyControl = kControlCount + 1;
constexpr unsigned kModSettingControl = kControlCount + 2;
constexpr unsigned kModWheelControl = kModSettingControl + kModParamCount;
constexpr unsigned kModAftertouchControl = kModWheelControl + 1;
constexpr unsigned kModGateControl = kModWheelControl + 2;
constexpr unsigned kModTempoControl = kModWheelControl + 3;
constexpr unsigned kModPositionControl = kModWheelControl + 4;
constexpr unsigned kModPlayingControl = kModWheelControl + 5;
constexpr unsigned kBridgeControlCount = kModWheelControl + 6;

// A song position travels as a whole number of 64 quarter notes in
// EngineEvent::data and the rest in its value, which keeps a float exact
// enough anywhere in a song.
constexpr double kPositionUnit = 64.0;
constexpr int kPositionOffset = 32768;

class EngineBridge final : public QuantumEngine {
  public:
    explicit EngineBridge(DryEngine& engine) : engine_(engine) {
        modulation_.Prepare(DryEngine::kSampleRate / DryEngine::kQuantum);
    }

    void HandleEvent(const EngineEvent& event) override {
        switch(event.type) {
            case EngineEvent::kNoteOn:
                // The strike also restarts the envelope and sets the velocity source.
                if(engine_.NoteOn(event.index, event.data))
                    modulation_.NoteOn(event.data);
                break;
            case EngineEvent::kControl:
                if(event.index == static_cast<unsigned>(Control::Tune)) {
                    tune_ = event.value;
                    tune_step_ = static_cast<int>(event.data) - kTuneStepOffset;
                    engine_.SetControl(Control::Tune, SoundingTune());
                } else if(event.index == kTuneFreeControl) {
                    tune_free_ = event.value >= 0.5f;
                    engine_.SetControl(Control::Tune, SoundingTune());
                } else if(event.index == kPolyphonyControl) {
                    engine_.SetPolyphony(event.data);
                } else if(event.index < kControlCount) {
                    const auto control = static_cast<Control>(event.index);
                    engine_.SetControl(control, event.value);
                    // The value the modulation moves, should this knob be modulated.
                    for(int target = 0; target < kModTargetCount; ++target)
                        if(kTargetControl[target] == control && target != kModTargetTune)
                            base_[static_cast<std::size_t>(target)] = engine_.ControlTarget(control);
                } else if(event.index < kModWheelControl) {
                    modulation_.Set(event.index - kModSettingControl, event.value, event.data);
                } else {
                    HandlePerformance(event);
                }
                break;
            case EngineEvent::kModel: engine_.SetModel(event.index); break;
            case EngineEvent::kPitchBend: engine_.SetPitchBend(event.data); break;
            case EngineEvent::kOutputFilter: break; // the adapter's own
        }
    }

    void Render(float* left, float* right) override {
        modulation_.Tick();
        if(modulation_.AnyActive() || any_applied_)
            ApplyModulation();
        engine_.Render(left, right);
    }

    // Tune and its switch at once, without a glide: for a start from a known state.
    void JumpTune(double tune, bool free) {
        tune_ = static_cast<float>(Clamp01(tune));
        tune_step_ = TuneStep(tune);
        tune_free_ = free;
        engine_.JumpControl(Control::Tune, SoundingTune());
    }

    // The modulation back at its start (see Modulation::Reset) and no knob
    // held away from its own value: for a start from a known state, before
    // the engine's controls are set.
    void ResetModulation() {
        modulation_.Reset();
        applied_ = {};
        any_applied_ = false;
    }
    // A setting of the modulation at once, by its normalized value; the
    // wheel and the aftertouch likewise.
    void JumpModSetting(unsigned setting, double normalized) {
        modulation_.Set(setting, normalized);
    }
    void JumpWheel(double value) { modulation_.SetWheel(static_cast<float>(value)); }
    void JumpAftertouch(double value) { modulation_.SetAftertouch(static_cast<float>(value)); }

    // Whether a knob is being moved by its input right now, and the value it
    // then sounds at, in the parameter's own sense (0..1, Damping as the
    // parameter has it). For the window's display and for tests.
    bool Modulated(int target) const {
        return target >= 0 && target < kModTargetCount && applied_[static_cast<std::size_t>(target)];
    }
    float ModulatedValue(int target) const {
        if(target < 0 || target >= kModTargetCount)
            return 0.0f;
        const float value = shown_[static_cast<std::size_t>(target)];
        return target == kModTargetDamping ? 1.0f - value : value;
    }
    const Modulation& Mod() const { return modulation_; }

    // How a Tune event carries its semitone step in EngineEvent::data.
    static constexpr int kTuneStepOffset = static_cast<int>(kTuneRange);

  private:
    static constexpr Control kTargetControl[kModTargetCount] = {
        Control::Tune, Control::Structure, Control::Brightness, Control::Damping,
        Control::Position};

    float SoundingTune() const {
        return static_cast<float>(tune_free_ ? Clamp01(tune_) : TuneNormalized(tune_step_));
    }

    // Tune with its input's amount: kModTuneRange semitones at 100 %. In
    // semitones unless free tuning is on: the sum is rounded, so that a
    // stepping source plays notes of the scale.
    float ModulatedTune(float amount) const {
        double semitones = (tune_free_ ? TuneSemitones(tune_) : static_cast<double>(tune_step_))
                           + kModTuneRange * static_cast<double>(amount);
        if(!tune_free_)
            semitones = std::round(semitones);
        return static_cast<float>(TuneNormalized(semitones));
    }

    void HandlePerformance(const EngineEvent& event) {
        switch(event.index) {
            case kModWheelControl: modulation_.SetWheel(event.value); break;
            case kModAftertouchControl: modulation_.SetAftertouch(event.value); break;
            case kModGateControl: modulation_.SetGate(event.value >= 0.5f); break;
            case kModTempoControl: modulation_.SetTempo(static_cast<double>(event.value)); break;
            case kModPositionControl:
                modulation_.SetSongPosition((static_cast<int>(event.data) - kPositionOffset)
                                                * kPositionUnit
                                            + static_cast<double>(event.value));
                break;
            case kModPlayingControl: modulation_.SetPlaying(event.value >= 0.5f); break;
            default: break;
        }
    }

    // The engine's targets for the knobs that are being modulated, and once
    // more, with the plain value, for those that just stopped being.
    void ApplyModulation() {
        any_applied_ = false;
        for(int target = 0; target < kModTargetCount; ++target) {
            const auto slot = static_cast<std::size_t>(target);
            const bool active = modulation_.Active(target);
            if(!active && !applied_[slot])
                continue;
            const Control control = kTargetControl[target];
            float value;
            if(target == kModTargetTune) {
                value = active ? ModulatedTune(modulation_.Amount(target)) : SoundingTune();
            } else {
                // Until now the engine's target was the knob's own value.
                if(!applied_[slot])
                    base_[slot] = engine_.ControlTarget(control);
                value = base_[slot];
                if(active) {
                    // A higher Damping damps more; the engine has it the other
                    // way round, so there the amount counts downwards.
                    const float amount = modulation_.Amount(target);
                    const float sum = target == kModTargetDamping ? value - amount : value + amount;
                    value = sum >= 0.0f ? (sum <= 1.0f ? sum : 1.0f) : 0.0f;
                }
            }
            engine_.SetControl(control, value);
            shown_[slot] = value;
            applied_[slot] = active;
            any_applied_ = any_applied_ || active;
        }
    }

    DryEngine& engine_;
    Modulation modulation_;
    // Per target: the knob's own value as the engine has it (not for Tune,
    // which has its own three fields below), what the engine got last, and
    // whether that differs from the knob's value because the input is active.
    std::array<float, kModTargetCount> base_{}, shown_{};
    std::array<bool, kModTargetCount> applied_{};
    bool any_applied_ = false;
    float tune_ = static_cast<float>(kDefaultTune); // for free tuning
    int tune_step_ = TuneStep(kDefaultTune);       // for tuning in semitones
    bool tune_free_ = false;
};

// Tune, from the host's normalized value: the value itself for free tuning,
// and the semitone step, rounded in double precision as the display does.
inline EngineEvent TuneEvent(double normalized) {
    EngineEvent event;
    event.type = EngineEvent::kControl;
    event.index = static_cast<std::uint8_t>(Control::Tune);
    event.value = static_cast<float>(Clamp01(normalized));
    event.data = static_cast<std::uint16_t>(TuneStep(normalized) + EngineBridge::kTuneStepOffset);
    return event;
}

static_assert(StreamAdapter::kQuantum == DryEngine::kQuantum);
static_assert(kBridgeControlCount <= StreamAdapter::kControlKinds);
static_assert(kBridgeControlCount <= 256); // EngineEvent::index is one byte

inline EngineEvent NoteEvent(unsigned note, unsigned velocity) {
    EngineEvent event;
    event.type = EngineEvent::kNoteOn;
    event.index = static_cast<std::uint8_t>(note);
    event.data = static_cast<std::uint16_t>(velocity);
    return event;
}

// A control by its engine value. Tune is passed on to TuneEvent, so that it
// carries its semitone like every other Tune event: without it the bridge
// would read the empty field as the lowest semitone.
inline EngineEvent ControlEvent(Control control, float value) {
    if(control == Control::Tune)
        return TuneEvent(static_cast<double>(value));
    EngineEvent event;
    event.type = EngineEvent::kControl;
    event.index = static_cast<std::uint8_t>(control);
    event.value = value;
    return event;
}

inline EngineEvent TuneFreeEvent(bool free) {
    EngineEvent event;
    event.type = EngineEvent::kControl;
    event.index = static_cast<std::uint8_t>(kTuneFreeControl);
    event.value = free ? 1.0f : 0.0f;
    return event;
}

// The number of voices; it changes with its quantum like every control.
inline EngineEvent PolyphonyEvent(unsigned voices) {
    EngineEvent event;
    event.type = EngineEvent::kControl;
    event.index = static_cast<std::uint8_t>(kPolyphonyControl);
    event.data = static_cast<std::uint16_t>(voices);
    return event;
}

// A setting of the modulation, from the host's normalized value. The step of
// a list or a switch and the note value of a rate are found here, in double
// precision, as the display finds them.
inline EngineEvent ModSettingEvent(unsigned setting, double normalized) {
    EngineEvent event;
    event.type = EngineEvent::kControl;
    event.index = static_cast<std::uint8_t>(kModSettingControl + setting);
    event.value = static_cast<float>(Clamp01(normalized));
    event.data = static_cast<std::uint16_t>(ModSettingStep(setting, normalized));
    return event;
}

// One of the modulation's other controls by its value: the wheel and the
// aftertouch (0..1), the gate of the held keys and the playing song (0 or
// 1), the tempo (beats per minute).
inline EngineEvent ModControlEvent(unsigned control, double value) {
    EngineEvent event;
    event.type = EngineEvent::kControl;
    event.index = static_cast<std::uint8_t>(control);
    event.value = static_cast<float>(value);
    return event;
}

// The song position in quarter notes, as the host counts it.
inline EngineEvent SongPositionEvent(double quarter_notes) {
    const double limit = (kPositionOffset - 1) * kPositionUnit;
    const double position = quarter_notes > -limit ? (quarter_notes < limit ? quarter_notes : limit)
                                                   : -limit; // NaN becomes the lower end
    const double whole = std::floor(position / kPositionUnit);
    EngineEvent event;
    event.type = EngineEvent::kControl;
    event.index = static_cast<std::uint8_t>(kModPositionControl);
    event.data = static_cast<std::uint16_t>(static_cast<int>(whole) + kPositionOffset);
    event.value = static_cast<float>(position - whole * kPositionUnit);
    return event;
}

inline EngineEvent ModelEvent(unsigned model) {
    EngineEvent event;
    event.type = EngineEvent::kModel;
    event.index = static_cast<std::uint8_t>(model);
    return event;
}

inline EngineEvent BendEvent(unsigned raw14) {
    EngineEvent event;
    event.type = EngineEvent::kPitchBend;
    event.data = static_cast<std::uint16_t>(raw14);
    return event;
}

inline EngineEvent FilterEvent(float value) {
    EngineEvent event;
    event.type = EngineEvent::kOutputFilter;
    event.value = value;
    return event;
}

} // namespace torus_classic
