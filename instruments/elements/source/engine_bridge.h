// Connects the instrument engine (layer 2) to the streaming adapter (layer
// 3): the adapter's events become engine calls. Free of VST3 types, so the
// tests can use the same connection the plug-in uses.
#pragma once

#include "engine.h"
#include "parameters.h"
#include "stream_adapter.h"

namespace elements_synth {

// The number of voices travels as a control event of its own kind, after the
// engine's controls: it changes with its quantum like every control.
constexpr unsigned kPolyphonyControl = kControlCount;

class EngineBridge final : public QuantumEngine {
  public:
    explicit EngineBridge(Engine& engine) : engine_(engine) {}

    void HandleEvent(const EngineEvent& event) override {
        switch(event.type) {
            case EngineEvent::kNoteOn:
                engine_.NoteOn(event.index, event.data, NoteKey{event.id, event.channel});
                break;
            case EngineEvent::kNoteOff:
                engine_.NoteOff(event.index, NoteKey{event.id, event.channel});
                break;
            case EngineEvent::kAllNotesOff: engine_.AllNotesOff(); break;
            case EngineEvent::kControl:
                if(event.index < kControlCount)
                    engine_.SetControl(static_cast<Control>(event.index), event.value);
                else if(event.index == kPolyphonyControl)
                    engine_.SetPolyphony(static_cast<int>(event.value + 0.5f));
                break;
            case EngineEvent::kPitchBend: engine_.SetPitchBend(event.value); break;
        }
    }

    void Render(float* left, float* right) override { engine_.Render(left, right); }

  private:
    Engine& engine_;
};

static_assert(kPolyphonyControl < StreamAdapter::kControlKinds);
static_assert(kPolyphonyVoices[kPolyphonyChoices - 1] == Engine::kMaxVoices);
static_assert(StreamAdapter::kQuantum <= Engine::kMaxQuantum);
static_assert(EngineEvent{}.id == NoteKey::kNoId); // an event without a number says so

// A note travels with its key (see NoteKey): which note of that pitch it is.
inline EngineEvent NoteOnEvent(unsigned note, unsigned velocity, NoteKey key = {}) {
    EngineEvent event;
    event.type = EngineEvent::kNoteOn;
    event.index = static_cast<std::uint8_t>(note);
    event.data = static_cast<std::uint8_t>(velocity);
    event.channel = key.channel;
    event.id = key.id;
    return event;
}

inline EngineEvent NoteOffEvent(unsigned note, NoteKey key = {}) {
    EngineEvent event;
    event.type = EngineEvent::kNoteOff;
    event.index = static_cast<std::uint8_t>(note);
    event.channel = key.channel;
    event.id = key.id;
    return event;
}

inline EngineEvent ControlEvent(Control control, float value) {
    EngineEvent event;
    event.type = EngineEvent::kControl;
    event.index = static_cast<std::uint8_t>(control);
    event.value = value;
    return event;
}

inline EngineEvent PolyphonyEvent(int voices) {
    EngineEvent event;
    event.type = EngineEvent::kControl;
    event.index = static_cast<std::uint8_t>(kPolyphonyControl);
    event.value = static_cast<float>(voices);
    return event;
}

inline EngineEvent BendEvent(float semitones) {
    EngineEvent event;
    event.type = EngineEvent::kPitchBend;
    event.value = semitones;
    return event;
}

} // namespace elements_synth
