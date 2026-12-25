// Layer 2 of the Elements instrument: the modal synthesis DSP (layer 1, the
// adapted Mutable Instruments code in ../core) made playable from notes and
// controls. Free of plug-in framework and DSP types, so that it can serve a
// VST3 shell here and firmware elsewhere.
//
// What it adds to the DSP:
//  * a monophonic voice with last-note priority: one gate, one pitch; or, by
//    choice, up to sixteen voices, each a complete DSP part of its own with
//    its key's gate and pitch, summed (see SetPolyphony);
//  * the smoothing of the pots that the hardware does in its control reader;
//  * key velocity as the hardware's STRENGTH, the pitch wheel as its FM input;
//  * the output conversion of the hardware, without the 16-bit rounding, and
//    a volume;
//  * a guard that restarts the DSP should it ever produce a non-finite sample.
//
// The engine renders quanta of 0.5 ms: Quantum() samples at SampleRate().
// Everything is meant for one thread; Prepare() allocates, nothing else does.
#pragma once

#include "controls.h"

#include <cstdint>
#include <memory>

namespace elements_synth {

constexpr const char* kEngineVersion = "0.2.3";

// Which key a note belongs to, beyond its pitch: a host can hold two notes of
// one pitch at the same time and let them go one by one. `id` is the host's
// own number for the note, or kNoId if it has none; every other value is a
// number, the negative ones too (VST3 keeps -10000 to -1000 for numbers that
// a plug-in makes up, EL-R13). Number, channel and pitch together are the
// key.
struct NoteKey {
    static constexpr std::int32_t kNoId = -1;
    std::int32_t id = kNoId;
    std::uint8_t channel = 0;
};

class Engine {
  public:
    // The largest quantum: 48 samples at 96 kHz.
    static constexpr int kMaxQuantum = 48;
    // The most voices there can be.
    static constexpr int kMaxVoices = 16;
    // Notes held down at once that are remembered for last-note priority.
    static constexpr int kHeldNotes = 16;
    // Keys that lost their voice while still down, remembered until they go
    // up (see NoteOff).
    static constexpr int kLostKeys = 32;
    static constexpr std::uint32_t kDefaultSeed = 0x21; // of the exciters' random generator
    // The pots glide like the hardware's: this much of the way per quantum.
    static constexpr float kPotSmoothing = 0.01f;
    // The pitch wheel, like the hardware's FM input.
    static constexpr float kBendSmoothing = 0.5f;
    // The volume reaches its value over this many quanta, linearly.
    static constexpr int kVolumeRampQuanta = 10;

    Engine();
    ~Engine();
    Engine(const Engine&) = delete;
    Engine& operator=(const Engine&) = delete;

    // True for 48000 (the rate the instrument is made for), 96000 and 32000
    // (the rate of the hardware, for comparisons with the original code).
    static bool SupportedRate(double sample_rate);

    // Sets the sample rate, allocates and resets. False for an unsupported
    // rate; the engine then stays as it was. Not for the audio thread.
    bool Prepare(double sample_rate);
    bool Prepared() const;
    double SampleRate() const;
    // Samples per Render() call: 24 at 48 kHz, 48 at 96 kHz, 16 at 32 kHz.
    int Quantum() const;

    // Silence: the DSP from scratch, no key held, the wheel centred, every
    // control at its target, the random generator at `seed`. Does not
    // allocate.
    void Reset(std::uint32_t seed = kDefaultSeed);

    // The number of voices, 1 to kMaxVoices; 1 at the start, and kept by
    // Reset(). With one voice the engine is the monophonic instrument,
    // sample for sample. With more, every key has a voice of its own: the
    // one it had before if it is struck again, else one of its pitch whose
    // key is up, else any whose key is up, the one let go longest ago; with
    // every key down the voice struck longest ago gives way. A voice rings on
    // after its key went up. All voices share the controls and the pitch
    // wheel. Voices that are silent cost nothing (the first one excepted,
    // which always runs).
    //
    // A change acts at the next quantum. Voices that stay go on untouched;
    // those that go fade out within 4 ms and their keys are forgotten. A
    // voice that is wanted again while it still fades out is not given up
    // for it: a key waits on it for the rest of the fade, then strikes. The
    // fade is that of the tone the voice played last: a key that waits, or
    // one struck just before the voice went and never rendered, has no part
    // in it. Does not allocate.
    void SetPolyphony(int voices);
    int Polyphony() const;

    // A control, 0..1 (see controls.h). It glides to the value as the
    // hardware's pots do; Coarse, Freeze and Velocity act at the next quantum.
    void SetControl(Control control, float value);
    // The same at once, without a glide: for a start from a known state.
    void JumpControl(Control control, float value);
    float ControlTarget(Control control) const;

    // A key goes down, velocity 1..127. With one voice it becomes the
    // sounding note; if the gate is already open it closes for one quantum,
    // so that every key strikes. Other notes and velocities are ignored.
    // Two notes of one pitch with different keys are two keys: with more
    // than one voice each has its own.
    void NoteOn(unsigned note, unsigned velocity, NoteKey key = {});
    // A key goes up. With one voice: if it was the sounding one, the most
    // recent key still held takes over without a new strike; with none left
    // the gate closes. With more voices the gate of the key's voice closes.
    // Only this key goes up, whatever else plays its pitch. A release
    // without the host's number for a note that came with one lets go the
    // oldest such note of its channel and pitch.
    //
    // A key that lost its voice while it was down (its voice was taken by
    // another key, went with a smaller number of voices, or the key was the
    // seventeenth remembered with one voice) stays silent, but is not
    // forgotten: its release is its own and lets go no other key, also where
    // it comes without the number and so counts as the oldest of its pitch
    // (EL-R14). kLostKeys of them are remembered; beyond that the one
    // remembered longest is dropped, and a release without a number that was
    // meant for it is taken for the next oldest note of its pitch, silent or
    // sounding: a note of that pitch may then end one release early.
    void NoteOff(unsigned note, NoteKey key = {});
    void AllNotesOff();
    // The pitch wheel, in semitones.
    void SetPitchBend(float semitones);
    void JumpPitchBend(float semitones);

    // The next Quantum() samples of each channel.
    void Render(float* left, float* right);

    // For tests and diagnostics. With more than one voice, note, strength
    // and pitch are those of the voice struck last.
    bool Gate() const;              // as the DSP saw it in the last quantum: of any voice
    int SoundingNote() const;       // the key that sets the pitch, -1 before the first
    int HeldCount() const;          // keys remembered; with more voices, gates held open
    int ActiveVoices() const;       // voices rendered in the last quantum
    float Strength() const;
    float Pitch() const;            // of the last quantum: MIDI note with tuning, without the wheel
    float ExciterLevel() const;     // the hardware's two meters, 0..1, of the first voice
    float ResonatorLevel() const;
    std::uint64_t RestartCount() const; // times the guard had to restart the DSP
    std::uint64_t RenderedQuanta() const;
    static std::size_t StateBytes();

    // For tests only: makes the next Render() see a non-finite sample.
    void InjectFaultForTest();

  private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace elements_synth
