#include "modules.h"

#include <cmath>

namespace eurorack_pilot {
namespace {

class LowPass final : public Effect {
public:
    void Reset() override { left_ = right_ = 0.0f; }
    void Render(AudioBlock left, AudioBlock right, float mix,
                std::span<const float, kFxSlots> parameters) override {
        const float coefficient = 0.01f + 0.7f * parameters[0] * parameters[0];
        for(int i = 0; i < kQuantum; ++i) {
            left_ += coefficient * (left[i] - left_);
            right_ += coefficient * (right[i] - right_);
            left[i] = std::lerp(left[i], left_, mix);
            right[i] = std::lerp(right[i], right_, mix);
        }
    }
private:
    float left_ = 0.0f, right_ = 0.0f;
};

} // namespace

std::unique_ptr<Effect> MakeEffect() { return std::make_unique<LowPass>(); }

const std::array<Parameter, kFxSlots>& EffectParameters() {
    static constexpr std::array<Parameter, kFxSlots> controls{{{"Cutoff", 0.43f}}};
    return controls;
}

} // namespace eurorack_pilot
