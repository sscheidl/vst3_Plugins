#pragma once

#include "modules.h"

#include <cmath>
#include <numbers>

namespace eurorack_pilot {

class Modulator {
public:
    void Reset() { phase_ = 0.0; }
    float Tick(float base, float depth) {
        const auto wave = static_cast<float>(std::sin(phase_ * 2.0 * std::numbers::pi));
        phase_ += 2.0 * kQuantum / kRate;
        if(phase_ >= 1.0)
            phase_ -= 1.0;
        return std::clamp(base + 0.5f * depth * wave, 0.0f, 1.0f);
    }
private:
    double phase_ = 0.0;
};

} // namespace eurorack_pilot
