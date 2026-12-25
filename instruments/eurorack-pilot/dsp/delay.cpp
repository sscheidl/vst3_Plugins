#include "modules.h"

#include <cmath>

namespace eurorack_pilot {
namespace {

class StereoDelay final : public Effect {
public:
    void Reset() override {
        left_.fill(0.0f);
        right_.fill(0.0f);
        pos_ = 0;
    }
    void Render(AudioBlock left, AudioBlock right, float mix,
                std::span<const float, kFxSlots> parameters) override {
        const float feedback = 0.8f * parameters[0];
        for(int i = 0; i < kQuantum; ++i) {
            const float echo_left = left_[pos_];
            const float echo_right = right_[pos_];
            left_[pos_] = left[i] + feedback * echo_right;
            right_[pos_] = right[i] + feedback * echo_left;
            left[i] = std::lerp(left[i], echo_left, mix);
            right[i] = std::lerp(right[i], echo_right, mix);
            pos_ = (pos_ + 1) % left_.size();
        }
    }
private:
    std::array<float, 12000> left_{}, right_{};
    std::size_t pos_ = 0;
};

} // namespace

std::unique_ptr<Effect> MakeEffect() { return std::make_unique<StereoDelay>(); }

const std::array<Parameter, kFxSlots>& EffectParameters() {
    static constexpr std::array<Parameter, kFxSlots> controls{{{"Feedback", 0.4375f}}};
    return controls;
}

} // namespace eurorack_pilot
