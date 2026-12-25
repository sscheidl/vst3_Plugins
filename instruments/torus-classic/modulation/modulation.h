// The modulation of Torus Classic: a few global sources (two LFOs, an
// envelope, sample & hold, a mixer, and what the player does: velocity, mod
// wheel, aftertouch) and the inputs that pick one of them with a depth. It
// stands in for the control voltages a Eurorack module gets through its CV
// inputs and attenuverters. Free of engine, adapter and VST3 types.
//
// Component id "torus-classic.modulation", version kModulationVersion.
//
// Time. Tick() is called once per engine quantum and does everything: the
// sources move on by one quantum, then every input reads its source. Nothing
// here depends on the host's block size.
//
// Inputs. Every modulation input is the same thing: a source and a depth from
// -1 to +1. Its amount is depth times the source's value. An input without a
// source, or with depth 0, is not active and its amount is exactly 0: the
// layer above then leaves the engine alone, so an instrument without
// modulation is the instrument it was before, bit for bit.
//
// Order. One tick evaluates LFO 1, LFO 2, the envelope, sample & hold and the
// mixer, in that order, each reading the other sources as they stand. A
// source that modulates one evaluated before it (LFO 2 on the rate of LFO 1)
// arrives one tick late. There is no feedback within a tick, so nothing can
// build up.
//
// Song time. The layer above reports the tempo and, while the host plays,
// the song position; from there the position advances with the ticks. A
// synchronised LFO or sample & hold follows that position (so it sits at the
// same place in the bar every time the song plays) unless it restarts with
// the notes or its rate is being modulated; then, and while the host is
// stopped, it runs freely at the speed the tempo gives, from where it was.
#pragma once

#include <array>
#include <cmath>
#include <cstdint>

