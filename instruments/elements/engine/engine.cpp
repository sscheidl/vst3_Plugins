#include "engine.h"

#include "elements/dsp/part.h"
#include "stmlib/dsp/dsp.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

namespace elements_synth {

namespace {

constexpr unsigned Index(Control control) {
    return static_cast<unsigned>(control);
}

float Clamp01(float value) {
    return value >= 0.0f ? (value <= 1.0f ? value : 1.0f) : 0.0f; // NaN becomes 0
}

float Constrain(float value, float low, float high) {
    return value < low ? low : (value > high ? high : value);
}

// The limits the hardware's control reader puts on what it hands to the DSP
// (cv_scaler.cc, BIND).
constexpr float kPotTop = 0.9995f;
constexpr float kStrikeTimbreTop = 0.995f;
// SPACE at this value is what a control voltage on top of the pot reaches:
// the reverb freezes from 1.75 on.
constexpr float kSpaceFrozen = 2.0f;
// Below this SPACE the hardware fades its left output over to the bare exciter
// signal, so that exciter and resonator can be patched apart. An instrument
// with one stereo output has no use for that: the sound sat in the right
// channel alone. The DSP never gets less than this value, where it is dry and
// both of its outputs carry the same signal; the right one is as it was.
constexpr float kSpaceDry = 0.1f;
// The second smoothing of the control reader, per control.
constexpr float kMetaSmoothing = 0.05f;
constexpr float kSlowSmoothing = 0.01f;

// More than one voice. A voice beyond the first is rendered from its first
// strike until its key is up and its output has stayed below kQuietLevel
// (-180 dBFS) for kQuietQuanta (one second): then it is put back into the
// state it had at the start and costs nothing until it is struck again. A
// voice the number of voices no longer includes fades out over kFadeQuanta
// (4 ms) and is put back the same way.
constexpr float kQuietLevel = 1e-9f;
constexpr std::uint32_t kQuietQuanta = 2000;
constexpr int kFadeQuanta = 8;
// Each voice has its own random generator; their seeds lie this far apart.
constexpr std::uint32_t kSeedStep = 0x9E3779B9u;

} // namespace

struct Engine::Impl {
    // One voice: a complete, unchanged DSP part with its own reverb, and the
    // key that plays it. The first voice is the instrument as it was with one
    // voice; with one voice chosen, nothing else is computed.
    struct Voice {
        elements::Part part;
        std::vector<std::uint16_t> reverb_buffer;
        int note = -1;               // the key that sets the pitch, -1 before the first
        unsigned velocity = 64;
        bool gate = false;           // a key holds the gate open
        bool gap_pending = false;    // one quantum with the gate closed comes first
        bool strike_pending = false; // then at least one with the gate open
        bool last_gate = false;      // what the DSP saw in the last quantum
        bool active = false;         // rendered; the first voice always is
        bool used = false;           // rendered since its DSP was last started
        int fade_left = 0;           // quanta of a fade-out still to come, 0 for none
        std::uint64_t stamp = 0;     // when it was last struck or let go: the order of the voices
        std::uint32_t quiet = 0;     // quanta below kQuietLevel in a row
        float pitch = 69.0f;
        float strength = 0.5f;
        float main[kMaxQuantum] = {};
        float aux[kMaxQuantum] = {};
    };
    Voice voice[kMaxVoices];
    int polyphony = 1;
    int latest = 0;                  // the voice struck last
    std::uint64_t clock = 0;         // counts strikes and releases
    bool prepared = false;
    double rate = 0.0;
    int quantum = 0;

    // Controls: where they are set, the hardware's first smoothing of them,
    // and its second one for the five controls that have it.
    float target[kControlCount] = {};
    float pot[kControlCount] = {};
    float blow_meta = 0.0f, strike_meta = 0.0f, geometry = 0.0f, position = 0.0f, space = 0.0f;
    float volume = 1.0f, volume_step = 0.0f;
    int volume_ramp_left = 0;

    // With one voice: the keys held down, oldest first, for last-note priority.
    struct Key {
        std::uint8_t note = 0;
        std::uint8_t velocity = 0;
    };
    Key held[kHeldNotes] = {};
    int held_count = 0;

