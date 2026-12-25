#pragma once

#include "dry_engine.h"
#include "engine_bridge.h"
#include "parameter_state.h"
#include "parameters.h"
#include "spsc_queue.h"
#include "stream_adapter.h"

#include "public.sdk/source/vst/vstaudioeffect.h"

#include <array>
#include <atomic>
#include <bitset>
#include <chrono>

namespace torus_classic {

// Audio side of the plug-in (layer 4): MIDI notes and parameter changes in,
// dry stereo audio out; the screen keyboard's notes also out as MIDI. Owns
// one engine, the bridge with the modulation in it, and one streaming adapter.
//
// Threads. The engine and the adapter are touched by process() and, while the
// host is not processing, by setupProcessing() and setActive(). Everything
// that comes from other threads is handed over without locks on the audio
// side: parameter values and loaded states through ParameterState, screen
// keyboard notes through a bounded queue.
class Processor : public Steinberg::Vst::AudioEffect {
  public:
    Processor();

    static Steinberg::FUnknown* createInstance(void*) {
        return static_cast<Steinberg::Vst::IAudioProcessor*>(new Processor());
    }

    Steinberg::tresult PLUGIN_API initialize(Steinberg::FUnknown* context) SMTG_OVERRIDE;
    Steinberg::tresult PLUGIN_API setBusArrangements(Steinberg::Vst::SpeakerArrangement* inputs,
                                                     Steinberg::int32 numIns,
                                                     Steinberg::Vst::SpeakerArrangement* outputs,
                                                     Steinberg::int32 numOuts) SMTG_OVERRIDE;
    Steinberg::tresult PLUGIN_API canProcessSampleSize(Steinberg::int32 symbolicSampleSize)
        SMTG_OVERRIDE;
    Steinberg::tresult PLUGIN_API setupProcessing(Steinberg::Vst::ProcessSetup& setup)
        SMTG_OVERRIDE;
    // Activation is the documented reset: silence, no waiting notes, time zero.
    Steinberg::tresult PLUGIN_API setActive(Steinberg::TBool state) SMTG_OVERRIDE;
    Steinberg::tresult PLUGIN_API process(Steinberg::Vst::ProcessData& data) SMTG_OVERRIDE;
    // The delay of the sample rate conversion; 0 at 48 kHz. It depends on the
    // sample rate alone, which the host only changes while the plug-in is
    // inactive, and is valid from setupProcessing() on.
    Steinberg::uint32 PLUGIN_API getLatencySamples() SMTG_OVERRIDE;
    // Resonators ring on after the last note, at Damping 0 without end. A
    // fixed value: hosts read the tail when they set up processing, not after
    // every block.
    Steinberg::uint32 PLUGIN_API getTailSamples() SMTG_OVERRIDE {
        return Steinberg::Vst::kInfiniteTail;
    }
    // Loading a state is the other documented reset; it takes effect at the
    // start of the next process() call, on the audio thread. Screen keyboard
    // notes struck before the load are dropped with it.
    Steinberg::tresult PLUGIN_API setState(Steinberg::IBStream* state) SMTG_OVERRIDE;
    Steinberg::tresult PLUGIN_API getState(Steinberg::IBStream* state) SMTG_OVERRIDE;
    // Notes from the screen keyboard arrive here, on the host's UI thread.
    Steinberg::tresult PLUGIN_API notify(Steinberg::Vst::IMessage* message) SMTG_OVERRIDE;

    static constexpr std::size_t kKeyboardQueueSize = 64;
    // A screen keyboard note that no process() call with audio has picked up
    // after this time is discarded: keys clicked while the host is not
    // rendering do not sound later.
    static constexpr std::chrono::milliseconds kKeyboardNoteLifetime{500};

    // For tests.
    const StreamAdapter& Adapter() const { return adapter_; }
    const DryEngine& Engine() const { return engine_; }
    const EngineBridge& Bridge() const { return bridge_; }
    bool GateHeld() const { return gate_sent_; }

    // The host's song position may differ this much, in seconds, from where
    // the modulation believes the song to be before it is told again: above
    // what a host's own rounding brings, so that a steady song never triggers
    // it. A jump the host's sample count shows is told whatever its size.
    static constexpr double kSongResyncSeconds = 0.001;
    // The sample count of a steady song may be off by this much, where a host
    // derives it from musical time.
    static constexpr Steinberg::int64 kSongJumpSamples = 1;
    // While the sample count runs on and the tempo stays, the song cannot
    // leave the modulation's own count: a difference up to this much, in
    // quarter notes, is taken for a position the host rounds coarsely (a tick
    // of the MIDI clock is 1/24). Only one that has kept to its side for this
    // long, in seconds and in blocks, is a drift and is made good.
    static constexpr double kSongCoarseBeats = 0.05;
    static constexpr double kSongDriftSeconds = 1.0;
    static constexpr int kSongDriftBlocks = 64;
    // Notes with a number of their own that can be held at once; beyond
    // that, those of one channel and pitch count as one, the last struck.
    static constexpr std::size_t kNumberedNotes = 256;
    // How often the window hears what a modulated knob sounds like, and by
    // how much the value has to have moved.
    static constexpr double kMeterSeconds = 0.03;
    static constexpr float kMeterStep = 0.002f;

  private:
    using Clock = std::chrono::steady_clock;
    // A strike of a screen key. Releases do not travel in the queue.
    struct KeyboardNote {
        std::uint8_t note = 0;
        std::uint8_t velocity = 0;
        std::uint32_t number = 0; // counts the strikes of this key, from 1
        Clock::time_point struck{};
    };