namespace torus_classic {

constexpr const char* kModulationVersion = "0.1.1";

// What an input can listen to. The order is that of the list parameters and
// of saved projects: never renumber.
enum class ModSource : std::uint8_t {
    None,
    Lfo1,
    Lfo2,
    Envelope,
    SampleHold,
    Mix,
    Velocity,
    Wheel,
    Aftertouch,
};
constexpr int kModSourceCount = 9;
constexpr const char* kModSourceNames[kModSourceCount] = {
    "None", "LFO 1", "LFO 2", "ENV", "S&H", "MIX", "Velocity", "Wheel", "Aftertouch"};

constexpr int kLfoCount = 2;
constexpr int kLfoShapeCount = 4;
constexpr const char* kLfoShapeNames[kLfoShapeCount] = {"Sine", "Triangle", "Square", "Saw"};

// The settings, each a normalized value 0..1 as a host parameter has it. The
// order is that of the plug-in's parameters. After the fixed ones follow the
// inputs of the instrument's own controls ("targets"), two settings each:
// source, then depth.
enum ModSetting : unsigned {
    kModLfo1Shape,
    kModLfo1Rate,
    kModLfo1Sync,
    kModLfo1Retrigger,
    kModLfo1RateSource,
    kModLfo1RateDepth,
    kModLfo2Shape,
    kModLfo2Rate,
    kModLfo2Sync,
    kModLfo2Retrigger,
    kModLfo2RateSource,
    kModLfo2RateDepth,
    kModEnvAttack,
    kModEnvDecay,
    kModEnvSustain,
    kModEnvRelease,
    kModSampleHoldRate,
    kModSampleHoldSync,
    kModSampleHoldSmooth,
    kModMixMode, // off: sum, on: product
    kModMixASource,
    kModMixADepth,
    kModMixBSource,
    kModMixBDepth,
    kModFixedSettings,
};
constexpr int kModSettingsPerLfo = 6;
constexpr int kModMaxTargets = 16;
constexpr unsigned kModSettingCount = kModFixedSettings + 2 * kModMaxTargets;

constexpr unsigned ModTargetSource(int target) {
    return kModFixedSettings + 2 * static_cast<unsigned>(target);
}
constexpr unsigned ModTargetDepth(int target) {
    return ModTargetSource(target) + 1;
}

// How many steps a setting has beyond its first, the way VST3 counts them: 0
// for a continuous one, 1 for a switch.
constexpr int ModSettingSteps(unsigned setting) {
    if(setting >= kModFixedSettings)
        return (setting - kModFixedSettings) % 2 == 0 ? kModSourceCount - 1 : 0;
    switch(setting) {
        case kModLfo1Shape:
        case kModLfo2Shape: return kLfoShapeCount - 1;
        case kModLfo1Sync:
        case kModLfo2Sync:
        case kModLfo1Retrigger:
        case kModLfo2Retrigger:
        case kModSampleHoldSync:
        case kModMixMode: return 1;
        case kModLfo1RateSource:
        case kModLfo2RateSource:
        case kModMixASource:
        case kModMixBSource: return kModSourceCount - 1;
        default: return 0;
    }
}

// The step a normalized value stands for, by the rule VST3 defines for
// stepped parameters; and back. The display, typed text, saved states and
// the modulation itself all use these.
inline int ModStepIndex(double normalized, int steps) {
    if(!(normalized > 0.0) || steps <= 0)
        return 0;
    const int step = static_cast<int>((normalized < 1.0 ? normalized : 1.0) * (steps + 1));
    return step < steps ? step : steps;
}
inline double ModStepNormalized(int index, int steps) {
    if(steps <= 0)
        return 0.0;
    return static_cast<double>(index < 0 ? 0 : (index > steps ? steps : index)) / steps;
}

// Depth: 0.5 is none, 0 is -100 %, 1 is +100 %.
inline double ModDepth(double normalized) {
    return 2.0 * (normalized >= 0.0 ? (normalized <= 1.0 ? normalized : 1.0) : 0.0) - 1.0;
}
inline double ModDepthNormalized(double depth) {
    const double value = (depth + 1.0) * 0.5;
    return value >= 0.0 ? (value <= 1.0 ? value : 1.0) : 0.0;
}

// The rate of an LFO or of sample & hold while it runs freely: 0.05 Hz at 0,
// 1 Hz in the middle, 20 Hz at 1.
constexpr double kModRateLowHz = 0.05;
constexpr double kModRateHighHz = 20.0;
inline double ModRateHz(double normalized) {
    const double x = normalized >= 0.0 ? (normalized <= 1.0 ? normalized : 1.0) : 0.0;
    return kModRateLowHz * std::pow(kModRateHighHz / kModRateLowHz, x);
}
inline double ModRateNormalized(double hz) {
    if(!(hz > kModRateLowHz))
        return 0.0;
    if(hz >= kModRateHighHz)
        return 1.0;
    return std::log(hz / kModRateLowHz) / std::log(kModRateHighHz / kModRateLowHz);
}

// The same control while synchronised to the song: one of these note values,
// slow to fast like the free rate. Lengths in quarter notes; a bar counts as
// four of them. "." is dotted, "T" a triplet.
constexpr int kModDivisionCount = 17;
constexpr const char* kModDivisionNames[kModDivisionCount] = {
    "8 bars", "4 bars", "2 bars", "1 bar", "1/2.", "1/2",  "1/4.",  "1/2T", "1/4",
    "1/8.",   "1/4T",   "1/8",    "1/16.", "1/8T", "1/16", "1/16T", "1/32"};
constexpr double kModDivisionBeats[kModDivisionCount] = {
    32.0, 16.0,      8.0, 4.0,   3.0,       2.0,  1.5,       4.0 / 3.0, 1.0,
    0.75, 2.0 / 3.0, 0.5, 0.375, 1.0 / 3.0, 0.25, 1.0 / 6.0, 0.125};
inline int ModDivisionIndex(double normalized) {
    return ModStepIndex(normalized, kModDivisionCount - 1);
}
// Whether a setting is such a rate: continuous, but read as a division while
// it is synchronised.
constexpr bool ModIsRate(unsigned setting) {
    return setting == kModLfo1Rate || setting == kModLfo2Rate || setting == kModSampleHoldRate;
}
// The step Modulation::Set() takes along with a value, from the host's double:
// for a list or a switch its step, for a rate its division, else 0.
inline int ModSettingStep(unsigned setting, double normalized) {
    return ModIsRate(setting) ? ModDivisionIndex(normalized)
                              : ModStepIndex(normalized, ModSettingSteps(setting));
}
// The middle of a division's part of the control's travel.
inline double ModDivisionNormalized(int index) {
    const int clamped = index < 0 ? 0 : (index >= kModDivisionCount ? kModDivisionCount - 1 : index);
    return (clamped + 0.5) / kModDivisionCount;
}

// Modulating a rate: +100 % is three octaves up, -100 % three down.
constexpr double kModRateOctaves = 3.0;

// The envelope's times: 1 ms at 0, 100 ms in the middle, 10 s at 1.
constexpr double kModTimeLow = 0.001;
constexpr double kModTimeHigh = 10.0;
inline double ModTimeSeconds(double normalized) {
    const double x = normalized >= 0.0 ? (normalized <= 1.0 ? normalized : 1.0) : 0.0;
    return kModTimeLow * std::pow(kModTimeHigh / kModTimeLow, x);
}
inline double ModTimeNormalized(double seconds) {
    if(!(seconds > kModTimeLow))
        return 0.0;
    if(seconds >= kModTimeHigh)
        return 1.0;
    return std::log(seconds / kModTimeLow) / std::log(kModTimeHigh / kModTimeLow);
}

// Defaults, normalized. Every source is set up to be useful the moment an
// input picks it; every input starts without a source and at depth 0.
constexpr double kModDefaultRate1 = 0.5;  // 1 Hz, or a quarter note
constexpr double kModDefaultRate2 = 0.25; // 0.22 Hz, or a half note
constexpr double kModDefaultSampleHoldRate = 0.7; // 3.3 Hz, or an eighth note
constexpr double kModDefaultAttack = 0.2;   // 6 ms
constexpr double kModDefaultDecay = 0.6;    // 250 ms
constexpr double kModDefaultSustain = 0.5;
constexpr double kModDefaultRelease = 0.65; // 400 ms
constexpr double kModDefaultDepth = 0.5;    // none
constexpr double kModDefaultTempo = 120.0;  // while the host names none

constexpr double ModSettingDefault(unsigned setting) {
    if(setting >= kModFixedSettings)
        return (setting - kModFixedSettings) % 2 == 0 ? 0.0 : kModDefaultDepth;
    switch(setting) {
        case kModLfo1Rate: return kModDefaultRate1;
        case kModLfo2Rate: return kModDefaultRate2;
        case kModLfo1RateDepth:
        case kModLfo2RateDepth:
        case kModMixADepth:
        case kModMixBDepth: return kModDefaultDepth;
        case kModEnvAttack: return kModDefaultAttack;
        case kModEnvDecay: return kModDefaultDecay;
        case kModEnvSustain: return kModDefaultSustain;
        case kModEnvRelease: return kModDefaultRelease;
        case kModSampleHoldRate: return kModDefaultSampleHoldRate;
        default: return 0.0;
    }
}

class Modulation {
  public:
    // The value sample & hold starts its sequence from. The same for every
    // instance and every start, so a project renders the same every time.
    static constexpr std::uint32_t kDefaultSeed = 0x4B656B75u;
    // An envelope that has fallen below this in its release is at rest.
    static constexpr float kEnvelopeFloor = 1e-5f;