    float bend_target = 0.0f, bend = 0.0f;

    std::uint32_t seed = kDefaultSeed;
    std::uint64_t restarts = 0;
    std::uint64_t quanta = 0;
    int rendered_voices = 0; // in the last quantum
    bool inject_fault = false;

    float main[kMaxQuantum] = {};
    float aux[kMaxQuantum] = {};
    float silence[kMaxQuantum] = {};

    float SpaceTarget() const {
        return ControlIsOn(target[Index(Control::Freeze)]) ? kSpaceFrozen
                                                            : pot[Index(Control::Space)];
    }

    void StartDsp(int index) {
        Voice& v = voice[index];
        v.part.Init(static_cast<float>(rate), v.reverb_buffer.data(), v.reverb_buffer.size());
        v.part.mutable_rng()->Seed(seed + static_cast<std::uint32_t>(index) * kSeedStep);
        v.used = false;
    }

    // A voice beyond the first goes back to rest: silent, as at the start.
    void Retire(int index) {
        if(voice[index].used)
            StartDsp(index);
        ClearVoice(index);
    }

    void ClearVoice(int index) {
        Voice& v = voice[index];
        v.note = -1;
        v.velocity = 64;
        v.gate = v.gap_pending = v.strike_pending = v.last_gate = false;
        v.active = false;
        v.fade_left = 0;
        v.stamp = 0;
        v.quiet = 0;
        v.pitch = 69.0f;
        v.strength = 0.5f;
    }

    // The voice a key gets when there is more than one: its own, if it has
    // one already, so that a key struck again strikes the same resonator;
    // else one whose key is up, the one let go longest ago (a voice at rest
    // counts as oldest); and if every key is down, the one struck longest ago
    // gives way.
    int ChooseVoice(unsigned note) const {
        int chosen = -1;
        for(int i = 0; i < polyphony; ++i)
            if(voice[i].fade_left == 0 && voice[i].note == static_cast<int>(note))
                return i;
        for(int i = 0; i < polyphony; ++i)
            if(voice[i].fade_left == 0 && !voice[i].gate
               && (chosen < 0 || voice[i].stamp < voice[chosen].stamp))
                chosen = i;
        if(chosen >= 0)
            return chosen;
        for(int i = 0; i < polyphony; ++i)
            if(voice[i].fade_left == 0 && (chosen < 0 || voice[i].stamp < voice[chosen].stamp))
                chosen = i;
        return chosen >= 0 ? chosen : 0;
    }

    // The key goes down on this voice. If its gate is open it closes for one
    // quantum first, so that every key strikes.
    void Strike(int index, unsigned note, unsigned velocity) {
        Voice& v = voice[index];
        v.note = static_cast<int>(note);
        v.velocity = velocity;
        v.gate = true;
        v.gap_pending = v.last_gate;
        v.strike_pending = true;
        v.active = true;
        v.quiet = 0;
        v.stamp = ++clock;
        latest = index;
    }

    void SettleControls() {
        for(unsigned i = 0; i < kControlCount; ++i)
            pot[i] = target[i];
        blow_meta = Constrain(pot[Index(Control::BlowFlow)], 0.0f, kPotTop);
        strike_meta = Constrain(pot[Index(Control::StrikeMallet)], 0.0f, kPotTop);
        geometry = Constrain(pot[Index(Control::Geometry)], 0.0f, kPotTop);
        position = Constrain(pot[Index(Control::Position)], 0.0f, kPotTop);
        space = Constrain(SpaceTarget(), 0.0f, kSpaceFrozen);
        volume = target[Index(Control::Volume)];
        volume_step = 0.0f;
        volume_ramp_left = 0;
    }

    void ReleaseKeys() {
        held_count = 0;
        for(Voice& v : voice)
            v.gate = v.gap_pending = v.strike_pending = false;
    }

    void RemoveKey(unsigned note) {
        int kept = 0;
        for(int i = 0; i < held_count; ++i)
            if(held[i].note != note)
                held[kept++] = held[i];
        held_count = kept;
    }

