// Tests of the instrument engine (layer 2) and of the streaming adapter
// (layer 3), without VST3: the voice, the controls, the three exciters, the
// resonator's parameters, the reverb, stability, and time in the adapter.
#define TEST_SUPPORT_COUNT_ALLOCATIONS
#include "test_support.h"

#include "engine.h"
#include "engine_bridge.h"
#include "stream_adapter.h"

#include <algorithm>
#include <chrono>
#include <cstring>
#include <functional>
#include <vector>

using namespace elements_synth;
using namespace test_support;

namespace {

constexpr double kRate = 48000.0;
constexpr int kQ = 24;

struct Take {
    std::vector<float> left, right;
};

// Renders `seconds` and appends to the take.
void Render(Engine& engine, Take& take, double seconds) {
    const int quanta = static_cast<int>(seconds * 2000.0 + 0.5);
    float l[Engine::kMaxQuantum], r[Engine::kMaxQuantum];
    for(int q = 0; q < quanta; ++q) {
        engine.Render(l, r);
        for(int i = 0; i < engine.Quantum(); ++i) {
            CHECK(std::isfinite(l[i]) && std::isfinite(r[i]));
            CHECK(std::fabs(l[i]) <= 1.0f && std::fabs(r[i]) <= 1.0f);
            take.left.push_back(l[i]);
            take.right.push_back(r[i]);
        }
    }
}

// A dry setting: no reverb, no spread; the right channel is the resonator.
void SetDry(Engine& engine) {
    engine.JumpControl(Control::Space, 0.0f);
    engine.JumpControl(Control::Velocity, 0.0f); // every note at the nominal level
}

std::size_t At(double seconds, double rate = kRate) {
    return static_cast<std::size_t>(seconds * rate);
}

double Cents(double hz, double reference) {
    return 1200.0 * std::log2(hz / reference);
}

double Fundamental(const std::vector<float>& x, double expected, double rate, double from,
                   double to) {
    double hz = PeakFrequency(x, expected * 0.97, expected * 1.03, expected * 0.001, rate,
                              At(from, rate), At(to, rate));
    return PeakFrequency(x, hz - expected * 0.001, hz + expected * 0.001, expected * 0.00002, rate,
                         At(from, rate), At(to, rate));
}

void TestPrepare() {
    Engine engine;
    CHECK(!engine.Prepared());
    CHECK(!engine.Prepare(44100.0) && !engine.Prepare(0.0) && !engine.Prepared());
    CHECK(engine.Prepare(32000.0) && engine.Quantum() == 16);
    CHECK(engine.Prepare(96000.0) && engine.Quantum() == 48);
    CHECK(engine.Prepare(48000.0) && engine.Quantum() == 24 && engine.SampleRate() == 48000.0);
    CHECK(!engine.Prepare(22050.0) && engine.SampleRate() == 48000.0); // stays as it was
    CHECK(Engine::SupportedRate(48000.0) && !Engine::SupportedRate(44100.0));
    for(unsigned i = 0; i < kControlCount; ++i)
        CHECK(engine.ControlTarget(static_cast<Control>(i)) == static_cast<float>(kControlDefaults[i]));
    // Silence until a key goes down, with every control at its default.
    Take take;
    Render(engine, take, 0.5);
    CHECK(Energy(take.left) == 0.0 && Energy(take.right) == 0.0);
    std::printf("prepare: 48 kHz in quanta of 24, 96 kHz of 48, 32 kHz of 16; other rates refused\n");
}

void TestVoice() {
    Engine engine;
    CHECK(engine.Prepare(kRate));
    float l[Engine::kMaxQuantum], r[Engine::kMaxQuantum];
    const auto step = [&] { engine.Render(l, r); return engine.Gate(); };
    CHECK(!step() && engine.SoundingNote() == -1);

    engine.NoteOn(60, 100);
    CHECK(step() && engine.SoundingNote() == 60 && engine.HeldCount() == 1);
    CHECK(std::fabs(engine.Pitch() - 60.0f) < 1e-6f);
    // A second key while the first is held: the gate closes for one quantum,
    // so that the new note strikes.
    engine.NoteOn(64, 100);
    CHECK(!step() && step() && engine.SoundingNote() == 64 && engine.HeldCount() == 2);
    // Its release hands the pitch back to the key still held, without a strike.
    engine.NoteOff(64);
    CHECK(step() && engine.SoundingNote() == 60 && step());
    // The release of a key that is not the sounding one changes nothing.
    engine.NoteOn(67, 100);
    step();
    step();
    engine.NoteOff(60);
    CHECK(step() && engine.SoundingNote() == 67 && engine.HeldCount() == 1);
    engine.NoteOff(67);
    CHECK(!step() && engine.HeldCount() == 0);
    CHECK(engine.SoundingNote() == 67); // the pitch stays for the release

    // Down and up within one quantum still strikes: one quantum of gate.
    engine.NoteOn(72, 100);
    engine.NoteOff(72);
    CHECK(step() && !step());
    // Two keys within one quantum: one strike, of the later one.
    engine.NoteOn(50, 100);
    engine.NoteOn(52, 100);
    CHECK(step() && engine.SoundingNote() == 52 && step());
    engine.AllNotesOff();
    CHECK(!step() && engine.HeldCount() == 0);

    // Nonsense is ignored.
    engine.NoteOn(128, 100);
    engine.NoteOn(60, 0);
    engine.NoteOn(60, 128);
    engine.NoteOff(200);
    CHECK(!step() && engine.SoundingNote() == 52);

    // More keys than the engine remembers: the oldest are forgotten, none hangs.
    for(unsigned note = 30; note < 30 + Engine::kHeldNotes + 4; ++note)
        engine.NoteOn(note, 90);
    CHECK(engine.HeldCount() == Engine::kHeldNotes);
    for(unsigned note = 30; note < 30 + Engine::kHeldNotes + 4; ++note)
        engine.NoteOff(note);
    step();
    CHECK(!step() && engine.HeldCount() == 0);

    // Velocity as the hardware's STRENGTH.
    CHECK(StrengthFor(127, 0.0) == 0.5 && StrengthFor(1, 0.0) == 0.5);
    CHECK(StrengthFor(127, 1.0) == 1.0 && StrengthFor(64, 1.0) > 0.5 && StrengthFor(63, 1.0) < 0.5);
    CHECK(std::fabs(StrengthFor(127, 0.5) - 0.75) < 1e-12);
    engine.JumpControl(Control::Velocity, 1.0f);
    engine.NoteOn(60, 127);
    step();
    CHECK(engine.Strength() == 1.0f);
    engine.NoteOn(60, 1);
    step();
    step();
    CHECK(std::fabs(engine.Strength() - static_cast<float>(0.5 + (1.0 / 127.0 - 0.5))) < 1e-6f);
    std::printf("voice: last-note priority, a strike per key, fall-back without one, no hanging gate\n");
}

void TestPitch() {
    Engine engine;
    CHECK(engine.Prepare(kRate));
    SetDry(engine);
    engine.JumpControl(Control::Damping, 0.6f);
    const auto played = [&](unsigned note, double expected) {
        engine.Reset();
        SetDry(engine);
        engine.JumpControl(Control::Damping, 0.6f);
        engine.NoteOn(note, 100);
        Take take;
        Render(engine, take, 1.0);
        engine.NoteOff(note);
        return Cents(Fundamental(take.right, expected, kRate, 0.05, 1.0), expected);
    };
    CHECK(std::fabs(played(69, 440.0)) < 1.0);
    CHECK(std::fabs(played(57, 220.0)) < 1.0);
    CHECK(std::fabs(played(81, 880.0)) < 1.0);
    // Coarse and Fine.
    engine.JumpControl(Control::Coarse, static_cast<float>(CoarseNormalized(12)));
    CHECK(std::fabs(played(69, 880.0)) < 1.0);
    engine.JumpControl(Control::Coarse, static_cast<float>(CoarseNormalized(-7)));
    CHECK(std::fabs(played(69, 440.0 * std::pow(2.0, -7.0 / 12.0))) < 1.0);
    engine.JumpControl(Control::Coarse, static_cast<float>(CoarseNormalized(0)));
    engine.JumpControl(Control::Fine, static_cast<float>(FineNormalized(0.5)));
    CHECK(std::fabs(played(69, 440.0 * std::pow(2.0, 0.5 / 12.0))) < 1.0);
    engine.JumpControl(Control::Fine, static_cast<float>(FineNormalized(0.0)));
    CHECK(CoarseSemitones(0.0) == -30 && CoarseSemitones(1.0) == 30 && CoarseSemitones(0.5) == 0);
    for(int semitones = -kCoarseRange; semitones <= kCoarseRange; ++semitones)
        CHECK(CoarseSemitones(CoarseNormalized(semitones)) == semitones);

    // The pitch wheel: a held note moves by the semitones given.
    engine.Reset();
    SetDry(engine);
    engine.JumpControl(Control::Damping, 0.8f);
    engine.NoteOn(69, 100);
    Take take;
    Render(engine, take, 0.5);
    engine.SetPitchBend(2.0f);
    Render(engine, take, 1.0);
    engine.SetPitchBend(-2.0f);
    Render(engine, take, 1.0);
    CHECK(std::fabs(Cents(Fundamental(take.right, 440.0, kRate, 0.05, 0.5), 440.0)) < 1.0);
    const double up = 440.0 * std::pow(2.0, 2.0 / 12.0), down = 440.0 * std::pow(2.0, -2.0 / 12.0);
    CHECK(std::fabs(Cents(Fundamental(take.right, up, kRate, 0.6, 1.5), up)) < 2.0);
    CHECK(std::fabs(Cents(Fundamental(take.right, down, kRate, 1.6, 2.5), down)) < 2.0);
    std::printf("pitch: A4 = 440 Hz within a cent; Coarse, Fine and the wheel move it as stated\n");
}

// The level of a stretch of a take, in dB re full scale.
double Level(const std::vector<float>& x, double from, double to) {
    return Decibel(Rms(x, At(from), At(to)));
}

void TestExciters() {
    Engine engine;
    CHECK(engine.Prepare(kRate));
    const auto play = [&](Control level, bool sustained) {
        engine.Reset();
        SetDry(engine);
        engine.JumpControl(Control::StrikeLevel, 0.0f);
        engine.JumpControl(Control::BowLevel, 0.0f);
        engine.JumpControl(Control::BlowLevel, 0.0f);
        engine.JumpControl(level, 0.8f);
        // 0.9: an envelope that holds while the key is down and lets go
        // quickly; lower settings release over seconds.
        engine.JumpControl(Control::Contour, sustained ? 0.9f : 1.0f);
        engine.JumpControl(Control::Damping, 0.3f);
        Take take;
        engine.NoteOn(57, 100);
        Render(engine, take, 2.0);
        engine.NoteOff(57);
        Render(engine, take, 3.0);
        return take;
    };
    // With every exciter off a key makes no sound at all.
    engine.Reset();
    SetDry(engine);
    engine.JumpControl(Control::StrikeLevel, 0.0f);
    {
        Take take;
        engine.NoteOn(57, 100);
        Render(engine, take, 1.0);
        CHECK(Level(take.right, 0.0, 1.0) < -100.0);
    }
    // Strike: sound at once, decaying while the key is still held.
    const Take strike = play(Control::StrikeLevel, false);
    CHECK(Level(strike.right, 0.0, 0.2) > -45.0);
    CHECK(Level(strike.right, 1.5, 2.0) < Level(strike.right, 0.0, 0.2) - 30.0);
    // Bow and blow: sound as long as the key is held, gone after it.
    const Take bow = play(Control::BowLevel, true);
    CHECK(Level(bow.right, 1.0, 2.0) > -40.0);
    CHECK(Level(bow.right, 4.0, 5.0) < Level(bow.right, 1.0, 2.0) - 40.0);
    const Take blow = play(Control::BlowLevel, true);
    CHECK(Level(blow.right, 1.0, 2.0) > -45.0);
    CHECK(Level(blow.right, 4.0, 5.0) < Level(blow.right, 1.0, 2.0) - 40.0);
    // Three different sounds: the bow drives the low modes into a steady
    // tone, the blown noise is spread over the spectrum.
    const double a = ToneAmplitude(bow.right, 220.0, kRate, At(1.0), At(2.0)) / Rms(bow.right, At(1.0), At(2.0));
    const double b = ToneAmplitude(blow.right, 220.0, kRate, At(1.0), At(2.0)) / Rms(blow.right, At(1.0), At(2.0));
    CHECK(a > 0.0 && b > 0.0 && std::fabs(Decibel(a) - Decibel(b)) > 1.0);
    // At SPACE 0 both outputs carry the sound. The hardware has the bare
    // exciter signal on the left one there; the instrument does not.
    CHECK(strike.left == strike.right && bow.left == bow.right && blow.left == blow.right);
    std::printf("exciters: strike %.1f dB at the attack, bow %.1f dB and blow %.1f dB while held; "
                "each silent again after the release\n",
                Level(strike.right, 0.0, 0.2), Level(bow.right, 1.0, 2.0), Level(blow.right, 1.0, 2.0));
}

// Share of the energy above `hz`.
double HighShare(const std::vector<float>& x, double hz) {
    // A one-pole high-pass is enough to tell bright from dull.
    const double k = std::exp(-2.0 * kPi * hz / kRate);
    double low = 0.0, high_energy = 0.0, total = 0.0;
    for(const float sample : x) {
        low = k * low + (1.0 - k) * sample;
        const double high = sample - low;
        high_energy += high * high;
        total += static_cast<double>(sample) * sample;
    }
    return high_energy / total;
}

void TestResonatorParameters() {
    Engine engine;
    CHECK(engine.Prepare(kRate));
    const auto strike = [&](const std::function<void()>& set, double seconds = 2.0) {
        engine.Reset();
        SetDry(engine);
        set();
        Take take;
        engine.NoteOn(57, 100);
        Render(engine, take, 0.02);
        engine.NoteOff(57);
        Render(engine, take, seconds);
        return take.right;
    };
    // Brightness: more of the sound above 3 kHz.
    const auto dull = strike([&] { engine.JumpControl(Control::Brightness, 0.1f); });
    const auto bright = strike([&] { engine.JumpControl(Control::Brightness, 0.9f); });
    CHECK(HighShare(bright, 3000.0) > 4.0 * HighShare(dull, 3000.0));
    // Damping: a higher value rings longer (the hardware's sense).
    const auto short_one = strike([&] { engine.JumpControl(Control::Damping, 0.2f); }, 6.0);
    const auto long_one = strike([&] { engine.JumpControl(Control::Damping, 0.7f); }, 6.0);
    const double late_short = Decibel(Rms(short_one, At(1.5), At(2.0)));
    const double late_long = Decibel(Rms(long_one, At(1.5), At(2.0)));
    CHECK(late_long > late_short + 30.0);
    // Geometry: the partials move. At 0.3 they are harmonic, above stretched.
    const auto harmonic = strike([&] {
        engine.JumpControl(Control::Geometry, 0.3f);
        engine.JumpControl(Control::Damping, 0.6f);
    });
    const auto stretched = strike([&] {
        engine.JumpControl(Control::Geometry, 0.6f);
        engine.JumpControl(Control::Damping, 0.6f);
    });
    const double second_harmonic = PeakFrequency(harmonic, 400.0, 520.0, 0.5, kRate, At(0.05), At(1.0));
    const double second_stretched = PeakFrequency(stretched, 400.0, 520.0, 0.5, kRate, At(0.05), At(1.0));
    CHECK(std::fabs(Cents(second_harmonic, 440.0)) < 5.0);
    CHECK(Cents(second_stretched, 440.0) > 20.0);
    // Position: where the structure is excited decides which partials sound.
    // In the middle the even ones are missing.
    const auto edge = strike([&] {
        engine.JumpControl(Control::Geometry, 0.3f);
        engine.JumpControl(Control::Position, 0.1f);
        engine.JumpControl(Control::Damping, 0.6f);
    });
    const auto middle = strike([&] {
        engine.JumpControl(Control::Geometry, 0.3f);
        engine.JumpControl(Control::Position, 0.5f);
        engine.JumpControl(Control::Damping, 0.6f);
    });
    const auto ratio = [&](const std::vector<float>& x) {
        return Decibel(ToneAmplitude(x, 440.0, kRate, At(0.05), At(0.5))
                       / ToneAmplitude(x, 220.0, kRate, At(0.05), At(0.5)));
    };
    CHECK(ratio(edge) > ratio(middle) + 15.0);
    std::printf("resonator: Brightness, Damping, Geometry and Position change the sound as the "
                "hardware's manual says (second partial at Position 0.5: %.1f dB against %.1f dB "
                "at 0.1)\n",
                ratio(middle), ratio(edge));
}

double Correlation(const std::vector<float>& a, const std::vector<float>& b, std::size_t from,
                   std::size_t to) {
    double ab = 0.0, aa = 0.0, bb = 0.0;
    for(std::size_t i = from; i < to; ++i) {
        ab += static_cast<double>(a[i]) * b[i];
        aa += static_cast<double>(a[i]) * a[i];
        bb += static_cast<double>(b[i]) * b[i];
    }
    return ab / std::sqrt(aa * bb);
}

void TestSpace() {
    Engine engine;
    CHECK(engine.Prepare(kRate));
    const auto strike = [&](float space, bool freeze, double seconds) {
        engine.Reset();
        engine.JumpControl(Control::Freeze, 0.0f); // a take before may have left it on
        engine.JumpControl(Control::Velocity, 0.0f);
        engine.JumpControl(Control::Space, space);
        engine.JumpControl(Control::Damping, 0.1f); // a short resonator: what lasts is the room
        Take take;
        engine.NoteOn(60, 100);
        Render(engine, take, 0.05);
        engine.NoteOff(60);
        if(freeze)
            engine.SetControl(Control::Freeze, 1.0f);
        Render(engine, take, seconds);
        return take;
    };
    const Take dry = strike(0.0f, false, 3.0);
    const Take wet = strike(0.9f, false, 3.0);
    // Without reverb the sound is gone after a second; with it a tail remains.
    CHECK(Level(dry.right, 1.0, 1.5) < -90.0);
    CHECK(Level(wet.right, 1.0, 1.5) > Level(dry.right, 1.0, 1.5) + 30.0);
    CHECK(Level(wet.left, 1.0, 1.5) > Level(dry.left, 1.0, 1.5) + 30.0);
    // The tail decays, and the two channels are two different signals.
    CHECK(Level(wet.right, 2.5, 3.0) < Level(wet.right, 1.0, 1.5) - 10.0);
    CHECK(std::fabs(Correlation(wet.left, wet.right, At(0.5), At(1.5))) < 0.9);
    // Frozen, the reverb keeps what it holds.
    const Take frozen = strike(0.9f, true, 8.0);
    CHECK(Level(frozen.right, 7.0, 8.0) > Level(frozen.right, 2.0, 3.0) - 3.0);
    CHECK(Level(frozen.right, 7.0, 8.0) > -70.0);
    CHECK(Peak(frozen.right) <= 1.0f && Peak(frozen.left) <= 1.0f);
    // Up to 0.1 the sound is dry and the same on both channels, sample for
    // sample, and the right channel does not change on the way. Above, the
    // channels differ but stay balanced: the sound is never on one side.
    const Take edge = strike(0.1f, false, 1.0);
    for(const float space : {0.0f, 0.03f, 0.05f, 0.08f}) {
        const Take take = strike(space, false, 1.0);
        CHECK(take.left == take.right && take.right == edge.right);
    }
    CHECK(edge.left == edge.right && Level(edge.left, 0.0, 0.2) > -45.0);
    double worst_balance = 0.0;
    for(const float space : {0.15f, 0.3f, 0.5f, 0.6f, 0.8f, 1.0f}) {
        const Take take = strike(space, false, 1.0);
        CHECK(take.left != take.right);
        const double balance = Level(take.left, 0.0, 0.5) - Level(take.right, 0.0, 0.5);
        if(std::fabs(balance) > std::fabs(worst_balance))
            worst_balance = balance;
        std::printf("space %.2f: left %.1f dB, right %.1f dB\n", space,
                    Level(take.left, 0.0, 0.5), Level(take.right, 0.0, 0.5));
    }
    CHECK(std::fabs(worst_balance) < 3.0);
    // Gliding down through 0.1 while a note sounds leaves no step behind:
    // once the control has settled, the channels are equal again.
    {
        engine.Reset();
        engine.JumpControl(Control::Space, 0.5f);
        engine.JumpControl(Control::Damping, 0.9f);
        Take take;
        engine.NoteOn(60, 100);
        Render(engine, take, 0.1);
        engine.SetControl(Control::Space, 0.0f);
        Render(engine, take, 1.0);
        CHECK(Energy(take.right, At(0.6)) > 0.0);
        for(std::size_t i = At(0.6); i < take.left.size(); ++i)
            CHECK(take.left[i] == take.right[i]);
    }
    std::printf("space: tail at 1 s %.1f dB with reverb, %.1f dB without; channels correlate "
                "%.2f; frozen it holds (%.1f dB after 7 s)\n",
                Level(wet.right, 1.0, 1.5), Level(dry.right, 1.0, 1.5),
                Correlation(wet.left, wet.right, At(0.5), At(1.5)), Level(frozen.right, 7.0, 8.0));
}

void TestSmoothingAndVolume() {
    Engine engine;
    CHECK(engine.Prepare(kRate));
    // A sustained sound; then the volume goes to nothing: a ramp, no step.
    engine.JumpControl(Control::StrikeLevel, 0.0f);
    engine.JumpControl(Control::BlowLevel, 0.8f);
    engine.JumpControl(Control::Contour, 0.5f);
    engine.JumpControl(Control::Space, 0.0f);
    engine.NoteOn(57, 100);
    Take take;
    Render(engine, take, 1.0);
    const double before = Level(take.left, 0.5, 1.0);
    engine.SetControl(Control::Volume, 0.0f);
    Render(engine, take, 0.004);
    CHECK(Rms(take.left, At(1.0), At(1.004)) > 0.0); // still fading
    Render(engine, take, 0.5);
    CHECK(Energy(take.left, At(1.01)) == 0.0 && Energy(take.right, At(1.01)) == 0.0);
    CHECK(before > -50.0);
    // Jumping sets it at once.
    engine.JumpControl(Control::Volume, 1.0f);
    Render(engine, take, 0.1);
    CHECK(Level(take.left, 1.52, 1.6) > before - 6.0);

    // A pot glides to its target as the hardware's do: 1 % of the way per
    // quantum, so about half way after 69 quanta.
    engine.Reset();
    engine.JumpControl(Control::Brightness, 0.0f);
    engine.SetControl(Control::Brightness, 1.0f);
    CHECK(engine.ControlTarget(Control::Brightness) == 1.0f);
    CHECK(std::fabs(1.0 - std::pow(1.0 - Engine::kPotSmoothing, 69.0) - 0.5) < 0.01);
    // Values outside 0..1 are pulled in; NaN becomes 0.
    engine.SetControl(Control::Space, 7.0f);
    CHECK(engine.ControlTarget(Control::Space) == 1.0f);
    engine.SetControl(Control::Space, std::nanf(""));
    CHECK(engine.ControlTarget(Control::Space) == 0.0f);
    std::printf("controls: the volume ramps over %d quanta, the pots glide like the hardware's\n",
                Engine::kVolumeRampQuanta);
}

void TestStability(double rate) {
    Engine engine;
    CHECK(engine.Prepare(rate));
    Lcg random(rate == 48000.0 ? 4801u : 9601u);
    float l[Engine::kMaxQuantum], r[Engine::kMaxQuantum];
    float peak = 0.0f;
    // An unoptimized build is some twenty times slower: it plays for less long.
#ifdef _DEBUG
    const int seconds = 6;
#else
    const int seconds = 90;
#endif
    const int quanta = 2000 * seconds; // everything at once
    for(int q = 0; q < quanta; ++q) {
        const std::uint32_t what = random.Below(400);
        if(what < 6)
            engine.NoteOn(random.Below(128), 1 + random.Below(127));
        else if(what < 10)
            engine.NoteOff(random.Below(128));
        else if(what < 11)
            engine.AllNotesOff();
        else if(what < 20)
            engine.SetControl(static_cast<Control>(random.Below(kControlCount)), random.Unit());
        else if(what < 22)
            engine.JumpControl(static_cast<Control>(random.Below(kControlCount)), random.Unit());
        else if(what < 24)
            engine.SetPitchBend(4.0f * random.Unit() - 2.0f);
        engine.Render(l, r);
        for(int i = 0; i < engine.Quantum(); ++i) {
            CHECK(std::isfinite(l[i]) && std::isfinite(r[i]));
            peak = std::fmax(peak, std::fmax(std::fabs(l[i]), std::fabs(r[i])));
        }
    }
    CHECK(peak <= 1.0f && peak > 0.05f);
    CHECK(engine.RestartCount() == 0); // the guard never had to act
    // Everything let go, the reverb not frozen: the sound dies away.
    engine.AllNotesOff();
    engine.SetControl(Control::Freeze, 0.0f);
    engine.SetControl(Control::Space, 0.3f);
    engine.SetControl(Control::Damping, 0.3f);
    engine.SetControl(Control::Volume, 1.0f);
    double last = 0.0;
    for(int q = 0; q < 2000 * 30; ++q) {
        engine.Render(l, r);
        if(q >= 2000 * 29) // the last second
            for(int i = 0; i < engine.Quantum(); ++i)
                last = std::fmax(last, std::fmax(std::fabs(l[i]), std::fabs(r[i])));
    }
    CHECK(!engine.Gate() && engine.HeldCount() == 0);
    CHECK(last < 1e-4); // below -80 dB: no note hangs
    std::printf("stability at %.0f kHz: %d s of random notes and controls, peak %.3f, no "
                "non-finite sample, silent 30 s after the last release (%.1e)\n",
                rate / 1000.0, seconds, peak, last);
}

// Hertz of a MIDI note.
double NoteHz(int note) {
    return 440.0 * std::pow(2.0, (note - 69) / 12.0);
}

// Level in dB of the partial at a note's fundamental.
double ToneLevel(const std::vector<float>& x, int note, double from, double to) {
    double amplitude = 0.0;
    const double hz = NoteHz(note);
    PeakFrequency(x, hz * 0.99, hz * 1.01, hz * 0.0005, kRate, At(from), At(to), &amplitude);
    return Decibel(amplitude);
}

void TestPolyphony() {
    float l[Engine::kMaxQuantum], r[Engine::kMaxQuantum];
    // One voice at the start; the number is clamped and survives Reset().
    {
        Engine engine;
        CHECK(engine.Polyphony() == 1);
        CHECK(engine.Prepare(kRate));
        engine.SetPolyphony(0);
        CHECK(engine.Polyphony() == 1);
        engine.SetPolyphony(99);
        CHECK(engine.Polyphony() == Engine::kMaxVoices);
        engine.SetPolyphony(8);
        engine.Reset();
        CHECK(engine.Polyphony() == 8 && engine.ActiveVoices() == 0);
        engine.Render(l, r);
        CHECK(engine.ActiveVoices() == 1); // the first voice always runs
    }

    // One key played with sixteen voices is the monophonic instrument, sample
    // for sample: the key keeps its voice, and the others are not computed.
    {
        Engine mono, many;
        CHECK(mono.Prepare(kRate) && many.Prepare(kRate));
        many.SetPolyphony(16);
        Take a, b;
        for(Engine* engine : {&mono, &many}) {
            Take& take = engine == &mono ? a : b;
            engine->JumpControl(Control::BowLevel, 0.5f);
            engine->JumpControl(Control::BlowLevel, 0.4f);
            engine->JumpControl(Control::Space, 0.7f);
            for(int strike = 0; strike < 6; ++strike) {
                engine->NoteOn(57, 60 + 10 * static_cast<unsigned>(strike));
                Render(*engine, take, 0.15);
                CHECK(engine->ActiveVoices() == 1 && engine->HeldCount() == 1);
                if(strike % 2 == 0) {
                    engine->NoteOff(57);
                    Render(*engine, take, 0.1);
                    CHECK(engine->HeldCount() == 0);
                }
                engine->SetControl(Control::Geometry, 0.1f * static_cast<float>(strike));
                engine->SetPitchBend(0.3f * static_cast<float>(strike));
            }
        }
        CHECK(a.left == b.left && a.right == b.right && Energy(a.right) > 1e-3);
    }

    // A chord: every key has its voice, and letting one go lets only it go.
    {
        Engine engine;
        CHECK(engine.Prepare(kRate));
        engine.SetPolyphony(4);
        SetDry(engine);
        engine.JumpControl(Control::StrikeLevel, 0.0f);
        engine.JumpControl(Control::BowLevel, 0.9f);
        engine.JumpControl(Control::Contour, 0.6f);
        engine.JumpControl(Control::Damping, 0.6f);
        Take take;
        engine.NoteOn(48, 100);
        engine.NoteOn(55, 100);
        engine.NoteOn(64, 100);
        Render(engine, take, 2.0);
        CHECK(engine.ActiveVoices() == 3 && engine.HeldCount() == 3 && engine.Gate());
        CHECK(engine.SoundingNote() == 64);
        const double low = ToneLevel(take.right, 48, 1.0, 2.0);
        const double mid = ToneLevel(take.right, 55, 1.0, 2.0);
        const double high = ToneLevel(take.right, 64, 1.0, 2.0);
        const double none = ToneLevel(take.right, 59, 1.0, 2.0); // not played
        CHECK(low > none + 20.0 && mid > none + 20.0 && high > none + 20.0);
        engine.NoteOff(55);
        engine.NoteOff(70); // a key that is not down
        Render(engine, take, 3.0);
        CHECK(engine.HeldCount() == 2 && engine.Gate());
        const double mid_after = ToneLevel(take.right, 55, 4.0, 5.0);
        CHECK(mid_after < mid - 20.0);
        // The bow of the keys still held goes on swelling.
        const double low_after = ToneLevel(take.right, 48, 4.0, 5.0);
        const double high_after = ToneLevel(take.right, 64, 4.0, 5.0);
        CHECK(low_after > low - 3.0 && high_after > high - 3.0);
        std::printf("polyphony: a bowed chord of three, fundamentals %.1f / %.1f / %.1f dB (an "
                    "unplayed note in between %.1f dB); 3 s after the middle key went up: %.1f / "
                    "%.1f / %.1f dB\n",
                    low, mid, high, none, low_after, mid_after, high_after);
        // The same key again strikes its own voice: no fourth one starts.
        engine.NoteOn(55, 100);
        Render(engine, take, 0.1);
        CHECK(engine.ActiveVoices() == 3 && engine.HeldCount() == 3);
        engine.AllNotesOff();
        Render(engine, take, 0.01);
        CHECK(engine.HeldCount() == 0 && !engine.Gate());
    }

    // Which voice a key gets.
    {
        Engine engine;
        CHECK(engine.Prepare(kRate));
        engine.SetPolyphony(2);
        const auto step = [&] { engine.Render(l, r); };
        // A voice whose key is up is taken before one that is held.
        engine.NoteOn(60, 100);
        step();
        engine.NoteOff(60);
        step();
        engine.NoteOn(64, 100); // the voice at rest
        step();
        engine.NoteOn(67, 100); // the voice of 60, let go
        step();
        step();
        CHECK(engine.ActiveVoices() == 2 && engine.HeldCount() == 2 && engine.SoundingNote() == 67);
        // Both keys down, a third: the one struck longest ago, 64, gives way,
        // with one quantum of closed gate so that the new key strikes.
        engine.NoteOn(72, 100);
        CHECK(engine.HeldCount() == 2);
        step();
        step();
        CHECK(engine.ActiveVoices() == 2 && engine.SoundingNote() == 72 && engine.Gate());
        engine.NoteOff(64); // its voice is gone: nothing happens
        step();
        CHECK(engine.HeldCount() == 2);
        engine.NoteOff(67);
        step();
        CHECK(engine.HeldCount() == 1 && engine.Gate());
        engine.NoteOff(72);
        step();
        CHECK(engine.HeldCount() == 0 && !engine.Gate());
        // Down and up within one quantum still strikes.
        engine.NoteOn(50, 100);
        engine.NoteOff(50);
        step();
        CHECK(engine.Gate());
        step();
        CHECK(!engine.Gate());
    }

    // A voice whose sound has died away goes back to rest and is then what
    // it was at the start: a key struck on it sounds as on a voice never
    // used, sample for sample.
    {
        Engine used, fresh;
        CHECK(used.Prepare(kRate) && fresh.Prepare(kRate));
        int quanta = 0;
        for(Engine* engine : {&used, &fresh}) {
            engine->SetPolyphony(4);
            SetDry(*engine);
            engine->JumpControl(Control::BowLevel, 0.6f);
            engine->NoteOn(45, 100); // the first voice, held throughout
        }
        used.NoteOn(52, 110);
        used.NoteOn(59, 90);
        for(int q = 0; q < 200; ++q)
            used.Render(l, r);
        CHECK(used.ActiveVoices() == 3);
        used.NoteOff(52);
        used.NoteOff(59);
        quanta = 200;
        while(used.ActiveVoices() > 1 && quanta < 2000 * 120) {
            used.Render(l, r);
            ++quanta;
        }
        CHECK(used.ActiveVoices() == 1);
        for(int q = 0; q < quanta; ++q)
            fresh.Render(l, r);
        Take a, b;
        used.NoteOn(52, 110);
        fresh.NoteOn(52, 110);
        Render(used, a, 0.5);
        Render(fresh, b, 0.5);
        CHECK(a.left == b.left && a.right == b.right && used.ActiveVoices() == 2);
        std::printf("polyphony: two voices let go are at rest after %.1f s (below -180 dBFS for "
                    "one second); a voice at rest plays like one never used, sample for sample\n",
                    quanta / 2000.0);
    }

    // A voice struck for the first time strikes like one that has been
    // running: the same key on the first voice and on a second one, which
    // was at rest, in two engines. (The DSP glides its STRENGTH over the
    // first block; a voice at rest is given one idle block first.)
    for(const unsigned velocity : {20u, 64u, 127u}) {
        Engine first, second;
        CHECK(first.Prepare(kRate) && second.Prepare(kRate));
        Take a, b;
        for(Engine* engine : {&first, &second}) {
            engine->SetPolyphony(2);
            SetDry(*engine);
            engine->JumpControl(Control::Velocity, 1.0f);
            engine->JumpControl(Control::StrikeMallet, 0.55f);
        }
        second.NoteOn(96, 1); // takes the first voice, far away and faint
        Render(first, a, 0.05);
        Render(second, b, 0.05);
        first.NoteOn(60, velocity);
        second.NoteOn(60, velocity);
        Render(first, a, 0.3);
        Render(second, b, 0.3);
        CHECK(first.ActiveVoices() == 1 && second.ActiveVoices() == 2);
        const double warm = ToneLevel(a.right, 60, 0.06, 0.3);
        const double cold = ToneLevel(b.right, 60, 0.06, 0.3);
        std::printf("polyphony: velocity %3u, fundamental on the running voice %.2f dB, on a "
                    "voice from rest %.2f dB\n", velocity, warm, cold);
        CHECK(std::fabs(warm - cold) < 0.5);
    }

    // Fewer voices: those that stay play on untouched, the others fade out.
    {
        Engine engine;
        CHECK(engine.Prepare(kRate));
        Take take;
        engine.SetPolyphony(8);
        engine.JumpControl(Control::BowLevel, 0.8f);
        engine.JumpControl(Control::Space, 0.5f);
        for(unsigned key = 0; key < 5; ++key)
            engine.NoteOn(48 + 5 * key, 100);
        Render(engine, take, 1.0);
        CHECK(engine.ActiveVoices() == 5 && engine.HeldCount() == 5);
        float before = 0.0f;
        for(std::size_t i = At(0.5) + 1; i < take.right.size(); ++i)
            before = std::fmax(before, std::fabs(take.right[i] - take.right[i - 1]));
        const std::size_t change = take.right.size();
        engine.SetPolyphony(2);
        CHECK(engine.HeldCount() == 2);
        Render(engine, take, 0.004);
        CHECK(engine.ActiveVoices() == 5); // fading
        Render(engine, take, 0.0005);
        CHECK(engine.ActiveVoices() == 2 && engine.HeldCount() == 2 && engine.Gate());
        float during = 0.0f;
        for(std::size_t i = change; i < take.right.size(); ++i)
            during = std::fmax(during, std::fabs(take.right[i] - take.right[i - 1]));
        CHECK(during < 2.0f * before); // no step: a fade, not a cut
        // The two that stay are what two voices alone would have played.
        Render(engine, take, 0.5);
        Take two;
        Engine pair;
        CHECK(pair.Prepare(kRate));
        pair.SetPolyphony(2);
        pair.JumpControl(Control::BowLevel, 0.8f);
        pair.JumpControl(Control::Space, 0.5f);
        pair.NoteOn(48, 100);
        pair.NoteOn(53, 100);
        Render(pair, two, static_cast<double>(take.right.size()) / kRate);
        CHECK(two.right.size() == take.right.size());
        bool equal = true;
        for(std::size_t i = take.right.size() - At(0.4); i < take.right.size(); ++i)
            equal = equal && take.right[i] == two.right[i] && take.left[i] == two.left[i];
        CHECK(equal);

        // Down to one voice: the first voice keeps its key, which then is
        // the one key held, and lets go of it like any key.
        engine.SetPolyphony(1);
        CHECK(engine.HeldCount() == 1 && engine.SoundingNote() == 48);
        Render(engine, take, 0.01);
        CHECK(engine.ActiveVoices() == 1 && engine.Gate());
        engine.NoteOff(53); // was the second voice's
        engine.Render(l, r);
        CHECK(engine.Gate());
        engine.NoteOff(48);
        engine.Render(l, r);
        CHECK(!engine.Gate() && engine.HeldCount() == 0);

        // And up again: a key held with one voice stays held.
        engine.NoteOn(50, 100);
        engine.NoteOn(57, 100); // last-note priority: 57 sounds
        engine.Render(l, r);
        engine.Render(l, r);
        engine.SetPolyphony(4);
        CHECK(engine.HeldCount() == 1 && engine.SoundingNote() == 57);
        engine.NoteOn(62, 100);
        engine.Render(l, r);
        CHECK(engine.ActiveVoices() == 2 && engine.HeldCount() == 2);
        engine.NoteOff(50); // forgotten with the change
        engine.Render(l, r);
        CHECK(engine.HeldCount() == 2);
        engine.NoteOff(57);
        engine.NoteOff(62);
        engine.Render(l, r);
        CHECK(engine.HeldCount() == 0 && !engine.Gate());
        std::printf("polyphony: from 8 voices to 2 the other three fade out within 4 ms (largest "
                    "step %.4f, before %.4f) and the two that stay play on sample for sample; "
                    "keys survive the change to one voice and back\n",
                    during, before);
    }

    // Loud chords: the sum goes through the output stage like one voice.
    for(const int voices : {1, 4, 8, 16}) {
        Engine engine;
        CHECK(engine.Prepare(kRate));
        engine.SetPolyphony(voices);
        engine.JumpControl(Control::Velocity, 1.0f);
        Take take;
        for(int key = 0; key < voices; ++key)
            engine.NoteOn(static_cast<unsigned>(40 + 3 * key), 127);
        Render(engine, take, 1.0); // checks every sample: finite, within full scale
        CHECK(engine.ActiveVoices() == voices && engine.RestartCount() == 0);
        std::size_t limited = 0;
        for(const float x : take.right)
            limited += std::fabs(x) > 0.7f ? 1 : 0;
        std::printf("polyphony: %2d keys at full velocity, default sound: peak %.3f, level %.1f dB, "
                    "%.2f %% of the samples above 0.7\n",
                    voices, Peak(take.right), Decibel(Rms(take.right)),
                    100.0 * static_cast<double>(limited) / static_cast<double>(take.right.size()));
    }

    // Nothing allocates: striking, stealing, changing the number, a voice
    // going back to rest, the guard.
    {
        Engine engine;
        CHECK(engine.Prepare(kRate));
        SetDry(engine);
        engine.JumpControl(Control::Damping, 1.0f);
        const AllocationProbe probe;
        engine.SetPolyphony(16);
        Lcg random(77);
        int most = 0;
        for(int q = 0; q < 2000 * 4; ++q) {
            const std::uint32_t what = random.Below(40);
            if(what < 6)
                engine.NoteOn(36 + random.Below(48), 1 + random.Below(127));
            else if(what < 10)
                engine.NoteOff(36 + random.Below(48));
            else if(what == 10 && q % 7 == 0)
                engine.SetPolyphony(1 << random.Below(5));
            engine.Render(l, r);
            most = std::max(most, engine.ActiveVoices());
        }
        CHECK(most == Engine::kMaxVoices);
        engine.SetPolyphony(16);
        for(unsigned key = 0; key < 16; ++key)
            engine.NoteOn(40 + key, 100);
        engine.Render(l, r);
        engine.InjectFaultForTest();
        engine.Render(l, r);
        // Every key is up. The voices the guard did not have to restart had
        // their gates open in this quantum and see them closed in the next.
        CHECK(engine.RestartCount() == 1 && engine.HeldCount() == 0 && engine.Gate());
        engine.Render(l, r);
        CHECK(!engine.Gate());
        engine.Reset();
        CHECK(probe.Count() == 0);

        // What it costs to put sixteen voices back to the start at once.
        for(unsigned key = 0; key < 16; ++key)
            engine.NoteOn(40 + key, 100);
        engine.Render(l, r);
        const auto start = std::chrono::steady_clock::now();
        engine.Reset();
        const double spent =
            std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
        std::printf("polyphony: no allocation after Prepare(); starting a voice's DSP afresh "
                    "takes %.1f us (16 voices at once: %.0f us; one quantum lasts 500 us)\n",
                    1e6 * spent / 16.0, 1e6 * spent);
    }
}

// Which key a note is (EL-R09): two notes of one pitch are two keys if the
// host numbers them or plays them on two channels. Letting one go leaves the
// other, with one voice and with more.
void TestNoteKeys() {
    float l[Engine::kMaxQuantum], r[Engine::kMaxQuantum];
    for(const int voices : {1, 2}) {
        Engine engine;
        CHECK(engine.Prepare(kRate));
        engine.SetPolyphony(voices);
        const auto step = [&] { engine.Render(l, r); };
        // Numbered by the host.
        engine.NoteOn(60, 100, NoteKey{11, 0});
        step();
        step();
        engine.NoteOn(60, 100, NoteKey{12, 0});
        step();
        step();
        CHECK(engine.HeldCount() == 2 && engine.ActiveVoices() == voices && engine.Gate());
        engine.NoteOff(60, NoteKey{11, 0});
        step();
        CHECK(engine.HeldCount() == 1 && engine.Gate());
        engine.NoteOff(60, NoteKey{11, 0}); // up already
        engine.NoteOff(60, NoteKey{13, 0}); // never down
        engine.NoteOff(60, NoteKey{-1, 3}); // no number, and nothing on that channel
        step();
        CHECK(engine.HeldCount() == 1 && engine.Gate());
        engine.NoteOff(60, NoteKey{12, 0});
        step();
        CHECK(engine.HeldCount() == 0 && !engine.Gate());

        // Without numbers the channel tells them apart.
        engine.NoteOn(62, 100, NoteKey{-1, 0});
        engine.NoteOn(62, 100, NoteKey{-1, 1});
        step();
        step();
        CHECK(engine.HeldCount() == 2 && engine.ActiveVoices() == voices && engine.Gate());
        engine.NoteOff(62, NoteKey{-1, 0});
        step();
        CHECK(engine.HeldCount() == 1 && engine.Gate());
        engine.NoteOff(62, NoteKey{-1, 5}); // another channel's
        step();
        CHECK(engine.HeldCount() == 1 && engine.Gate());
        engine.NoteOff(62, NoteKey{-1, 1});
        step();
        CHECK(engine.HeldCount() == 0 && !engine.Gate());

        // A release without a number for notes that have one: the older one
        // first, and nothing hangs.
        engine.NoteOn(64, 100, NoteKey{21, 0});
        step();
        engine.NoteOn(64, 100, NoteKey{22, 0});
        step();
        step();
        CHECK(engine.HeldCount() == 2);
        engine.NoteOff(64);
        step();
        CHECK(engine.HeldCount() == 1 && engine.Gate());
        engine.NoteOff(64, NoteKey{21, 0}); // that was the one: up already
        step();
        CHECK(engine.HeldCount() == 1 && engine.Gate());
        engine.NoteOff(64);
        step();
        CHECK(engine.HeldCount() == 0 && !engine.Gate());

        // Negative numbers are numbers too, all but -1: VST3 keeps -10000 to
        // -1000 for notes that a plug-in makes up (EL-R13).
        engine.NoteOn(65, 100, NoteKey{-1000, 0});
        step();
        step();
        engine.NoteOn(65, 100, NoteKey{-1001, 0});
        step();
        step();
        CHECK(engine.HeldCount() == 2 && engine.ActiveVoices() == voices && engine.Gate());
        engine.NoteOff(65, NoteKey{-1000, 0});
        step();
        CHECK(engine.HeldCount() == 1 && engine.Gate());
        engine.NoteOff(65, NoteKey{-1000, 0}); // up already
        engine.NoteOff(65, NoteKey{-2, 0});    // never down
        step();
        CHECK(engine.HeldCount() == 1 && engine.Gate());
        engine.NoteOff(65, NoteKey{-1001, 0});
        step();
        CHECK(engine.HeldCount() == 0 && !engine.Gate());
        // And a release without a number finds such a note as well.
        engine.NoteOn(65, 100, NoteKey{-5000, 0});
        step();
        step();
        engine.NoteOff(65, NoteKey{NoteKey::kNoId, 0});
        step();
        CHECK(engine.HeldCount() == 0 && !engine.Gate());
    }

    // A new note of a pitch whose voice is free strikes that voice again, as
    // a key struck twice does: a host that numbers its notes plays the same
    // resonators as one that does not.
    {
        Engine engine;
        CHECK(engine.Prepare(kRate));
        engine.SetPolyphony(4);
        const auto step = [&] { engine.Render(l, r); };
        engine.NoteOn(60, 100, NoteKey{1, 0});
        engine.NoteOn(67, 100, NoteKey{2, 0});
        step();
        engine.NoteOff(67, NoteKey{2, 0});
        engine.NoteOff(60, NoteKey{1, 0});
        step();
        engine.NoteOn(67, 100, NoteKey{3, 0});
        engine.NoteOn(60, 100, NoteKey{4, 0});
        step();
        step();
        CHECK(engine.ActiveVoices() == 2 && engine.HeldCount() == 2);
        // While the first is held, a second one of the pitch gets its own.
        engine.NoteOn(60, 100, NoteKey{5, 0});
        step();
        step();
        CHECK(engine.ActiveVoices() == 3 && engine.HeldCount() == 3);
    }
    std::printf("keys: two notes of one pitch, numbered by the host (negative numbers included) or "
                "on two channels, are let go one by one, with one voice and with more\n");
}

// A key that lost its voice while it was down keeps its release (EL-R14): a
// host that numbers its notes but lets them go without the number must not
// end, with the release of the note that is silent already, the one of the
// same pitch that still sounds.
void TestReleaseOfKeysWithoutVoice() {
    float l[Engine::kMaxQuantum], r[Engine::kMaxQuantum];
    // Its voice was taken by another key. The release comes without the
    // number, or with it.
    for(const bool numbered : {false, true}) {
        Engine engine;
        CHECK(engine.Prepare(kRate));
        engine.SetPolyphony(2);
        const auto step = [&] { engine.Render(l, r); };
        engine.NoteOn(60, 100, NoteKey{11, 0});
        step();
        engine.NoteOn(60, 100, NoteKey{12, 0});
        step();
        engine.NoteOn(67, 100, NoteKey{13, 0}); // takes the voice of 11
        step();
        step();
        CHECK(engine.HeldCount() == 2 && engine.SoundingNote() == 67);
        engine.NoteOff(60, numbered ? NoteKey{11, 0} : NoteKey{}); // that of 11
        step();
        CHECK(engine.HeldCount() == 2 && engine.Gate());
        engine.NoteOff(60, NoteKey{11, 0}); // up already
        step();
        CHECK(engine.HeldCount() == 2);
        engine.NoteOff(60); // now that of 12
        step();
        CHECK(engine.HeldCount() == 1 && engine.Gate());
        engine.NoteOff(60); // no such key left
        engine.NoteOff(67);
        step();
        CHECK(engine.HeldCount() == 0 && !engine.Gate());
        // The key down again and up again: nothing of the first press is left.
        engine.NoteOn(60, 100, NoteKey{11, 0});
        step();
        step();
        engine.NoteOff(60);
        step();
        CHECK(engine.HeldCount() == 0 && !engine.Gate());
    }

    // With one voice: the seventeenth key pushes the oldest off the list.
    {
        Engine engine;
        CHECK(engine.Prepare(kRate));
        const auto step = [&] { engine.Render(l, r); };
        engine.NoteOn(60, 100, NoteKey{1, 0});
        for(int i = 1; i < Engine::kHeldNotes; ++i)
            engine.NoteOn(60u + static_cast<unsigned>(i), 100, NoteKey{1 + i, 0});
        engine.NoteOn(60, 100, NoteKey{40, 0});
        step();
        step();
        CHECK(engine.HeldCount() == Engine::kHeldNotes && engine.SoundingNote() == 60);
        engine.NoteOff(60); // that of the first press, which is off the list
        step();
        CHECK(engine.HeldCount() == Engine::kHeldNotes && engine.SoundingNote() == 60
              && engine.Gate());
        engine.NoteOff(60); // that of the last press: the key before it takes over
        step();
        CHECK(engine.HeldCount() == Engine::kHeldNotes - 1
              && engine.SoundingNote() == 60 + Engine::kHeldNotes - 1 && engine.Gate());
    }

    // Its voice went with a smaller number of voices.
    {
        Engine engine;
        CHECK(engine.Prepare(kRate));
        engine.SetPolyphony(2);
        const auto step = [&] { engine.Render(l, r); };
        engine.NoteOn(67, 100, NoteKey{1, 0});
        step();
        engine.NoteOn(60, 100, NoteKey{2, 0});
        step();
        engine.SetPolyphony(1);
        for(int q = 0; q < 10; ++q)
            step();
        CHECK(engine.HeldCount() == 1 && engine.SoundingNote() == 67);
        engine.NoteOn(60, 100, NoteKey{3, 0});
        step();
        step();
        CHECK(engine.HeldCount() == 2 && engine.SoundingNote() == 60);
        engine.NoteOff(60); // that of 2
        step();
        CHECK(engine.HeldCount() == 2 && engine.SoundingNote() == 60 && engine.Gate());
        engine.NoteOff(60); // that of 3
        step();
        CHECK(engine.HeldCount() == 1 && engine.SoundingNote() == 67 && engine.Gate());
    }

    // It was remembered with one voice and is not with more: the key that
    // sounds keeps the first voice, the other has none.
    {
        Engine engine;
        CHECK(engine.Prepare(kRate));
        const auto step = [&] { engine.Render(l, r); };
        engine.NoteOn(60, 100, NoteKey{1, 0});
        step();
        engine.NoteOn(67, 100, NoteKey{2, 0});
        step();
        step();
        engine.SetPolyphony(2);
        CHECK(engine.HeldCount() == 1 && engine.SoundingNote() == 67);
        engine.NoteOn(60, 100, NoteKey{3, 0});
        step();
        step();
        CHECK(engine.HeldCount() == 2);
        engine.NoteOff(60); // that of 1
        step();
        CHECK(engine.HeldCount() == 2 && engine.Gate());
        engine.NoteOff(60); // that of 3
        step();
        CHECK(engine.HeldCount() == 1 && engine.Gate());
        engine.NoteOff(67);
        step();
        CHECK(engine.HeldCount() == 0 && !engine.Gate());
    }

    // Down to one voice and up again, with a key in between that takes the
    // one voice and gives it back (EL-R17): the key that got the voice back
    // is as old as it was, and a release without a number is its own before
    // it is that of the younger key that has no voice. With one voice
    // throughout it is the same.
    for(const bool back_up : {true, false}) {
        Engine engine;
        CHECK(engine.Prepare(kRate));
        engine.SetPolyphony(2);
        const auto step = [&] { engine.Render(l, r); };
        engine.NoteOn(60, 100, NoteKey{11, 0});
        step();
        engine.NoteOn(60, 100, NoteKey{12, 0});
        step();
        engine.SetPolyphony(1); // 11 keeps the first voice, 12 has none
        for(int q = 0; q < 10; ++q)
            step();
        engine.NoteOn(67, 100, NoteKey{13, 0});
        step();
        step();
        engine.NoteOff(67, NoteKey{13, 0}); // 11 takes over again
        step();
        CHECK(engine.HeldCount() == 1 && engine.SoundingNote() == 60 && engine.Gate());
        if(back_up)
            engine.SetPolyphony(2);
        engine.NoteOff(60); // that of 11, the older one
        step();
        CHECK(engine.HeldCount() == 0 && !engine.Gate());
        engine.NoteOff(60); // that of 12
        step();
        CHECK(engine.HeldCount() == 0 && !engine.Gate());
        // Nothing is left of either: a new note of the pitch is let go by
        // the first release.
        engine.NoteOn(60, 100, NoteKey{14, 0});
        step();
        step();
        engine.NoteOff(60);
        step();
        CHECK(engine.HeldCount() == 0 && !engine.Gate());
    }

    // More keys of one pitch without a voice than are remembered. The ones
    // remembered longest are dropped, so there are fewer keys known than
    // releases to come: the releases take the keys in order, the silent ones
    // first, and the two that sound end two releases early. Nothing hangs.
    {
        Engine engine;
        CHECK(engine.Prepare(kRate));
        engine.SetPolyphony(2);
        const auto step = [&] { engine.Render(l, r); };
        const int keys = Engine::kLostKeys + 4; // two sound, two are dropped
        for(int i = 0; i < keys; ++i) {
            engine.NoteOn(60, 100, NoteKey{100 + i, 0});
            step();
        }
        CHECK(engine.HeldCount() == 2);
        for(int i = 0; i < Engine::kLostKeys; ++i)
            engine.NoteOff(60);
        step();
        CHECK(engine.HeldCount() == 2 && engine.Gate());
        engine.NoteOff(60);
        step();
        CHECK(engine.HeldCount() == 1 && engine.Gate());
        engine.NoteOff(60);
        step();
        CHECK(engine.HeldCount() == 0 && !engine.Gate());
        engine.NoteOff(60); // the two releases left over find nothing
        engine.NoteOff(60);
        step();
        CHECK(engine.HeldCount() == 0 && !engine.Gate());
    }

    // More such keys than are remembered: nothing hangs once all are up.
    {
        Engine engine;
        CHECK(engine.Prepare(kRate));
        engine.SetPolyphony(2);
        const auto step = [&] { engine.Render(l, r); };
        const int keys = Engine::kLostKeys + 6;
        for(int i = 0; i < keys; ++i) {
            engine.NoteOn(40u + static_cast<unsigned>(i), 100, NoteKey{100 + i, 0});
            step();
        }
        CHECK(engine.HeldCount() == 2);
        for(int i = 0; i < keys - 2; ++i)
            engine.NoteOff(40u + static_cast<unsigned>(i));
        step();
        CHECK(engine.HeldCount() == 2 && engine.Gate());
        engine.AllNotesOff();
        step();
        CHECK(engine.HeldCount() == 0 && !engine.Gate());
    }
    std::printf("keys: a key that lost its voice (taken, gone with a smaller number of voices, "
                "pushed off the list) keeps its release; one without the host's number lets go "
                "no note that still sounds\n");
}

// A voice that is wanted again while it still fades out (EL-R10): no held
// key gives way for it. The key waits on it for the rest of the fade and
// then plays as on a voice at rest, sample for sample.
void TestVoiceWantedWhileFading() {
    float l[Engine::kMaxQuantum], r[Engine::kMaxQuantum];
    const int fade = 8; // quanta, 4 ms
    // The key is held, let go while it waits, or let go and followed by
    // another one while the voice still fades (EL-R16): that one takes the
    // place of the first, and the key held all along keeps its voice.
    for(const int mode : {0, 1, 2}) {
        const bool let_go = mode == 1;
        const unsigned note = mode == 2 ? 69 : 67;
        Engine busy, plain;
        CHECK(busy.Prepare(kRate) && plain.Prepare(kRate));
        for(Engine* engine : {&busy, &plain}) {
            engine->SetPolyphony(2);
            SetDry(*engine);
            engine->NoteOn(60, 100);
        }
        busy.NoteOn(64, 100); // the second voice, which `plain` leaves at rest
        for(int q = 0; q < 200; ++q) {
            busy.Render(l, r);
            plain.Render(l, r);
        }
        CHECK(busy.ActiveVoices() == 2 && plain.ActiveVoices() == 1);
        busy.SetPolyphony(1);
        busy.Render(l, r);
        plain.Render(l, r);
        busy.SetPolyphony(2);
        CHECK(busy.HeldCount() == 1 && busy.SoundingNote() == 60);
        busy.NoteOn(67, 100); // the second voice has seven quanta of its fade to go
        if(mode != 0)
            busy.NoteOff(67);
        if(mode == 2) {
            busy.Render(l, r);
            plain.Render(l, r);
            busy.NoteOn(note, 100);
        }
        CHECK(busy.HeldCount() == (let_go ? 1 : 2)
              && busy.SoundingNote() == static_cast<int>(note));
        for(int q = mode == 2 ? 2 : 1; q < fade; ++q) {
            busy.Render(l, r);
            plain.Render(l, r);
        }
        // Here the fade is over, and `plain` gets the key on its voice at rest.
        plain.NoteOn(note, 100);
        if(let_go)
            plain.NoteOff(note);
        Take a, b;
        Render(busy, a, 0.3);
        Render(plain, b, 0.3);
        CHECK(a.left == b.left && a.right == b.right);
        CHECK(busy.ActiveVoices() == 2 && busy.HeldCount() == (let_go ? 1 : 2));
        const double played = ToneLevel(a.right, static_cast<int>(note), 0.0, 0.3);
        const double none = ToneLevel(a.right, static_cast<int>(note) + 3, 0.0, 0.3);
        CHECK(played > none + 20.0);
        // The key that was held all along still is.
        busy.NoteOff(note);
        busy.Render(l, r);
        CHECK(busy.HeldCount() == 1 && busy.Gate());
        busy.NoteOff(60);
        busy.Render(l, r);
        CHECK(busy.HeldCount() == 0 && !busy.Gate());
        if(mode == 0)
            std::printf("voices: a key struck on a voice that still fades out waits for the end "
                        "of the fade and then plays as on a voice at rest, sample for sample "
                        "(fundamental %.1f dB, an unplayed note %.1f dB); the held key stays\n",
                        played, none);
    }

    // Fewer voices again while the key waits: it is forgotten with the voice.
    {
        Engine engine;
        CHECK(engine.Prepare(kRate));
        engine.SetPolyphony(2);
        engine.NoteOn(60, 100);
        engine.NoteOn(64, 100);
        for(int q = 0; q < 100; ++q)
            engine.Render(l, r);
        engine.SetPolyphony(1);
        engine.Render(l, r);
        engine.SetPolyphony(2);
        engine.NoteOn(67, 100);
        engine.Render(l, r);
        engine.SetPolyphony(1);
        CHECK(engine.HeldCount() == 1 && engine.SoundingNote() == 60);
        for(int q = 0; q < fade; ++q)
            engine.Render(l, r);
        CHECK(engine.ActiveVoices() == 1 && engine.HeldCount() == 1 && engine.Gate());
    }

    // A key that waited and does not get to play has no part in the fade
    // (EL-R15): the voice fades as it does without that key, sample for
    // sample, whether all keys are let go, the voice goes again, or the guard
    // acts. The key is far from the fading note in pitch and velocity.
    float apart = 0.0f;
    for(const int way : {0, 1, 2}) {
        Engine with, without;
        Take a, b;
        for(Engine* engine : {&with, &without}) {
            CHECK(engine->Prepare(kRate));
            engine->SetPolyphony(2);
            engine->NoteOn(60, 100);
            engine->NoteOn(64, 100);
            for(int q = 0; q < 200; ++q)
                engine->Render(l, r);
            engine->SetPolyphony(1);
            engine->Render(l, r);
            engine->SetPolyphony(2);
            if(engine == &with)
                engine->NoteOn(91, 127);
            Take& take = engine == &with ? a : b;
            Render(*engine, take, 0.0005);
            if(way == 0)
                engine->AllNotesOff();
            else if(way == 1)
                engine->SetPolyphony(1);
            else
                engine->InjectFaultForTest();
            Render(*engine, take, 0.1);
            CHECK(engine->ActiveVoices() == 1 && engine->RestartCount() == (way == 2 ? 1u : 0u));
        }
        for(std::size_t i = 0; i < a.right.size(); ++i)
            apart = std::fmax(apart, std::fmax(std::fabs(a.left[i] - b.left[i]),
                                               std::fabs(a.right[i] - b.right[i])));
        CHECK(a.left == b.left && a.right == b.right && Energy(a.right) > 1e-6);
    }
    std::printf("voices: a key that waited on a fading voice and was dropped (all notes off, "
                "fewer voices, guard) leaves the fade as it is; largest difference to a fade "
                "without it %.3g\n", apart);

    // The same for a key that takes a sounding voice and is sent away with
    // it before the voice was rendered again (EL-R18): what fades is the
    // tone the voice played, bowed here so that it is there to be retuned.
    {
        Engine with, without;
        Take a, b;
        for(Engine* engine : {&with, &without}) {
            CHECK(engine->Prepare(kRate));
            engine->SetPolyphony(2);
            engine->JumpControl(Control::BowLevel, 0.9f);
            engine->NoteOn(60, 100);
            engine->NoteOn(64, 100);
            for(int q = 0; q < 200; ++q)
                engine->Render(l, r);
            engine->NoteOn(60, 100); // again: now 64 is the one struck longest ago
            engine->Render(l, r);
            engine->Render(l, r);
            if(engine == &with) {
                engine->NoteOn(91, 10); // takes the voice of 64
                CHECK(engine->SoundingNote() == 91 && engine->HeldCount() == 2);
            }
            engine->SetPolyphony(1);
            CHECK(engine->HeldCount() == 1 && engine->SoundingNote() == 60);
            Render(*engine, engine == &with ? a : b, 0.1);
            CHECK(engine->ActiveVoices() == 1 && engine->HeldCount() == 1 && engine->Gate());
        }
        float gap = 0.0f;
        for(std::size_t i = 0; i < a.right.size(); ++i)
            gap = std::fmax(gap, std::fmax(std::fabs(a.left[i] - b.left[i]),
                                           std::fabs(a.right[i] - b.right[i])));
        std::printf("voices: a key that took a sounding voice and went with it before the next "
                    "quantum leaves the fade as it is; largest difference to a fade without it "
                    "%.3g\n", gap);
        CHECK(a.left == b.left && a.right == b.right && Energy(a.right) > 1e-6);
    }
}

// The guard restarts one voice. The others play on as if nothing had
// happened: with the controls as they are (EL-R12), and a key struck on one
// of them right away strikes (EL-R11).
void TestGuardLeavesOtherVoices() {
    float l[Engine::kMaxQuantum], r[Engine::kMaxQuantum];
    Engine hit, calm;
    Take a, b;
    for(Engine* engine : {&hit, &calm}) {
        CHECK(engine->Prepare(kRate));
        engine->SetPolyphony(2);
        // Far from the DSP's own defaults, reverb included.
        engine->JumpControl(Control::Geometry, 0.85f);
        engine->JumpControl(Control::Brightness, 0.9f);
        engine->JumpControl(Control::Damping, 0.3f);
        engine->JumpControl(Control::Position, 0.75f);
        engine->JumpControl(Control::Space, 0.8f);
        // The first voice takes a key while no exciter is up, and stays
        // silent: the guard will find nothing of it to take away.
        engine->JumpControl(Control::BowLevel, 0.0f);
        engine->JumpControl(Control::BlowLevel, 0.0f);
        engine->JumpControl(Control::StrikeLevel, 0.0f);
        engine->NoteOn(48, 100);
        for(int q = 0; q < 4; ++q)
            engine->Render(l, r);
        engine->NoteOff(48);
        Take silent;
        Render(*engine, silent, 2.0);
        CHECK(Energy(silent.left) == 0.0 && Energy(silent.right) == 0.0);
        engine->JumpControl(Control::StrikeLevel, 0.8f);
        engine->NoteOn(67, 100); // the second voice: the first was let go later than never
        Take& take = engine == &hit ? a : b;
        Render(*engine, take, 0.05);
        CHECK(engine->ActiveVoices() == 2 && engine->HeldCount() == 1);
    }
    CHECK(a.left == b.left && a.right == b.right && Energy(a.right) > 1e-4);
    hit.InjectFaultForTest(); // strikes the first voice
    Render(hit, a, 0.0005);
    Render(calm, b, 0.0005);
    calm.AllNotesOff(); // what the guard does to the keys
    // The second voice's DSP had its gate open in that quantum.
    CHECK(hit.RestartCount() == 1 && hit.HeldCount() == 0 && hit.Gate());
    CHECK(calm.RestartCount() == 0);
    hit.NoteOn(67, 100);
    calm.NoteOn(67, 100);
    const std::size_t from = a.right.size();
    Render(hit, a, 0.3);
    Render(calm, b, 0.3);
    float apart = 0.0f, peak = 0.0f;
    for(std::size_t i = 0; i < a.right.size(); ++i) {
        apart = std::fmax(apart, std::fmax(std::fabs(a.left[i] - b.left[i]),
                                           std::fabs(a.right[i] - b.right[i])));
        if(i >= from)
            peak = std::fmax(peak, std::fabs(a.right[i]));
    }
    std::printf("guard: with two voices, the one it did not restart plays on and strikes again "
                "at once (peak %.3f); largest difference to an engine without the fault %.3g\n",
                peak, apart);
    CHECK(a.left == b.left && a.right == b.right);
    CHECK(peak > 0.05f && hit.RestartCount() == 1);
}

// Random notes, controls and numbers of voices, everything at once.
void TestPolyphonicStability() {
    Engine engine;
    CHECK(engine.Prepare(kRate));
    engine.SetPolyphony(16);
    Lcg random(1601u);
    float l[Engine::kMaxQuantum], r[Engine::kMaxQuantum];
    float peak = 0.0f;
    int most = 0;
#ifdef _DEBUG
    const int seconds = 2;
#else
    const int seconds = 30;
#endif
    for(int q = 0; q < 2000 * seconds; ++q) {
        const std::uint32_t what = random.Below(400);
        if(what < 30)
            engine.NoteOn(24 + random.Below(84), 1 + random.Below(127));
        else if(what < 55)
            engine.NoteOff(24 + random.Below(84));
        else if(what < 56)
            engine.AllNotesOff();
        else if(what < 65)
            engine.SetControl(static_cast<Control>(random.Below(kControlCount)), random.Unit());
        else if(what < 67)
            engine.JumpControl(static_cast<Control>(random.Below(kControlCount)), random.Unit());
        else if(what < 69)
            engine.SetPitchBend(4.0f * random.Unit() - 2.0f);
        else if(what < 70)
            engine.SetPolyphony(1 << random.Below(5));
        engine.Render(l, r);
        most = std::max(most, engine.ActiveVoices());
        for(int i = 0; i < engine.Quantum(); ++i) {
            CHECK(std::isfinite(l[i]) && std::isfinite(r[i]));
            peak = std::fmax(peak, std::fmax(std::fabs(l[i]), std::fabs(r[i])));
        }
    }
    CHECK(peak <= 1.0f && peak > 0.05f && most == Engine::kMaxVoices);
    CHECK(engine.RestartCount() == 0);
    // Everything let go, the reverb not frozen: the sound dies away and every
    // voice but the first goes back to rest.
    engine.SetPolyphony(16);
    engine.AllNotesOff();
    engine.SetControl(Control::Freeze, 0.0f);
    engine.SetControl(Control::Space, 0.3f);
    engine.SetControl(Control::Damping, 0.3f); // the hardware's sense: a short ring
    engine.SetControl(Control::Volume, 1.0f);
    int quanta = 0;
    float last = 1.0f; // the peak of the second just rendered
    float window = 0.0f;
    while(quanta < 2000 * 60 && (engine.ActiveVoices() > 1 || last >= 1e-4f)) {
        engine.Render(l, r);
        for(int i = 0; i < engine.Quantum(); ++i)
            window = std::fmax(window, std::fmax(std::fabs(l[i]), std::fabs(r[i])));
        if(++quanta % 2000 == 0) {
            last = window;
            window = 0.0f;
        }
    }
    CHECK(engine.ActiveVoices() == 1 && last < 1e-4f && !engine.Gate() && engine.HeldCount() == 0);
    std::printf("stability with up to 16 voices: %d s of random notes, controls and numbers of "
                "voices, peak %.3f, no non-finite sample; %.1f s after the last release it is "
                "silent and all voices but the first are at rest\n",
                seconds, peak, quanta / 2000.0);
}

void TestGuardAndAllocations() {
    Engine engine;
    CHECK(engine.Prepare(kRate));
    float l[Engine::kMaxQuantum], r[Engine::kMaxQuantum];
    engine.NoteOn(60, 100);
    engine.Render(l, r);
    engine.InjectFaultForTest();
    engine.Render(l, r);
    for(int i = 0; i < kQ; ++i)
        CHECK(l[i] == 0.0f && r[i] == 0.0f);
    CHECK(engine.RestartCount() == 1 && engine.HeldCount() == 0 && !engine.Gate());
    // And it plays again.
    engine.NoteOn(60, 100);
    Take take;
    Render(engine, take, 0.2);
    CHECK(Energy(take.right) > 1e-4 && engine.RestartCount() == 1);

    // Nothing but Prepare() allocates.
    const AllocationProbe probe;
    engine.Reset();
    engine.NoteOn(64, 90);
    engine.SetControl(Control::Space, 0.8f);
    engine.JumpControl(Control::Geometry, 0.7f);
    for(int q = 0; q < 400; ++q)
        engine.Render(l, r);
    engine.InjectFaultForTest();
    engine.Render(l, r);
    CHECK(probe.Count() == 0);

    // Two engines are two instruments: same input, same output, no shared state.
    Engine a, b;
    CHECK(a.Prepare(kRate) && b.Prepare(kRate));
    a.JumpControl(Control::BowLevel, 0.8f);
    b.JumpControl(Control::BowLevel, 0.8f);
    a.NoteOn(50, 100);
    b.NoteOn(50, 100);
    Take ta, tb;
    for(int i = 0; i < 400; ++i) {
        Render(a, ta, 0.0005);
        if(i % 3 == 0)
            Render(b, tb, 0.0005); // b falls behind and catches up below
    }
    while(tb.left.size() < ta.left.size())
        Render(b, tb, 0.0005);
    CHECK(ta.left == tb.left && ta.right == tb.right && Energy(ta.right) > 1e-6);
    std::printf("guard: a non-finite sample restarts the DSP in silence, keys up; Render() and "
                "Reset() allocate nothing; instances do not share a random generator\n");
}

// --- The adapter --------------------------------------------------------------

struct Scored {
    std::int64_t sample;
    EngineEvent event;
};

// Plays a score through engine and adapter in blocks of the given sizes.
Take Play(double host_rate, const std::vector<Scored>& score, std::int64_t total,
          const std::vector<int>& blocks, int* latency = nullptr, std::uint64_t* allocations = nullptr) {
    Engine engine;
    CHECK(engine.Prepare(StreamAdapter::kInternalRate));
    EngineBridge bridge(engine);
    StreamAdapter adapter(bridge);
    CHECK(adapter.Prepare(host_rate));
    if(latency)
        *latency = adapter.LatencySamples();
    Take take;
    take.left.resize(static_cast<std::size_t>(total));
    take.right.resize(static_cast<std::size_t>(total));
    std::size_t next = 0, which = 0;
    std::int64_t position = 0;
    const AllocationProbe probe;
    while(position < total) {
        const int frames = static_cast<int>(
            std::min<std::int64_t>(blocks[which++ % blocks.size()], total - position));
        for(; next < score.size() && score[next].sample < position + frames; ++next)
            adapter.AddEvent(static_cast<std::int32_t>(score[next].sample - position), score[next].event);
        adapter.Process(take.left.data() + position, take.right.data() + position, frames);
        position += frames;
    }
    if(allocations)
        *allocations = probe.Count();
    CHECK(adapter.PendingEvents() == 0 || next < score.size() || total < 100);
    return take;
}

std::vector<Scored> Performance(double rate, std::int64_t total, std::uint32_t seed) {
    std::vector<Scored> score;
    Lcg random(seed);
    std::int64_t t = 0;
    while(true) {
        t += 1 + static_cast<std::int64_t>(random.Below(2400) * rate / 48000.0);
        if(t >= total)
            break;
        const std::uint32_t kind = random.Below(10);
        if(kind < 4)
            score.push_back({t, NoteOnEvent(36 + random.Below(48), 1 + random.Below(127))});
        else if(kind < 6)
            score.push_back({t, NoteOffEvent(36 + random.Below(48))});
        else if(kind < 9)
            score.push_back({t, ControlEvent(static_cast<Control>(random.Below(kControlCount)), random.Unit())});
        else
            score.push_back({t, BendEvent(4.0f * random.Unit() - 2.0f)});
    }
    return score;
}

void TestAdapter() {
    // At 48 kHz nothing is converted: the adapter's output is the engine's,
    // each event applied at the first quantum at or after its sample.
    {
        const std::int64_t total = 48000;
        const std::vector<Scored> score = {{0, NoteOnEvent(60, 100)},
                                           {25, ControlEvent(Control::Brightness, 0.9f)},
                                           {4800, NoteOffEvent(60)},
                                           {9601, NoteOnEvent(67, 80)},
                                           {20000, BendEvent(1.0f)}};
        int latency = -1;
        const Take through = Play(48000.0, score, total, {64}, &latency);
        CHECK(latency == 0);
        Engine engine;
        CHECK(engine.Prepare(48000.0));
        Take direct;
        float l[Engine::kMaxQuantum], r[Engine::kMaxQuantum];
        for(std::int64_t quantum = 0; quantum < total / kQ; ++quantum) {
            const std::int64_t begin = quantum * kQ;
            for(const Scored& scored : score) {
                // First quantum boundary at or after the event's sample.
                const std::int64_t at = (scored.sample + kQ - 1) / kQ * kQ;
                if(at != begin)
                    continue;
                EngineBridge(engine).HandleEvent(scored.event);
            }
            engine.Render(l, r);
            direct.left.insert(direct.left.end(), l, l + kQ);
            direct.right.insert(direct.right.end(), r, r + kQ);
        }
        CHECK(through.left == direct.left && through.right == direct.right);
        CHECK(Energy(through.right) > 1e-3);
    }
    // The result does not depend on how the host cuts its blocks, at any rate.
    std::uint64_t allocations = 0;
    for(const double rate : {44100.0, 48000.0, 88200.0, 96000.0, 192000.0}) {
        const std::int64_t total = static_cast<std::int64_t>(rate * 3);
        const std::vector<Scored> score = Performance(rate, total, 1234u);
        int latency = 0;
        std::uint64_t counted = 0;
        const Take reference = Play(rate, score, total, {64}, &latency, &counted);
        allocations += counted;
        CHECK((latency == 0) == (rate == 48000.0));
        CHECK(Energy(reference.left) > 1e-3 && Energy(reference.right) > 1e-3);
        for(const std::vector<int>& blocks :
            {std::vector<int>{1}, std::vector<int>{7, 333, 24, 1, 1024, 13}, std::vector<int>{2048}}) {
            if(blocks.size() == 1 && blocks[0] == 1 && rate > 48000.0)
                continue; // sample by sample is slow; twice is enough
            const Take other = Play(rate, score, total, blocks, nullptr, &counted);
            allocations += counted;
            CHECK(other.left == reference.left && other.right == reference.right);
        }
    }
    CHECK(allocations == 0);

    // Converted to another rate the pitch stays where it is.
    for(const double rate : {44100.0, 96000.0}) {
        const std::int64_t total = static_cast<std::int64_t>(rate);
        const Take take = Play(rate, {{0, ControlEvent(Control::Space, 0.0f)},
                                      {0, ControlEvent(Control::Damping, 0.6f)},
                                      {static_cast<std::int64_t>(rate * 0.3), NoteOnEvent(69, 100)}},
                               total, {64});
        CHECK(std::fabs(Cents(Fundamental(take.right, 440.0, rate, 0.4, 1.0), 440.0)) < 1.0);
    }

    // Overload: more note events than can wait. Note-ons beyond the capacity
    // are dropped; a release is never lost, so nothing hangs.
    {
        Engine engine;
        CHECK(engine.Prepare(48000.0));
        EngineBridge bridge(engine);
        StreamAdapter adapter(bridge);
        CHECK(adapter.Prepare(48000.0));
        for(int i = 0; i < StreamAdapter::kNoteCapacity; ++i)
            CHECK(adapter.AddEvent(0, NoteOnEvent(40 + i % 40, 100)));
        CHECK(!adapter.AddEvent(0, NoteOnEvent(90, 100)) && adapter.DroppedNotes() == 1);
        CHECK(!adapter.AddEvent(0, NoteOffEvent(41))); // taken as "all notes off"
        float l[256], r[256];
        adapter.Process(l, r, 256);
        CHECK(adapter.PendingEvents() == 0 && engine.HeldCount() == 0 && !engine.Gate());
        // A control index the engine does not have is refused.
        EngineEvent bad = ControlEvent(Control::Volume, 0.5f);
        bad.index = StreamAdapter::kControlKinds;
        CHECK(!adapter.AddEvent(0, bad));
    }
    std::printf("adapter: at 48 kHz the engine's own output, bit for bit; block size does not "
                "matter at 44.1, 48, 88.2, 96 and 192 kHz; pitch kept; a full queue cannot leave "
                "a note hanging\n");
}

// How much of one processor core the engine takes: a measurement for the
// build report, not a check.
void MeasureLoad() {
  for(const int voices : {1, 8, 16}) {
    for(const double rate : {48000.0, 96000.0}) {
        Engine engine;
        CHECK(engine.Prepare(rate));
        engine.SetPolyphony(voices);
        engine.JumpControl(Control::BowLevel, 0.7f);
        engine.JumpControl(Control::BlowLevel, 0.9f);
        engine.JumpControl(Control::StrikeLevel, 0.8f);
        engine.JumpControl(Control::Contour, 0.5f);
        engine.JumpControl(Control::Space, 0.8f);
        engine.JumpControl(Control::Brightness, 0.8f);
        float l[Engine::kMaxQuantum], r[Engine::kMaxQuantum];
#ifdef _DEBUG
        const double seconds = voices == 1 ? 1.0 : 0.25;
#else
        const double seconds = voices == 1 ? 20.0 : 5.0;
#endif
        const int quanta = static_cast<int>(seconds * 2000.0);
        // Every voice sounding: a key for each, struck again in turn.
        for(int key = 1; key < voices; ++key)
            engine.NoteOn(static_cast<unsigned>(36 + 2 * key), 100);
        const auto start = std::chrono::steady_clock::now();
        for(int q = 0; q < quanta; ++q) {
            if(q % (1000 / voices) == 0) {
                const int turn = q / (1000 / voices);
                engine.NoteOn(voices == 1 ? 36 + static_cast<unsigned>(turn) % 36
                                          : static_cast<unsigned>(36 + 2 * (turn % voices)),
                              100);
            }
            engine.Render(l, r);
        }
        const double spent =
            std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
        CHECK(engine.ActiveVoices() == voices);
        std::printf("load at %.0f kHz, %2d voice%s sounding: %.2f %% of one core (all three "
                    "exciters, reverb, 52 modes; denormals as the host leaves them)\n",
                    rate / 1000.0, voices, voices == 1 ? " " : "s", 100.0 * spent / seconds);
    }
  }
}

} // namespace

int main() {
    MeasureLoad();
    TestPrepare();
    TestVoice();
    TestPitch();
    TestExciters();
    TestResonatorParameters();
    TestSpace();
    TestSmoothingAndVolume();
    TestPolyphony();
    TestNoteKeys();
    TestReleaseOfKeysWithoutVoice();
    TestVoiceWantedWhileFading();
    TestGuardAndAllocations();
    TestGuardLeavesOtherVoices();
    TestAdapter();
    TestStability(48000.0);
    TestStability(96000.0);
    TestPolyphonicStability();
    std::printf("PASS\n");
    return 0;
}