    Modulation() { Reset(); }

    // The number of Tick() calls per second: the engine's quantum rate.
    void Prepare(double ticks_per_second);

    // Everything back to the start: settings at their defaults, phases at 0,
    // the envelope at rest, no key held, velocity, wheel and aftertouch at 0,
    // the song stopped at the default tempo. Does not allocate.
    void Reset(std::uint32_t seed = kDefaultSeed);

    // A setting by its normalized value. `step` is the step or the division
    // the value stands for (ModSettingStep), found by the caller in the host's
    // double precision, so that it is the one the display shows. Takes effect
    // with the next Tick().
    void Set(unsigned setting, float normalized, unsigned step);
    // The same from the value alone.
    void Set(unsigned setting, double normalized) {
        Set(setting, static_cast<float>(normalized),
            static_cast<unsigned>(ModSettingStep(setting, normalized)));
    }

    // What the player does. A strike restarts the envelope and those LFOs
    // that are set to restart, and becomes the velocity source's value. The
    // envelope rises for at least one Tick(), also if the key is up by then.
    void NoteOn(unsigned velocity);
    // Whether at least one key is held: the envelope's gate.
    void SetGate(bool held) { gate_ = held; }
    void SetWheel(float value) { value_[Index(ModSource::Wheel)] = Unit(value); }
    void SetAftertouch(float value) { value_[Index(ModSource::Aftertouch)] = Unit(value); }

