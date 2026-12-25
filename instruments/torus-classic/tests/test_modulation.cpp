// Tests of the modulation component alone: the sources, the inputs and the
// song time, tick by tick.
#define TEST_SUPPORT_COUNT_ALLOCATIONS
#include "test_support.h"

#include "modulation.h"

#include <cstring>
#include <vector>

using namespace torus_classic;

namespace {

constexpr double kTicks = 4000.0; // per second, as in the plug-in
constexpr int kTune = 0, kBright = 1; // two targets, whatever they drive

Modulation Fresh() {
    Modulation mod;
    mod.Prepare(kTicks);
    mod.Reset();
    return mod;
}

void SetSource(Modulation& mod, unsigned setting, ModSource source) {
    mod.Set(setting, ModStepNormalized(static_cast<int>(source), kModSourceCount - 1));
}

void SetDepth(Modulation& mod, unsigned setting, double depth) {
    mod.Set(setting, ModDepthNormalized(depth));
}

// The values a source takes over `ticks` ticks.
std::vector<float> Run(Modulation& mod, ModSource source, int ticks) {
    std::vector<float> values;
    values.reserve(static_cast<std::size_t>(ticks));
    for(int i = 0; i < ticks; ++i) {
        mod.Tick();
        values.push_back(mod.Value(source));
    }
    return values;
}

// Upward zero crossings: the number of periods begun after the first.
int Rises(const std::vector<float>& values) {
    int rises = 0;
    for(std::size_t i = 1; i < values.size(); ++i)
        rises += values[i - 1] < 0.0f && values[i] >= 0.0f;
    return rises;
}

bool Near(double a, double b, double tolerance) {
    return std::fabs(a - b) <= tolerance;
}

void TestMappings() {
    CHECK(ModStepIndex(0.0, 8) == 0 && ModStepIndex(1.0, 8) == 8 && ModStepIndex(0.5, 8) == 4);
    CHECK(ModStepIndex(-1.0, 8) == 0 && ModStepIndex(2.0, 8) == 8 && ModStepIndex(0.7, 0) == 0);
    for(int steps : {1, 3, 8, kModDivisionCount - 1})
        for(int index = 0; index <= steps; ++index)
            CHECK(ModStepIndex(ModStepNormalized(index, steps), steps) == index);
    CHECK(ModDepth(0.5) == 0.0 && ModDepth(0.0) == -1.0 && ModDepth(1.0) == 1.0);
    CHECK(ModDepthNormalized(0.0) == 0.5 && ModDepthNormalized(-3.0) == 0.0);
    CHECK(Near(ModRateHz(0.0), 0.05, 1e-12) && Near(ModRateHz(0.5), 1.0, 1e-12)
          && Near(ModRateHz(1.0), 20.0, 1e-9));
    for(double hz : {0.05, 0.3, 1.0, 7.5, 20.0})
        CHECK(Near(ModRateHz(ModRateNormalized(hz)), hz, 1e-9));
    CHECK(ModRateNormalized(0.0) == 0.0 && ModRateNormalized(1e9) == 1.0);
    CHECK(Near(ModTimeSeconds(0.0), 0.001, 1e-12) && Near(ModTimeSeconds(0.5), 0.1, 1e-12)
          && Near(ModTimeSeconds(1.0), 10.0, 1e-9));
    for(double seconds : {0.001, 0.02, 0.5, 10.0})
        CHECK(Near(ModTimeSeconds(ModTimeNormalized(seconds)), seconds, 1e-9));
    // The middle of the rate control is a quarter note; the list runs from
    // slow to fast without a gap.
    CHECK(std::strcmp(kModDivisionNames[ModDivisionIndex(0.5)], "1/4") == 0);
    CHECK(kModDivisionBeats[ModDivisionIndex(0.5)] == 1.0);
    for(int i = 0; i < kModDivisionCount; ++i) {
        CHECK(ModDivisionIndex(ModDivisionNormalized(i)) == i);
        CHECK(i == 0 || kModDivisionBeats[i] < kModDivisionBeats[i - 1]);
    }
    // Which settings are lists, and their defaults.
    CHECK(ModSettingSteps(kModLfo1Shape) == 3 && ModSettingSteps(kModLfo2Sync) == 1
          && ModSettingSteps(kModLfo1Rate) == 0 && ModSettingSteps(kModMixBSource) == 8
          && ModSettingSteps(kModMixBDepth) == 0);
    for(int target = 0; target < kModMaxTargets; ++target) {
        CHECK(ModSettingSteps(ModTargetSource(target)) == 8);
        CHECK(ModSettingSteps(ModTargetDepth(target)) == 0);
        CHECK(ModSettingDefault(ModTargetSource(target)) == 0.0);
        CHECK(ModSettingDefault(ModTargetDepth(target)) == 0.5);
    }
    CHECK(kModFixedSettings == 24 && kModSettingCount == 24 + 2 * kModMaxTargets);
    std::printf("mappings: ok\n");
}

void TestAtRest() {
    // Nothing set: no input is active and every amount is exactly 0, whatever
    // the sources do.
    Modulation mod = Fresh();
    mod.NoteOn(100);
    mod.SetGate(true);
    mod.SetWheel(1.0f);
    for(int i = 0; i < 20000; ++i) {
        mod.Tick();
        CHECK(!mod.AnyActive());
        for(int target = 0; target < kModMaxTargets; ++target)
            CHECK(!mod.Active(target) && mod.Amount(target) == 0.0f);
    }
    // A source without depth, and a depth without a source, are not active.
    SetSource(mod, ModTargetSource(kTune), ModSource::Lfo1);
    SetDepth(mod, ModTargetDepth(kBright), 1.0);
    mod.Tick();
    CHECK(!mod.Active(kTune) && !mod.Active(kBright) && !mod.AnyActive());
    CHECK(mod.Amount(kTune) == 0.0f && mod.Amount(kBright) == 0.0f);
    SetDepth(mod, ModTargetDepth(kTune), -0.5);
    mod.Tick();
    CHECK(mod.Active(kTune) && mod.AnyActive() && !mod.Active(kBright));
    CHECK(mod.Amount(kTune) == -0.5f * mod.Value(ModSource::Lfo1));
    std::printf("at rest: ok\n");
}

void TestLfo() {
    // Free: the default is 1 Hz. Every shape stays within -1..+1 and has the
    // period the rate says.
    for(int shape = 0; shape < kLfoShapeCount; ++shape) {
        Modulation mod = Fresh();
        mod.Set(kModLfo1Shape, ModStepNormalized(shape, kLfoShapeCount - 1));
        const std::vector<float> wave = Run(mod, ModSource::Lfo1, 40000); // 10 s
        for(float value : wave)
            CHECK(value >= -1.0f && value <= 1.0f);
        // Ten periods: the saw crosses zero in the middle of each, the others
        // at the start of each but the first.
        CHECK(Rises(wave) == (shape == 3 ? 10 : 9));
        // A quarter of a period in: the top for sine and triangle and square,
        // half way up for the saw.
        CHECK(Near(wave[1000], shape == 3 ? -0.5 : 1.0, 1e-3));
        CHECK(Near(wave[0], shape == 3 ? -1.0 : (shape == 2 ? 1.0 : 0.0), 1e-6));
    }
    // The ends of the rate control.
    for(double rate : {0.0, 1.0}) {
        Modulation mod = Fresh();
        mod.Set(kModLfo2Rate, rate);
        const int seconds = rate == 0.0 ? 100 : 5;
        const std::vector<float> wave = Run(mod, ModSource::Lfo2, seconds * 4000);
        const int expected = static_cast<int>(ModRateHz(rate) * seconds);
        CHECK(std::abs(Rises(wave) - (expected - 1)) <= 1);
    }
    // Synchronised, host stopped: the speed the tempo gives. A quarter note
    // at 120 BPM is 2 Hz, at 90 BPM 1.5 Hz.
    for(double tempo : {120.0, 90.0}) {
        Modulation mod = Fresh();
        mod.Set(kModLfo1Sync, 1.0);
        mod.SetTempo(tempo);
        const std::vector<float> wave = Run(mod, ModSource::Lfo1, 40000);
        CHECK(std::abs(Rises(wave) - (static_cast<int>(tempo / 60.0 * 10.0) - 1)) <= 1);
    }
    // A tempo that is no tempo counts as 120.
    {
        Modulation mod = Fresh();
        for(double bad : {0.0, -3.0, std::nan(""), HUGE_VAL}) {
            mod.SetTempo(bad);
            CHECK(mod.Tempo() == kModDefaultTempo);
        }
    }
    // Restart with the notes.
    {
        Modulation mod = Fresh();
        mod.Set(kModLfo1Retrigger, 1.0);
        Run(mod, ModSource::Lfo1, 1234);
        CHECK(mod.LfoPhase(0) > 0.1 && mod.LfoPhase(1) > 0.01);
        const double other = mod.LfoPhase(1);
        mod.NoteOn(64);
        CHECK(mod.LfoPhase(0) == 0.0 && mod.LfoPhase(1) == other);
        mod.Tick();
        CHECK(mod.Value(ModSource::Lfo1) == 0.0f);
    }
    std::printf("lfo: ok\n");
}

void TestSongTime() {
    // Playing: a synchronised LFO stands where the song position puts it.
    Modulation mod = Fresh();
    mod.Set(kModLfo1Sync, 1.0);
    mod.Set(kModLfo1Shape, ModStepNormalized(3, kLfoShapeCount - 1)); // saw: reads as phase
    mod.Set(kModLfo1Rate, ModDivisionNormalized(3));                  // one bar
    mod.SetTempo(120.0);
    mod.SetSongPosition(1.5);
    mod.SetPlaying(true);
    mod.Tick();
    CHECK(Near(mod.LfoPhase(0), 1.5 / 4.0, 1e-12));
    CHECK(Near(mod.Value(ModSource::Lfo1), 2.0 * 0.375 - 1.0, 1e-6));
    // Time moves on with the ticks: one second at 120 BPM is two beats.
    for(int i = 0; i < 3999; ++i)
        mod.Tick();
    CHECK(Near(mod.SongPosition(), 3.5, 1e-9));
    mod.Tick();
    CHECK(Near(mod.LfoPhase(0), 3.5 / 4.0, 1e-9));
    // Another note value at once, without waiting for a bar line.
    mod.Set(kModLfo1Rate, ModDivisionNormalized(8)); // a quarter note
    mod.Tick();
    CHECK(Near(mod.LfoPhase(0), std::fmod(mod.SongPosition() - 120.0 / 60.0 / kTicks, 1.0), 1e-9));
    // Back to where the song was: the same phase again. Also before bar 1.
    mod.SetSongPosition(1.5);
    mod.Tick();
    CHECK(Near(mod.LfoPhase(0), 0.5, 1e-12));
    mod.SetSongPosition(-0.25);
    mod.Tick();
    CHECK(Near(mod.LfoPhase(0), 0.75, 1e-12));
    // Stopped: the position stands, the LFO runs on from where it was.
    mod.SetPlaying(false);
    const double stopped_at = mod.SongPosition();
    const double phase = mod.LfoPhase(0);
    mod.Tick();
    mod.Tick();
    CHECK(mod.SongPosition() == stopped_at);
    CHECK(Near(mod.LfoPhase(0), phase + 2.0 * 2.0 / kTicks, 1e-9));
    // Restarting with the notes, or a modulated rate, takes it off the song.
    mod.SetPlaying(true);
    mod.Set(kModLfo1Retrigger, 1.0);
    mod.NoteOn(100);
    mod.Tick();
    CHECK(Near(mod.LfoPhase(0), 2.0 / kTicks, 1e-12));
    std::printf("song time: ok\n");
}

void TestRateModulation() {
    // The wheel on the rate of LFO 1: +100 % and the wheel up is three
    // octaves, eight times as fast; -100 % an eighth.
    for(double depth : {1.0, -1.0, 0.5}) {
        Modulation mod = Fresh();
        SetSource(mod, kModLfo1RateSource, ModSource::Wheel);
        SetDepth(mod, kModLfo1RateDepth, depth);
        mod.SetWheel(1.0f);
        mod.Tick();
        const double before = mod.LfoPhase(0);
        mod.Tick();
        const double step = mod.LfoPhase(0) - before;
        CHECK(Near(step, std::exp2(3.0 * depth) / kTicks, 1e-9));
    }
    // Each LFO on the other's rate, both all the way: bounded, no build-up.
    Modulation mod = Fresh();
    SetSource(mod, kModLfo1RateSource, ModSource::Lfo2);
    SetDepth(mod, kModLfo1RateDepth, 1.0);
    SetSource(mod, kModLfo2RateSource, ModSource::Lfo1);
    SetDepth(mod, kModLfo2RateDepth, -1.0);
    mod.Set(kModLfo1Rate, 1.0);
    mod.Set(kModLfo2Rate, 1.0);
    for(int i = 0; i < 240000; ++i) { // one minute
        mod.Tick();
        for(int lfo = 0; lfo < 2; ++lfo) {
            CHECK(mod.LfoPhase(lfo) >= 0.0 && mod.LfoPhase(lfo) < 1.0);
            const float value = mod.Value(lfo == 0 ? ModSource::Lfo1 : ModSource::Lfo2);
            CHECK(value >= -1.0f && value <= 1.0f);
        }
    }
    std::printf("rate modulation: ok\n");
}

void TestEnvelope() {
    Modulation mod = Fresh();
    mod.Set(kModEnvAttack, ModTimeNormalized(0.05));
    mod.Set(kModEnvDecay, ModTimeNormalized(0.2));
    mod.Set(kModEnvSustain, 0.4);
    mod.Set(kModEnvRelease, ModTimeNormalized(0.3));
    // At rest until a note comes.
    mod.SetGate(true);
    CHECK(Run(mod, ModSource::Envelope, 100).back() == 0.0f);
    mod.NoteOn(100);
    std::vector<float> rise = Run(mod, ModSource::Envelope, 200); // 50 ms
    CHECK(Near(rise[99], 0.5, 0.01)); // half way up half way through: a straight line
    CHECK(Near(rise[199], 1.0, 0.01));
    for(std::size_t i = 1; i < rise.size(); ++i)
        CHECK(rise[i] >= rise[i - 1]);
    // After the decay time within 1 % of the way to sustain, then held.
    const float decayed = Run(mod, ModSource::Envelope, 801).back();
    CHECK(Near(decayed, 0.4, 0.007) && decayed >= 0.4f);
    CHECK(Near(Run(mod, ModSource::Envelope, 8000).back(), 0.4, 1e-4));
    // A new note while one is held rises from where the envelope stands.
    mod.NoteOn(20);
    const float again = Run(mod, ModSource::Envelope, 1).back();
    CHECK(again > 0.4f && again < 0.41f);
    Run(mod, ModSource::Envelope, 4000);
    // Released: down to nothing, and then exactly nothing.
    mod.SetGate(false);
    const std::vector<float> fall = Run(mod, ModSource::Envelope, 1200); // 300 ms
    CHECK(fall.back() < 0.4f * 0.011f && fall.back() > 0.0f);
    for(std::size_t i = 1; i < fall.size(); ++i)
        CHECK(fall[i] < fall[i - 1]);
    CHECK(Run(mod, ModSource::Envelope, 4000).back() == 0.0f);
    // A key let go during the attack: the release starts there, no jump.
    mod.SetGate(true);
    mod.NoteOn(100);
    const float part = Run(mod, ModSource::Envelope, 100).back();
    mod.SetGate(false);
    const float next = Run(mod, ModSource::Envelope, 1).back();
    CHECK(Near(part, 0.5, 0.01) && next < part && next > part * 0.98f);
    // A note with no key held (struck and let go within one quantum) gets one
    // tick of attack, then falls to rest.
    Run(mod, ModSource::Envelope, 4000);
    mod.NoteOn(100);
    CHECK(Near(Run(mod, ModSource::Envelope, 1).back(), 1.0 / (0.05 * kTicks), 1e-6));
    CHECK(Run(mod, ModSource::Envelope, 1).back() < 1.0 / (0.05 * kTicks));
    CHECK(Run(mod, ModSource::Envelope, 8000).back() == 0.0f);
    // The velocity source holds the last strike.
    CHECK(mod.Value(ModSource::Velocity) == 100.0f / 127.0f);
    mod.NoteOn(0); // no strike
    CHECK(mod.Value(ModSource::Velocity) == 100.0f / 127.0f);
    mod.NoteOn(300);
    CHECK(mod.Value(ModSource::Velocity) == 1.0f);
    std::printf("envelope: ok\n");
}

void TestSampleHold() {
    // Free, at the top rate of 20 Hz: a new value every 200 ticks, each within
    // -1..+1, spread over the range.
    Modulation mod = Fresh();
    mod.Set(kModSampleHoldRate, 1.0);
    const std::vector<float> steps = Run(mod, ModSource::SampleHold, 400000); // 100 s
    int changes = 0;
    double sum = 0.0, low = 0.0, high = 0.0;
    for(std::size_t i = 0; i < steps.size(); ++i) {
        CHECK(steps[i] >= -1.0f && steps[i] < 1.0f);
        changes += i > 0 && steps[i] != steps[i - 1];
        sum += steps[i];
        low += steps[i] < -0.5f;
        high += steps[i] > 0.5f;
    }
    CHECK(std::abs(changes - 1999) <= 2);
    CHECK(std::fabs(sum / static_cast<double>(steps.size())) < 0.05);
    CHECK(Near(low / static_cast<double>(steps.size()), 0.25, 0.04)
          && Near(high / static_cast<double>(steps.size()), 0.25, 0.04));
    // The same again after a reset: a project renders the same every time.
    mod.Reset();
    mod.Set(kModSampleHoldRate, 1.0);
    CHECK(Run(mod, ModSource::SampleHold, 400000) == steps);
    // Another seed, another sequence.
    mod.Reset(12345);
    mod.Set(kModSampleHoldRate, 1.0);
    CHECK(Run(mod, ModSource::SampleHold, 4000) != std::vector<float>(steps.begin(), steps.begin() + 4000));

    // With the song: the value belongs to the step the position lies in.
    Modulation song = Fresh();
    song.Set(kModSampleHoldSync, 1.0);
    song.Set(kModSampleHoldRate, ModDivisionNormalized(11)); // an eighth note
    song.SetTempo(120.0);
    song.SetSongPosition(8.0);
    song.SetPlaying(true);
    const std::vector<float> passage = Run(song, ModSource::SampleHold, 8000); // four beats
    int steps_heard = 1;
    for(std::size_t i = 1; i < passage.size(); ++i)
        steps_heard += passage[i] != passage[i - 1];
    CHECK(steps_heard == 8);
    Run(song, ModSource::SampleHold, 5555);
    song.SetSongPosition(8.0);
    CHECK(Run(song, ModSource::SampleHold, 8000) == passage);

    // The song stops (or the switch goes off) in the middle of a step: that
    // step lasts as long as it would have, then the next ones follow.
    for(const bool stop : {true, false}) {
        Modulation going = Fresh();
        going.Set(kModSampleHoldSync, 1.0);
        going.Set(kModSampleHoldRate, ModDivisionNormalized(8)); // a quarter note
        going.SetTempo(120.0);
        going.SetSongPosition(8.25);
        going.SetPlaying(true);
        const std::vector<float> on = Run(going, ModSource::SampleHold, 6000);
        going.SetSongPosition(8.25);
        const std::vector<float> first = Run(going, ModSource::SampleHold, 500);
        if(stop) {
            going.SetPlaying(false);
        } else {
            going.Set(kModSampleHoldRate, ModRateNormalized(2.0)); // as fast
            going.Set(kModSampleHoldSync, 0.0);
        }
        const std::vector<float> then = Run(going, ModSource::SampleHold, 5500);
        CHECK(on[0] != on[1600]);
        int different = 0; // a tick at each of the steps' ends, for the rounding
        for(std::size_t i = 0; i < on.size(); ++i)
            different += (i < 500 ? first[i] : then[i - 500]) != on[i];
        CHECK(different <= 3);
    }

    // Smoothed: no jumps, and the value still arrives.
    Modulation smooth = Fresh();
    smooth.Set(kModSampleHoldRate, 0.5); // 1 Hz
    smooth.Set(kModSampleHoldSmooth, 1.0);
    const std::vector<float> glide = Run(smooth, ModSource::SampleHold, 40000);
    float largest = 0.0f;
    for(std::size_t i = 1; i < glide.size(); ++i)
        largest = std::fmax(largest, std::fabs(glide[i] - glide[i - 1]));
    CHECK(largest < 0.01f);
    Modulation plain = Fresh();
    plain.Set(kModSampleHoldRate, 0.5);
    const std::vector<float> stepped = Run(plain, ModSource::SampleHold, 40000);
    // Just before each new step the smoothed value is within 1 % of the range.
    for(std::size_t i = 7999; i < stepped.size(); i += 4000)
        CHECK(std::fabs(glide[i] - stepped[i]) < 0.03f);
    std::printf("sample & hold: ok\n");
}

void TestMix() {
    Modulation mod = Fresh();
    SetSource(mod, kModMixASource, ModSource::Wheel);
    SetSource(mod, kModMixBSource, ModSource::Aftertouch);
    SetDepth(mod, kModMixADepth, 1.0);
    SetDepth(mod, kModMixBDepth, -0.5);
    mod.SetWheel(0.75f);
    mod.SetAftertouch(0.5f);
    mod.Tick();
    CHECK(mod.Value(ModSource::Wheel) == 0.75f && mod.Value(ModSource::Aftertouch) == 0.5f);
    CHECK(mod.Value(ModSource::Mix) == 0.75f - 0.25f);
    mod.Set(kModMixMode, 1.0);
    mod.Tick();
    CHECK(mod.Value(ModSource::Mix) == 0.75f * -0.25f);
    // Limited to -1..+1.
    mod.Set(kModMixMode, 0.0);
    SetDepth(mod, kModMixBDepth, 1.0);
    mod.SetWheel(1.0f);
    mod.SetAftertouch(1.0f);
    mod.Tick();
    CHECK(mod.Value(ModSource::Mix) == 1.0f);
    // An input without a source contributes nothing: the product is 0.
    SetSource(mod, kModMixBSource, ModSource::None);
    mod.Set(kModMixMode, 1.0);
    mod.Tick();
    CHECK(mod.Value(ModSource::Mix) == 0.0f);
    // The mixer does not take itself as an input.
    SetSource(mod, kModMixBSource, ModSource::Mix);
    mod.Set(kModMixMode, 0.0);
    for(int i = 0; i < 100; ++i)
        mod.Tick();
    CHECK(mod.Value(ModSource::Mix) == 1.0f);
    SetDepth(mod, kModMixADepth, 0.25);
    for(int i = 0; i < 100; ++i)
        mod.Tick();
    CHECK(mod.Value(ModSource::Mix) == 0.25f);
    // A target that listens to the mixer; values out of range are pulled in.
    SetSource(mod, ModTargetSource(kBright), ModSource::Mix);
    SetDepth(mod, ModTargetDepth(kBright), -1.0);
    mod.SetWheel(7.0f);
    mod.SetAftertouch(-2.0f);
    mod.Tick();
    CHECK(mod.Value(ModSource::Wheel) == 1.0f && mod.Value(ModSource::Aftertouch) == 0.0f);
    CHECK(mod.Active(kBright) && mod.Amount(kBright) == -0.25f);
    // Settings outside the list of settings are ignored.
    mod.Set(kModSettingCount, 1.0);
    mod.Set(9999u, 1.0f, 3u);
    std::printf("mix: ok\n");
}

void TestNoAllocation() {
    Modulation mod = Fresh();
    const test_support::AllocationProbe probe;
    test_support::Lcg random(7);
    for(int i = 0; i < 200000; ++i) {
        if(i % 97 == 0)
            mod.Set(random.Below(kModSettingCount), static_cast<double>(random.Unit()));
        if(i % 501 == 0)
            mod.NoteOn(1 + random.Below(127));
        if(i % 1999 == 0) {
            mod.SetGate(random.Below(2) != 0);
            mod.SetPlaying(random.Below(2) != 0);
            mod.SetSongPosition(random.Unit() * 400.0 - 8.0);
            mod.SetTempo(30.0 + 240.0 * random.Unit());
            mod.SetWheel(random.Unit());
            mod.SetAftertouch(random.Unit());
        }
        mod.Tick();
        for(int source = 0; source < kModSourceCount; ++source) {
            const float value = mod.Value(static_cast<ModSource>(source));
            CHECK(value >= -1.0f && value <= 1.0f);
        }
        for(int target = 0; target < kModMaxTargets; ++target)
            CHECK(mod.Amount(target) >= -1.0f && mod.Amount(target) <= 1.0f);
    }
    CHECK(probe.Count() == 0);
    std::printf("random run: every value in range, no allocation\n");
}

} // namespace

int main() {
    TestMappings();
    TestAtRest();
    TestLfo();
    TestSongTime();
    TestRateModulation();
    TestEnvelope();
    TestSampleHold();
    TestMix();
    TestNoAllocation();
    std::printf("torus-classic.modulation: all tests passed (modulation %s)\n", kModulationVersion);
    return 0;
}
