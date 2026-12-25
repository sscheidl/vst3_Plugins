#include "modules.h"

#include <cmath>
#include <numbers>

namespace eurorack_pilot {
namespace {

// A simple virtual-analog reference voice. The band-limited saw blends with
// a sine as Timbre turns up. Decay sets the release time.
double PolyBlep(double phase, double step) {
    if(phase < step) {
        const double t = phase / step;
        return 2.0 * t - t * t - 1.0;
    }
    if(phase > 1.0 - step) {
        const double t = (phase - 1.0) / step;
        return t * t + 2.0 * t + 1.0;
    }
    return 0.0;
}

class VaVoice final : public Voice {
public:
    bool Prepare() override { return true; }
    void Reset() override { phase_ = envelope_ = target_ = 0.0; }
    void Strike(int pitch, int velocity) override {
        pitch_ = pitch;
        target_ = static_cast<double>(velocity) / 127.0;
    }
    void Release() override { target_ = 0.0; }

    void Render(const Tone& tone, AudioBlock left, AudioBlock right) override {
        const double note = static_cast<double>(pitch_) + tone.semitones;
        const double step = std::min(0.45, 440.0 * std::exp2((note - 69.0) / 12.0) / kRate);
        const double release = 0.025 + 1.5 * tone.decay;
        const double attack = 0.003 + 0.3 * tone.parameters[0];
        const double ramp = 1.0 - std::exp(-1.0 / (kRate * (target_ > 0.0 ? attack : release)));
        for(int i = 0; i < kQuantum; ++i) {
            envelope_ += (target_ - envelope_) * ramp;
            if(target_ == 0.0 && envelope_ < 1e-6)
                envelope_ = 0.0;
            const double saw = 2.0 * phase_ - 1.0 - PolyBlep(phase_, step);
            const double sine = std::sin(phase_ * 2.0 * std::numbers::pi);
            const auto sample = static_cast<float>(std::lerp(sine, saw, tone.timbre) * envelope_ * 0.2);
            left[i] = right[i] = sample;
            phase_ += step;
            if(phase_ >= 1.0)
                phase_ -= 1.0;
        }
    }
private:
    int pitch_ = 69;
    double phase_ = 0.0;
    double envelope_ = 0.0;
    double target_ = 0.0;
};

} // namespace

std::unique_ptr<Voice> MakeVoice() { return std::make_unique<VaVoice>(); }

const std::array<Parameter, kEngineSlots>& EngineParameters() {
    static constexpr std::array<Parameter, kEngineSlots> controls{{{"Attack", 0}}};
    return controls;
}

} // namespace eurorack_pilot
