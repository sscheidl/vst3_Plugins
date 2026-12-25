#include "rack.h"

#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <vector>

namespace {

using namespace eurorack_pilot;

void Check(bool ok, const char* message) {
    if(!ok) {
        std::cerr << message << '\n';
        std::exit(1);
    }
}

std::vector<float> Render(double rate, int block, float mix, float depth, bool gen, float gain = 0.7f) {
    Rack rack;
    Check(rack.Prepare(), "Engine initialization failed");
    auto defaults = Defaults();
    defaults[FxMix] = mix;
    defaults[ModDepth] = depth;
    defaults[Generate] = gen ? 1.0f : 0.0f;
    defaults[Output] = gain;
    rack.Reset(defaults);

    elements_synth::StreamAdapter stream(rack);
    Check(stream.Prepare(rate), "Stream initialization failed");
    constexpr int first_id = std::numeric_limits<int>::max();
    const std::array schedule{
        std::pair{61, events::NoteEvent(0, 60, 110, first_id)},
        std::pair{480, events::NoteEvent(0, 64, 86, 33)},
        std::pair{960, events::NoteEvent(0, 60, 0, first_id)},
        std::pair{14000, events::Parameter(Timbre, 0.3f)},
        std::pair{16000, events::NoteEvent(0, 64, 0, 33)}
    };
    std::vector<float> left(24000), right(left.size());
    std::size_t next = 0;
    for(int position = 0; position < static_cast<int>(left.size());) {
        const int frames = std::min(block, static_cast<int>(left.size()) - position);
        while(next < schedule.size() && schedule[next].first < position + frames) {
            Check(stream.AddEvent(schedule[next].first - position, schedule[next].second),
                  "Event enqueue failed");
            ++next;
        }
        stream.Process(left.data() + position, right.data() + position, frames);
        position += frames;
    }
    Check(std::ranges::all_of(left, [](float value) { return std::isfinite(value); }),
          "Render contained a non-finite value");
    return left;
}

} // namespace

int main() {
    for(double rate : {48000.0, 44100.0}) {
        const auto dry = Render(rate, 127, 0.0f, 0.0f, false);
        Check(std::ranges::any_of(dry, [](float value) { return std::abs(value) > 1e-4f; }),
              "The engine did not make audible sound");
        Check(dry == Render(rate, 23, 0.0f, 0.0f, false), "Dry render depends on block length");
        Check(dry != Render(rate, 127, 0.8f, 0.0f, false), "FX mix did not change the render");
        const auto modulated = Render(rate, 127, 0.0f, 0.7f, false);
        Check((dry != modulated) == profile::modulation, "Modulation did not follow the profile");
        const auto generated = Render(rate, 127, 0.0f, 0.0f, true);
        Check((dry != generated) == profile::generator, "GEN did not follow the profile");
        Check(generated == Render(rate, 29, 0.0f, 0.0f, true), "GEN render depends on block length");
        const auto muted = Render(rate, 127, 0.8f, 0.7f, false, 0.0f);
        Check(std::ranges::all_of(muted, [](float value) { return value == 0.0f; }),
              "Output gain did not mute the full rack");
    }
}