    // One step of the control reader, then the patch as the DSP gets it.
    void UpdatePatch() {
        // Every pot is low-passed, as the hardware does once per block.
        for(unsigned i = 0; i < kControlCount; ++i)
            pot[i] += kPotSmoothing * (target[i] - pot[i]);

        elements::Patch* patch = voice[0].part.mutable_patch();
        patch->exciter_envelope_shape = pot[Index(Control::Contour)];
        patch->exciter_bow_level = pot[Index(Control::BowLevel)];
        patch->exciter_blow_level = pot[Index(Control::BlowLevel)];
        patch->exciter_strike_level = pot[Index(Control::StrikeLevel)];

        patch->exciter_bow_timbre = Constrain(pot[Index(Control::BowTimbre)], 0.0f, kPotTop);
        blow_meta += (Constrain(pot[Index(Control::BlowFlow)], 0.0f, kPotTop) - blow_meta)
                     * kMetaSmoothing;
        patch->exciter_blow_meta = blow_meta;
        patch->exciter_blow_timbre = Constrain(pot[Index(Control::BlowTimbre)], 0.0f, kPotTop);
        strike_meta += (Constrain(pot[Index(Control::StrikeMallet)], 0.0f, kPotTop) - strike_meta)
                       * kMetaSmoothing;
        patch->exciter_strike_meta = strike_meta;
        patch->exciter_strike_timbre =
            Constrain(pot[Index(Control::StrikeTimbre)], 0.0f, kStrikeTimbreTop);
        geometry += (Constrain(pot[Index(Control::Geometry)], 0.0f, kPotTop) - geometry)
                    * kMetaSmoothing;
        patch->resonator_geometry = geometry;
        patch->resonator_brightness = Constrain(pot[Index(Control::Brightness)], 0.0f, kPotTop);
        patch->resonator_damping = Constrain(pot[Index(Control::Damping)], 0.0f, kPotTop);
        position += (Constrain(pot[Index(Control::Position)], 0.0f, kPotTop) - position)
                    * kSlowSmoothing;
        patch->resonator_position = position;
        space += (Constrain(SpaceTarget(), 0.0f, kSpaceFrozen) - space) * kSlowSmoothing;
        patch->space = space > kSpaceDry ? space : kSpaceDry;
    }
};

Engine::Engine() : impl_(std::make_unique<Impl>()) {
    for(unsigned i = 0; i < kControlCount; ++i)
        impl_->target[i] = static_cast<float>(kControlDefaults[i]);
    impl_->SettleControls();
}

Engine::~Engine() = default;

bool Engine::SupportedRate(double sample_rate) {
    return sample_rate == 48000.0 || sample_rate == 96000.0 || sample_rate == 32000.0;
}

bool Engine::Prepare(double sample_rate) {
    if(!SupportedRate(sample_rate))
        return false;
    const std::size_t size = elements::Part::ReverbBufferSize(static_cast<float>(sample_rate));
    if(size == 0)
        return false;
    Impl& s = *impl_;
    // Every voice gets its memory here, so that choosing more voices later
    // allocates nothing.
    for(Impl::Voice& v : s.voice) {
        v.reverb_buffer.assign(size, 0);
        v.used = true; // at this rate its DSP has not been started yet
    }
    s.rate = sample_rate;
    s.prepared = true;
    Reset(s.seed);
    s.quantum = static_cast<int>(s.voice[0].part.block_size());
    return true;
}

bool Engine::Prepared() const {
    return impl_->prepared;
}

double Engine::SampleRate() const {
    return impl_->rate;
}

int Engine::Quantum() const {
    return impl_->quantum;
}

void Engine::Reset(std::uint32_t seed) {
    Impl& s = *impl_;
    s.seed = seed;
    for(int i = 0; i < kMaxVoices; ++i) {
        if(s.prepared) {
            // A voice not rendered since its DSP was started is as it should
            // be, apart from the seed.
            if(i == 0 || s.voice[i].used)
                s.StartDsp(i);
            else
                s.voice[i].part.mutable_rng()->Seed(seed + static_cast<std::uint32_t>(i) * kSeedStep);
        }
        s.ClearVoice(i);
    }
    s.SettleControls();
    s.ReleaseKeys();
    s.latest = 0;
    s.clock = 0;
    s.rendered_voices = 0;
    s.bend_target = s.bend = 0.0f;
    s.quanta = 0;
    s.inject_fault = false;
}

void Engine::SetPolyphony(int voices) {
    Impl& s = *impl_;
    voices = voices < 1 ? 1 : (voices > kMaxVoices ? kMaxVoices : voices);
    if(voices == s.polyphony)
        return;
    s.polyphony = voices;
    // The keys remembered for last-note priority belong to one voice only.
    s.held_count = 0;
    // What the voices that stay are playing goes on untouched. Those that go
    // fade out; their keys are forgotten.
    for(int i = voices; i < kMaxVoices; ++i) {
        Impl::Voice& v = s.voice[i];
        if(v.active && v.fade_left == 0)
            v.fade_left = kFadeQuanta;
        v.gate = v.gap_pending = v.strike_pending = false;
    }
    if(s.latest >= voices)
        s.latest = 0;
    if(voices == 1) {
        s.latest = 0;
        const Impl::Voice& first = s.voice[0];
        if(first.gate && first.note >= 0) { // its key is the one key held
            s.held[0].note = static_cast<std::uint8_t>(first.note);
            s.held[0].velocity = static_cast<std::uint8_t>(first.velocity);
            s.held_count = 1;
        }
    }
}

int Engine::Polyphony() const {
    return impl_->polyphony;
}

int Engine::ActiveVoices() const {
    return impl_->rendered_voices;
}

void Engine::SetControl(Control control, float value) {
    const unsigned index = Index(control);
    if(index >= kControlCount)
        return;
    Impl& s = *impl_;
    value = Clamp01(value);
    if(control == Control::Volume && value != s.target[index]) {
        const int samples = kVolumeRampQuanta * (s.quantum > 0 ? s.quantum : 1);
        s.volume_step = (value - s.volume) / static_cast<float>(samples);
        s.volume_ramp_left = samples;
    }
    s.target[index] = value;
}

void Engine::JumpControl(Control control, float value) {
    const unsigned index = Index(control);
    if(index >= kControlCount)
        return;
    Impl& s = *impl_;
    s.target[index] = Clamp01(value);
    s.pot[index] = s.target[index];
    switch(control) {
        case Control::BlowFlow: s.blow_meta = Constrain(s.pot[index], 0.0f, kPotTop); break;
        case Control::StrikeMallet: s.strike_meta = Constrain(s.pot[index], 0.0f, kPotTop); break;
        case Control::Geometry: s.geometry = Constrain(s.pot[index], 0.0f, kPotTop); break;
        case Control::Position: s.position = Constrain(s.pot[index], 0.0f, kPotTop); break;
        case Control::Space:
        case Control::Freeze: s.space = Constrain(s.SpaceTarget(), 0.0f, kSpaceFrozen); break;
        case Control::Volume:
            s.volume = s.target[index];
            s.volume_step = 0.0f;
            s.volume_ramp_left = 0;
            break;
        default: break;
    }
}

float Engine::ControlTarget(Control control) const {
    const unsigned index = Index(control);
    return index < kControlCount ? impl_->target[index] : 0.0f;
}

void Engine::NoteOn(unsigned note, unsigned velocity) {
    if(note > 127 || velocity == 0 || velocity > 127)
        return;
    Impl& s = *impl_;
    if(s.polyphony > 1) {
        s.Strike(s.ChooseVoice(note), note, velocity);
        return;
    }
    s.RemoveKey(note);
    if(s.held_count == kHeldNotes) { // the oldest key is forgotten
        for(int i = 1; i < kHeldNotes; ++i)
            s.held[i - 1] = s.held[i];
        --s.held_count;
    }
    s.held[s.held_count].note = static_cast<std::uint8_t>(note);
    s.held[s.held_count].velocity = static_cast<std::uint8_t>(velocity);
    ++s.held_count;
    // Every key strikes: the DSP needs to see the gate closed in between.
    s.Strike(0, note, velocity);
}

void Engine::NoteOff(unsigned note) {
    if(note > 127)
        return;
    Impl& s = *impl_;
    if(s.polyphony > 1) {
        // The key's voice rings on with its gate closed.
        for(Impl::Voice& v : s.voice)
            if(v.gate && v.note == static_cast<int>(note)) {
                v.gate = false;
                v.stamp = ++s.clock;
            }
        return;
    }
    Impl::Voice& v = s.voice[0];
    s.RemoveKey(note);
    if(static_cast<int>(note) != v.note || !v.gate)
        return;
    if(s.held_count > 0) {
        // The most recent key still held takes over; no new strike.
        v.note = s.held[s.held_count - 1].note;
        v.velocity = s.held[s.held_count - 1].velocity;
    } else {
        v.gate = false;
    }
}

void Engine::AllNotesOff() {
    impl_->ReleaseKeys();
}

void Engine::SetPitchBend(float semitones) {
    if(std::isfinite(semitones))
        impl_->bend_target = Constrain(semitones, -24.0f, 24.0f);
}

void Engine::JumpPitchBend(float semitones) {
    SetPitchBend(semitones);
    impl_->bend = impl_->bend_target;
}

void Engine::Render(float* left, float* right) {
    Impl& s = *impl_;
    const int n = s.quantum;
    if(!s.prepared || n <= 0)
        return;

    // One patch for all voices: the pots are read once.
    s.UpdatePatch();
    const elements::Patch& patch = *s.voice[0].part.mutable_patch();
    s.bend += kBendSmoothing * (s.bend_target - s.bend);
    const float coarse = static_cast<float>(CoarseSemitones(s.target[Index(Control::Coarse)]));
    const float fine = static_cast<float>(FineSemitones(s.pot[Index(Control::Fine)]));

    // What a voice gets while no key was ever down on it.
    const float idle_strength =
        static_cast<float>(StrengthFor(64, s.target[Index(Control::Velocity)]));

    bool fault = false;
    int rendered = 0;
    for(int index = 0; index < kMaxVoices; ++index) {
        Impl::Voice& v = s.voice[index];
        if(index > 0 && !v.active)
            continue;
        if(index > 0 && !v.used) {
            // From rest. The DSP glides some of its values over a block,
            // STRENGTH above all, and starts them at zero: struck right away,
            // the voice would strike several dB weaker than one that has
            // been running. So it idles for one block first, as the first
            // voice does from Reset() on; its output is silence and not used.
            elements::PerformanceState idle;
            idle.gate = false;
            idle.note = static_cast<float>(v.note >= 0 ? v.note : 69) + coarse + fine;
            idle.modulation = s.bend;
            idle.strength = idle_strength;
            *v.part.mutable_patch() = patch;
            v.part.Process(idle, s.silence, s.silence, v.main, v.aux, static_cast<size_t>(n));
        }
        // The gate of this quantum. A key that went down since the last one
        // gets a closed quantum first if the gate was open, then an open one
        // even if the key is up again already.
        bool gate = v.gate;
        if(v.gap_pending) {
            gate = false;
            v.gap_pending = false;
        } else if(v.strike_pending) {
            gate = true;
            v.strike_pending = false;
        }
        v.last_gate = gate;
        v.pitch = static_cast<float>(v.note >= 0 ? v.note : 69) + coarse + fine;
        v.strength =
            static_cast<float>(StrengthFor(v.velocity, s.target[Index(Control::Velocity)]));

        elements::PerformanceState performance;
        performance.gate = gate;
        performance.note = v.pitch;
        performance.modulation = s.bend;
        performance.strength = v.strength;
        if(index > 0)
            *v.part.mutable_patch() = patch;
        v.part.Process(performance, s.silence, s.silence, v.main, v.aux, static_cast<size_t>(n));
        v.used = true;
        ++rendered;

        if(index == 0 && s.inject_fault) {
            s.inject_fault = false;
            v.main[0] = std::numeric_limits<float>::quiet_NaN();
        }
        bool finite = true;
        for(int i = 0; i < n; ++i)
            finite = finite && std::isfinite(v.main[i]) && std::isfinite(v.aux[i]);
        if(!finite) {
            // Should not happen. If it does, a filter or the reverb holds a
            // value it cannot leave on its own: this voice silent and its DSP
            // from scratch, and below every key up.
            s.StartDsp(index);
            std::fill(v.main, v.main + n, 0.0f);
            std::fill(v.aux, v.aux + n, 0.0f);
            fault = true;
        }
    }
    ++s.quanta;
    s.rendered_voices = rendered;
    if(fault) {
        s.ReleaseKeys();
        for(Impl::Voice& v : s.voice)
            v.last_gate = false;
        ++s.restarts;
    }

    // The voices are summed as they are: a note is as loud with sixteen
    // voices as with one. The first voice alone is the sum unchanged.
    std::copy(s.voice[0].main, s.voice[0].main + n, s.main);
    std::copy(s.voice[0].aux, s.voice[0].aux + n, s.aux);
    for(int index = 1; index < kMaxVoices; ++index) {
        Impl::Voice& v = s.voice[index];
        if(!v.active)
            continue;
        if(v.fade_left > 0) {
            // No longer one of the voices: out in a line, then back to rest.
            const float total = static_cast<float>(kFadeQuanta * n);
            const int start = v.fade_left * n;
            for(int i = 0; i < n; ++i) {
                const float gain = static_cast<float>(start - i) / total;
                s.main[i] += v.main[i] * gain;
                s.aux[i] += v.aux[i] * gain;
            }
            if(--v.fade_left == 0)
                s.Retire(index);
            continue;
        }
        float peak = 0.0f;
        for(int i = 0; i < n; ++i) {
            s.main[i] += v.main[i];
            s.aux[i] += v.aux[i];
            peak = std::max(peak, std::max(std::fabs(v.main[i]), std::fabs(v.aux[i])));
        }
        if(v.gate || v.gap_pending || v.strike_pending || peak >= kQuietLevel)
            v.quiet = 0;
        else if(++v.quiet >= kQuietQuanta)
            s.Retire(index);
    }

    // The hardware's outputs: `aux` is the left one, `main` the right one
    // (the same signal up to SPACE 0.1, see kSpaceDry), each through its
    // converter (stmlib::SoftConvert, without the rounding to 16 bits): half
    // the level, limited softly, then clipped at full scale.
    for(int i = 0; i < n; ++i) {
        if(s.volume_ramp_left > 0) {
            s.volume += s.volume_step;
            if(--s.volume_ramp_left == 0)
                s.volume = s.target[Index(Control::Volume)];
        }
        const float l = Constrain(stmlib::SoftLimit(s.aux[i] * 0.5f), -1.0f, 1.0f);
        const float r = Constrain(stmlib::SoftLimit(s.main[i] * 0.5f), -1.0f, 1.0f);
        left[i] = l * s.volume;
        right[i] = r * s.volume;
    }
}

bool Engine::Gate() const {
    for(const Impl::Voice& v : impl_->voice)
        if(v.last_gate)
            return true;
    return false;
}

int Engine::SoundingNote() const {
    return impl_->voice[impl_->latest].note;
}

int Engine::HeldCount() const {
    if(impl_->polyphony == 1)
        return impl_->held_count;
    int count = 0;
    for(const Impl::Voice& v : impl_->voice)
        count += v.gate ? 1 : 0;
    return count;
}

float Engine::Strength() const {
    return impl_->voice[impl_->latest].strength;
}

float Engine::Pitch() const {
    return impl_->voice[impl_->latest].pitch;
}

float Engine::ExciterLevel() const {
    return impl_->prepared ? impl_->voice[0].part.exciter_level() : 0.0f;
}

float Engine::ResonatorLevel() const {
    return impl_->prepared ? impl_->voice[0].part.resonator_level() : 0.0f;
}

std::uint64_t Engine::RestartCount() const {
    return impl_->restarts;
}

std::uint64_t Engine::RenderedQuanta() const {
    return impl_->quanta;
}

std::size_t Engine::StateBytes() {
    return sizeof(Impl);
}

void Engine::InjectFaultForTest() {
    impl_->inject_fault = true;
}

} // namespace elements_synth