    // Engine and adapter from scratch, the parameters at the given values.
    void Restart(const ParameterState::Values& values);
    void ApplyLoadedState(const ParameterState::Loaded& loaded);
    void QueueParameter(Steinberg::int32 offset, Steinberg::Vst::ParamID id, double value);
    void ReadParameterChanges(Steinberg::Vst::IParameterChanges& changes,
                              Steinberg::int32 num_samples);
    void ReadKeyboard(Steinberg::Vst::IEventList* output);
    // A screen key to the host's MIDI output; velocity 0 is its release.
    // False if the host did not take it.
    bool SendKey(Steinberg::Vst::IEventList* output, int note, int velocity);
    // Whether the given strike of a key, and every one before, has been let go.
    bool Released(std::size_t key, std::uint32_t strike) const;
    void ReadEvents(Steinberg::Vst::IEventList& events, Steinberg::int32 num_samples);
    // Tempo and song position for the modulation, at the start of the block.
    void ReadTransport(const Steinberg::Vst::ProcessContext* context,
                       Steinberg::int32 num_samples);
    // Whether a position `off` quarter notes from the modulation's own count
    // has been a drift for long enough; `make_good` is then what it has been
    // off by at the least. For a song whose sample count and tempo are steady.
    bool SongDrifted(double off, double tolerance, Steinberg::int32 num_samples,
                     double& make_good);
    // A MIDI note begins or ends, for the envelope's gate. EndNote is false
    // if no such note is held.
    void HoldNote(Steinberg::int32 id, Steinberg::int32 channel, Steinberg::int32 pitch);
    bool EndNote(Steinberg::int32 id, Steinberg::int32 channel, Steinberg::int32 pitch);
    // Tells the modulation whether any key is held, if that changed.
    void UpdateGate(Steinberg::int32 offset);
    // The values of the modulated knobs to the window, now and then.
    void WriteMeters(Steinberg::Vst::ProcessData& data);
    void Render(Steinberg::Vst::ProcessData& data);

    DryEngine engine_;
    EngineBridge bridge_{engine_};
    StreamAdapter adapter_{bridge_};
    std::atomic<Steinberg::uint32> latency_{0};

    // The normalized values of the parameters 100..147 and the hand-over of
    // loaded states, see parameter_state.h.
    ParameterState state_;

    SpscQueue<KeyboardNote, kKeyboardQueueSize> keyboard_notes_;
    // Keyboard notes struck up to this moment belong to the time before the
    // last loaded state and are not played. Owned by the audio thread.
    Clock::time_point keyboard_valid_after_{};
    // Per key: strikes accepted so far (the UI thread's alone), and that
    // count as it was at the key's last release (written by the UI thread,
    // read by the audio thread).
    std::array<std::uint32_t, 128> key_struck_{};
    std::array<std::atomic<std::uint32_t>, 128> key_released_{};
    // Owned by the audio thread: screen keys the host has a note-on for and
    // no note-off yet, the strike that note-on belongs to, and keys whose
    // note-off the host has to get although they have not been let go.
    std::bitset<128> held_keys_;
    std::array<std::uint32_t, 128> sent_strike_{};
    std::bitset<128> release_due_;
    bool release_held_keys_ = false;

    // For the modulation's envelope: the keys that are down. MIDI notes the
    // host numbers (noteId) one by one, in the order they were struck, so two
    // of the same pitch are two; those without a number by channel and pitch.
    // Screen keys by pitch, with the strike that pressed them (see
    // Released()). Owned by the audio thread.
    struct NumberedNote {
        Steinberg::int32 id = -1;
        std::uint16_t key = 0; // channel * 128 + pitch
    };
    std::array<NumberedNote, kNumberedNotes> numbered_held_{};
    std::size_t numbered_count_ = 0;
    // Numbered notes beyond that room: per channel and pitch the number of
    // the last one struck, -1 for none. A note is in one of the two, never in
    // both, so its release always finds the one place it is held in.
    std::array<Steinberg::int32, 16 * 128> overflow_id_{};
    std::size_t overflow_count_ = 0;
    std::bitset<16 * 128> midi_held_;
    std::bitset<128> screen_held_;
    std::array<std::uint32_t, 128> screen_strike_{};
    bool gate_sent_ = false;
    // What the modulation was told about the song last, and where it now
    // believes the song to be.
    double tempo_sent_ = kModDefaultTempo;
    bool playing_sent_ = false;
    double song_clock_ = 0.0;
    // The host's sample count as it has to be at the next block. The count
    // and the position at the start of the last block with samples, and that
    // block's length.
    Steinberg::int64 song_samples_ = 0;
    Steinberg::int64 block_count_ = 0;
    double block_position_ = 0.0;
    Steinberg::int32 block_samples_ = 0;
    // A difference under observation, see SongDrifted(): its smallest value
    // so far, and for how long.
    double drift_least_ = 0.0;
    Steinberg::int64 drift_samples_ = 0;
    int drift_blocks_ = 0;
    // What the window was told last, and the samples until it is told again.
    std::array<float, kMeterCount> meter_sent_{};
    Steinberg::int64 meter_wait_ = 0;

    // process() renders through these in pieces, then converts to the host's
    // sample format.
    static constexpr int kChunk = 256;
    std::array<float, kChunk> chunk_left_{}, chunk_right_{};
};

} // namespace torus_classic
