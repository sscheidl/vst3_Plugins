#include "modulation.h"

namespace torus_classic {

namespace {

constexpr double kTwoPi = 6.283185307179586476925286766559;

// A phase 0..1 as the wave of the given shape, -1..+1. Every shape but the
// saw starts at 0 or at its top; the saw rises from -1 to +1.
float Wave(int shape, double phase) {
    switch(shape) {
        case 1: // triangle: up from 0, down through 0, up again
            return static_cast<float>(phase < 0.25 ? 4.0 * phase
                                                   : (phase < 0.75 ? 2.0 - 4.0 * phase
                                                                   : 4.0 * phase - 4.0));
        case 2: return phase < 0.5 ? 1.0f : -1.0f;
        case 3: return static_cast<float>(2.0 * phase - 1.0);
        default: return static_cast<float>(std::sin(kTwoPi * phase));
    }
}

// Where in its period something stands that has run for `beats` quarter notes.
double Fraction(double beats, double period) {
    const double cycles = beats / period;
    return cycles - std::floor(cycles);
}

} // namespace

void Modulation::Prepare(double ticks_per_second) {
    if(ticks_per_second > 0.0 && std::isfinite(ticks_per_second))
        tick_rate_ = ticks_per_second;
}

void Modulation::Reset(std::uint32_t seed) {
    seed_ = seed;
    lfo_ = {};
    env_ = {};
    stage_ = Stage::Rest;
    level_ = 0.0f;
    gate_ = struck_ = false;
    hold_rate_ = hold_smooth_ = 0.0f;
    hold_division_ = 0;
    hold_sync_ = false;
    hold_phase_ = 0.0;
    hold_step_ = hold_free_step_ = 0;
    hold_started_ = false;
    hold_target_ = hold_value_ = 0.0f;
    mix_product_ = false;
    mix_a_ = mix_b_ = Input{};
    target_ = {};
    any_active_ = false;
    value_ = {};
    tempo_ = kModDefaultTempo;
    beats_ = 0.0;
    playing_ = false;
    for(unsigned setting = 0; setting < kModSettingCount; ++setting)
        Set(setting, ModSettingDefault(setting));
}

void Modulation::Set(unsigned setting, float normalized, unsigned step) {
    if(setting >= kModSettingCount)
        return;
    const float value = Unit(normalized);
    const auto source = [step] {
        return static_cast<ModSource>(step < static_cast<unsigned>(kModSourceCount) ? step : 0u);
    };
    const auto division = [step] {
        return static_cast<int>(step < static_cast<unsigned>(kModDivisionCount) ? step : 0u);
    };
    const auto depth = [value] { return 2.0f * value - 1.0f; };
    if(setting >= kModFixedSettings) {
        Input& input = target_[(setting - kModFixedSettings) / 2].input;
        if((setting - kModFixedSettings) % 2 == 0)
            input.source = source();
        else
            input.depth = depth();
        return;
    }
    if(setting < kModEnvAttack) {
        Lfo& lfo = lfo_[setting / kModSettingsPerLfo];
        switch(setting % kModSettingsPerLfo) {
            case kModLfo1Shape: lfo.shape = step < static_cast<unsigned>(kLfoShapeCount) ? static_cast<int>(step) : 0; break;
            case kModLfo1Rate:
                lfo.rate = value;
                lfo.division = division();
                break;
            case kModLfo1Sync: lfo.sync = step != 0; break;
            case kModLfo1Retrigger: lfo.retrigger = step != 0; break;
            case kModLfo1RateSource: lfo.rate_input.source = source(); break;
            default: lfo.rate_input.depth = depth(); break;
        }
        return;
    }
    switch(setting) {
        case kModEnvAttack:
        case kModEnvDecay:
        case kModEnvSustain:
        case kModEnvRelease: env_[setting - kModEnvAttack] = value; break;
        case kModSampleHoldRate:
            hold_rate_ = value;
            hold_division_ = division();
            break;
        case kModSampleHoldSync: hold_sync_ = step != 0; break;
        case kModSampleHoldSmooth: hold_smooth_ = value; break;
        case kModMixMode: mix_product_ = step != 0; break;
        // The mixer cannot listen to itself.
        case kModMixASource: mix_a_.source = source() == ModSource::Mix ? ModSource::None : source(); break;
        case kModMixADepth: mix_a_.depth = depth(); break;
        case kModMixBSource: mix_b_.source = source() == ModSource::Mix ? ModSource::None : source(); break;
        case kModMixBDepth: mix_b_.depth = depth(); break;
        default: break;
    }
}

void Modulation::NoteOn(unsigned velocity) {
    if(velocity == 0)
        return;
    value_[Index(ModSource::Velocity)] =
        static_cast<float>(velocity < 127u ? velocity : 127u) / 127.0f;
    // The envelope rises again from where it stands: no step.
    stage_ = Stage::Attack;
    struck_ = true;
    for(Lfo& lfo : lfo_)
        if(lfo.retrigger)
            lfo.phase = 0.0;
}

void Modulation::SetTempo(double beats_per_minute) {
    tempo_ = beats_per_minute > 0.0 && std::isfinite(beats_per_minute) ? beats_per_minute
                                                                         : kModDefaultTempo;
}

double Modulation::Speed(float rate, int division, bool sync, float rate_amount) const {
    double hz = sync ? tempo_ / 60.0 / kModDivisionBeats[division] : ModRateHz(rate);
    if(rate_amount != 0.0f)
        hz *= std::exp2(kModRateOctaves * rate_amount);
    return hz / tick_rate_;
}

void Modulation::TickLfo(int index) {
    Lfo& lfo = lfo_[static_cast<std::size_t>(index)];
    const bool modulated = IsActive(lfo.rate_input);
    if(lfo.sync && playing_ && !lfo.retrigger && !modulated) {
        // With the song: the phase is where the position puts it.
        lfo.phase = Fraction(beats_, kModDivisionBeats[lfo.division]);
        value_[Index(ModSource::Lfo1) + static_cast<std::size_t>(index)] = Wave(lfo.shape, lfo.phase);
        return;
    }
    value_[Index(ModSource::Lfo1) + static_cast<std::size_t>(index)] = Wave(lfo.shape, lfo.phase);
    lfo.phase += Speed(lfo.rate, lfo.division, lfo.sync, AmountOf(lfo.rate_input));
    lfo.phase -= std::floor(lfo.phase);
}

void Modulation::TickEnvelope() {
    // Attack is a straight rise over its time. Decay and release approach
    // their goal as a capacitor does and are within 1 % of it after theirs.
    const double seconds_per_tick = 1.0 / tick_rate_;
    const auto approach = [seconds_per_tick](float time) {
        return static_cast<float>(1.0 - std::exp(-4.605170186 * seconds_per_tick
                                                 / ModTimeSeconds(time)));
    };
    // A key let go ends attack and decay alike, from the level reached. One
    // struck and let go within a tick still gets that tick of attack.
    if(!gate_ && !struck_ && (stage_ == Stage::Attack || stage_ == Stage::Decay))
        stage_ = Stage::Release;
    struck_ = false;
    switch(stage_) {
        case Stage::Attack:
            level_ += static_cast<float>(seconds_per_tick / ModTimeSeconds(env_[0]));
            if(level_ >= 1.0f) {
                level_ = 1.0f;
                stage_ = Stage::Decay;
            }
            break;
        case Stage::Decay: level_ += (env_[2] - level_) * approach(env_[1]); break;
        case Stage::Release:
            level_ -= level_ * approach(env_[3]);
            if(level_ < kEnvelopeFloor) {
                level_ = 0.0f;
                stage_ = Stage::Rest;
            }
            break;
        case Stage::Rest: break;
    }
    value_[Index(ModSource::Envelope)] = level_;
}

float Modulation::RandomAt(std::int64_t step) const {
    // A hash of the step: the same step gives the same value, whenever asked.
    const auto bits = static_cast<std::uint64_t>(step);
    std::uint32_t h = seed_ ^ static_cast<std::uint32_t>(bits)
                      ^ (static_cast<std::uint32_t>(bits >> 32) * 0x9E3779B9u);
    h ^= h >> 16;
    h *= 0x85EBCA6Bu;
    h ^= h >> 13;
    h *= 0xC2B2AE35u;
    h ^= h >> 16;
    return static_cast<float>(h >> 8) / 8388608.0f - 1.0f; // -1 up to, not including, +1
}

void Modulation::TickSampleHold() {
    std::int64_t step;
    double speed;
    if(hold_sync_ && playing_) {
        // With the song: the step is the one the position lies in, so a
        // passage brings the same values every time it is played.
        const double period = kModDivisionBeats[hold_division_];
        step = static_cast<std::int64_t>(std::floor(beats_ / period));
        speed = tempo_ / 60.0 / period / tick_rate_;
        // Should the song stop, or the switch go off, the free run goes on
        // from here: the same step, with what is left of it.
        hold_free_step_ = step;
        hold_phase_ = Fraction(beats_, period);
    } else {
        step = hold_free_step_;
        speed = Speed(hold_rate_, hold_division_, hold_sync_, 0.0f);
    }
    // Where the free run stands at the next tick.
    hold_phase_ += speed;
    if(hold_phase_ >= 1.0) {
        hold_phase_ -= std::floor(hold_phase_);
        ++hold_free_step_;
    }
    if(!hold_started_ || step != hold_step_) {
        hold_step_ = step;
        hold_target_ = RandomAt(step);
        if(!hold_started_)
            hold_value_ = hold_target_;
        hold_started_ = true;
    }
    // Smoothing: none at 0; at 100 % the value needs about one step to arrive.
    if(hold_smooth_ > 0.0f && speed > 0.0)
        hold_value_ += (hold_target_ - hold_value_)
                       * static_cast<float>(1.0 - std::exp(-4.605170186 * speed / hold_smooth_));
    else
        hold_value_ = hold_target_;
    value_[Index(ModSource::SampleHold)] = hold_value_;
}

void Modulation::Tick() {
    for(int lfo = 0; lfo < kLfoCount; ++lfo)
        TickLfo(lfo);
    TickEnvelope();
    TickSampleHold();

    const float a = AmountOf(mix_a_), b = AmountOf(mix_b_);
    const float mixed = mix_product_ ? a * b : a + b;
    value_[Index(ModSource::Mix)] = mixed > 1.0f ? 1.0f : (mixed < -1.0f ? -1.0f : mixed);

    any_active_ = false;
    for(Target& target : target_) {
        target.active = IsActive(target.input);
        target.amount = target.active ? target.input.depth * value_[Index(target.input.source)] : 0.0f;
        any_active_ = any_active_ || target.active;
    }
    if(playing_)
        beats_ += tempo_ / 60.0 / tick_rate_;
}

} // namespace torus_classic