    // Song time, from the host. A tempo that is no positive finite number
    // counts as the default.
    void SetTempo(double beats_per_minute);
    void SetSongPosition(double quarter_notes) { beats_ = quarter_notes; }
    void SetPlaying(bool playing) { playing_ = playing; }

    // One quantum on.
    void Tick();

    // After Tick(): whether a target's input does anything, and its amount
    // (depth times source, -1..+1; exactly 0 while not active).
    bool Active(int target) const { return target_[Slot(target)].active; }
    float Amount(int target) const { return target_[Slot(target)].amount; }
    // Whether any target's input is active.
    bool AnyActive() const { return any_active_; }
    // A source's current value: -1..+1 for the LFOs, sample & hold and the
    // mixer, 0..1 for the envelope, velocity, wheel and aftertouch.
    float Value(ModSource source) const { return value_[Index(source)]; }

    // For tests and diagnostics.
    double SongPosition() const { return beats_; }
    double Tempo() const { return tempo_; }
    bool Playing() const { return playing_; }
    bool Gate() const { return gate_; }
    double LfoPhase(int lfo) const { return lfo_[lfo == 1 ? 1 : 0].phase; }

  private:
    struct Input {
        ModSource source = ModSource::None;
        float depth = 0.0f;
    };
    struct Target {
        Input input;
        bool active = false;
        float amount = 0.0f;
    };
    struct Lfo {
        int shape = 0;
        float rate = 0.0f; // normalized
        int division = 0;  // what the rate stands for while synchronised
        bool sync = false, retrigger = false;
        Input rate_input;
        double phase = 0.0;
    };
    enum class Stage : std::uint8_t { Rest, Attack, Decay, Release };

    static std::size_t Index(ModSource source) { return static_cast<std::size_t>(source); }
    static std::size_t Slot(int target) {
        return static_cast<std::size_t>(target >= 0 && target < kModMaxTargets ? target : 0);
    }
    static float Unit(float value) {
        return value >= 0.0f ? (value <= 1.0f ? value : 1.0f) : 0.0f; // NaN becomes 0
    }
    static bool IsActive(const Input& input) {
        return input.source != ModSource::None && input.depth != 0.0f;
    }
    float AmountOf(const Input& input) const {
        return IsActive(input) ? input.depth * value_[Index(input.source)] : 0.0f;
    }
    // Cycles per tick of something that runs at the given control value.
    double Speed(float rate, int division, bool sync, float rate_amount) const;
    void TickLfo(int index);
    void TickEnvelope();
    void TickSampleHold();
    float RandomAt(std::int64_t step) const;

    double tick_rate_ = 4000.0;
    std::uint32_t seed_ = kDefaultSeed;

    std::array<Lfo, kLfoCount> lfo_{};
    std::array<float, 4> env_{}; // attack, decay, sustain, release, normalized
    Stage stage_ = Stage::Rest;
    float level_ = 0.0f;
    bool gate_ = false;
    bool struck_ = false; // a strike the envelope has not risen for yet

    float hold_rate_ = 0.0f, hold_smooth_ = 0.0f;
    int hold_division_ = 0;
    bool hold_sync_ = false;
    double hold_phase_ = 0.0;
    std::int64_t hold_step_ = 0, hold_free_step_ = 0;
    bool hold_started_ = false;
    float hold_target_ = 0.0f, hold_value_ = 0.0f;

    bool mix_product_ = false;
    Input mix_a_, mix_b_;

    std::array<Target, kModMaxTargets> target_{};
    bool any_active_ = false;
    std::array<float, kModSourceCount> value_{};

    double tempo_ = kModDefaultTempo;
    double beats_ = 0.0;
    bool playing_ = false;
};

} // namespace torus_classic
