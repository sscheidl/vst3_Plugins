#include "modules.h"

#include "engine.h"

namespace eurorack_pilot {
namespace {

using elements_synth::Control;

class ElementsVoice final : public Voice {
public:
    bool Prepare() override { return engine_.Prepare(kRate); }
    void Reset() override {
        engine_.Reset();
        // The template uses the dry part of SPACE's range. This preserves
        // Elements' stereo spread and leaves rack effects after the voice sum.
        engine_.JumpControl(Control::Space, 0.5f);
        engine_.JumpControl(Control::Volume, 0.7f);
        pitch_ = -1;
    }
    void Strike(int pitch, int velocity) override {
        if(pitch_ >= 0 && pitch_ != pitch)
            Release();
        pitch_ = pitch;
        engine_.NoteOn(pitch, velocity);
    }
    void Release() override {
        if(pitch_ >= 0)
            engine_.NoteOff(pitch_);
        pitch_ = -1;
    }
    void Render(const Tone& tone, AudioBlock left, AudioBlock right) override {
        engine_.SetControl(Control::Brightness, tone.timbre);
        engine_.SetControl(Control::Damping, tone.decay);
        engine_.SetControl(Control::BowLevel, tone.parameters[0]);
        engine_.SetControl(Control::BlowLevel, tone.parameters[1]);
        engine_.SetControl(Control::StrikeLevel, tone.parameters[2]);
        engine_.SetControl(Control::Geometry, tone.parameters[3]);
        engine_.SetControl(Control::Position, tone.parameters[4]);
        // The Elements bend itself accepts ±2 semitones. Combine coarse
        // pitch with the remainder so this rack can offer ±12.
        const auto whole = static_cast<int>(std::round(tone.semitones));
        engine_.SetControl(Control::Coarse, static_cast<float>(elements_synth::CoarseNormalized(whole)));
        engine_.SetPitchBend(tone.semitones - static_cast<float>(whole));
        engine_.Render(left.data(), right.data());
    }
private:
    elements_synth::Engine engine_;
    int pitch_ = -1;
};

} // namespace

std::unique_ptr<Voice> MakeVoice() { return std::make_unique<ElementsVoice>(); }

const std::array<Parameter, kEngineSlots>& EngineParameters() {
    static constexpr std::array<Parameter, kEngineSlots> controls{{
        {"Bow", 0}, {"Blow", 0}, {"Strike", 0.8f}, {"Geometry", 0.2f}, {"Position", 0.3f}
    }};
    return controls;
}

} // namespace eurorack_pilot
