// Tests of Torus Classic through its VST3 interfaces: the processor against
// the pinned firmware engine, block sizes and sample formats, sample rates,
// several instances, life cycle and state, the controller's parameters and
// MIDI map, and the editor in a real window with a host stand-in.

#define TEST_SUPPORT_COUNT_ALLOCATIONS
#include "test_support.h"

#include "controller.h"
#include "editor.h"
#include "parameter_state.h"
#include "parameters.h"
#include "processor.h"
#include "reference_api.h"
#include "value_text.h"
#include "view_layout.h"
#include "widgets.h"

#include "public.sdk/source/common/memorystream.h"
#include "public.sdk/source/vst/hosting/eventlist.h"
#include "public.sdk/source/vst/hosting/hostclasses.h"
#include "public.sdk/source/vst/hosting/parameterchanges.h"
#include "public.sdk/source/vst/hosting/processdata.h"
#include "public.sdk/source/vst/utility/stringconvert.h"
#include "pluginterfaces/gui/iplugview.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"
#include "vstgui/lib/cframe.h"
#include "vstgui/lib/controls/cknob.h"
#include "vstgui/lib/events.h"

#include <windows.h>
#include <xmmintrin.h>

#include <algorithm>
#include <atomic>
#include <bitset>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <functional>
#include <limits>
#include <memory>
#include <string>
#include <thread>
#include <tuple>
#include <utility>
#include <vector>

using namespace Steinberg;
using namespace Steinberg::Vst;
using namespace torus_classic;
using namespace test_support;
using torus_classic_reference::FirmwareSynth;

// In a plug-in the SDK's DLL entry point defines this handle and calls
// InitModule(). The test links the plug-in's classes into an executable, so it
// has to provide both itself (see main).
void* moduleHandle = nullptr;
bool InitModule();
bool DeinitModule();

namespace {

constexpr int kQ = DryEngine::kQuantum;
constexpr int kBlockSizes[] = {1, 7, 12, 16, 48, 64, 333, 1024, 2048};
constexpr double kRates[] = {44100.0, 48000.0, 88200.0, 96000.0, 192000.0};
constexpr int kVaryingBlocks[] = {64, 1, 333, 12, 7, 2048, 16, 48, 5, 1024, 13, 256, 3, 11, 480};

// --- A minimal host around one processor ------------------------------------

struct Ev {
    enum Kind { kNoteOn, kNoteOff, kParam };
    std::int64_t sample;
    Kind kind;
    int a;        // pitch or parameter id
    double value; // velocity (0..1) or normalized value
    int id = -1;  // a note's own number; -1 for none
};
using HostScore = std::vector<Ev>;

Ev NoteOn(std::int64_t sample, int pitch, int velocity) {
    return {sample, Ev::kNoteOn, pitch, velocity / 127.0};
}
Ev NoteOff(std::int64_t sample, int pitch) {
    return {sample, Ev::kNoteOff, pitch, 0.5};
}
// The same with a number of the note's own.
Ev NoteOnAs(std::int64_t sample, int pitch, int velocity, int id) {
    return {sample, Ev::kNoteOn, pitch, velocity / 127.0, id};
}
Ev NoteOffAs(std::int64_t sample, int pitch, int id) {
    return {sample, Ev::kNoteOff, pitch, 0.5, id};
}
Ev Param(std::int64_t sample, ParamID id, double value) {
    return {sample, Ev::kParam, static_cast<int>(id), value};
}

struct HostConfig {
    double rate = 48000.0;
    int max_block = 2048;
    bool double_precision = false;
    int32 mode = kRealtime;
};

// Where the processor writes what the window should hear: a host's output
// parameter changes. It asks for no memory while the processor writes, so
// the allocation count around process() stays the plug-in's own.
class OutputQueue : public IParamValueQueue {
  public:
    ParamID id = 0;
    int32 points = 0, offset = 0;
    ParamValue value = 0.0;

    ParamID PLUGIN_API getParameterId() override { return id; }
    int32 PLUGIN_API getPointCount() override { return points; }
    tresult PLUGIN_API getPoint(int32 index, int32& sample_offset, ParamValue& v) override {
        if(index != 0 || points == 0)
            return kResultFalse;
        sample_offset = offset;
        v = value;
        return kResultOk;
    }
    tresult PLUGIN_API addPoint(int32 sample_offset, ParamValue v, int32& index) override {
        offset = sample_offset;
        value = v;
        points = 1;
        index = 0;
        return kResultOk;
    }
    tresult PLUGIN_API queryInterface(const TUID, void**) override { return kNoInterface; }
    uint32 PLUGIN_API addRef() override { return 1; }
    uint32 PLUGIN_API release() override { return 1; }
};

class OutputChanges : public IParameterChanges {
  public:
    std::array<OutputQueue, 16> queues;
    int32 used = 0;

    int32 PLUGIN_API getParameterCount() override { return used; }
    IParamValueQueue* PLUGIN_API getParameterData(int32 index) override {
        return index >= 0 && index < used ? &queues[static_cast<std::size_t>(index)] : nullptr;
    }
    IParamValueQueue* PLUGIN_API addParameterData(const ParamID& id, int32& index) override {
        for(int32 i = 0; i < used; ++i)
            if(queues[static_cast<std::size_t>(i)].id == id) {
                index = i;
                return &queues[static_cast<std::size_t>(i)];
            }
        if(used >= static_cast<int32>(queues.size()))
            return nullptr;
        index = used++;
        queues[static_cast<std::size_t>(index)] = OutputQueue();
        queues[static_cast<std::size_t>(index)].id = id;
        return &queues[static_cast<std::size_t>(index)];
    }
    tresult PLUGIN_API queryInterface(const TUID, void**) override { return kNoInterface; }
    uint32 PLUGIN_API addRef() override { return 1; }
    uint32 PLUGIN_API release() override { return 1; }
};

class PluginHost {
  public:
    explicit PluginHost(const HostConfig& config, HostScore score = {})
    : config_(config), score_(std::move(score)), events_(4096), changes_(kParamCount) {
        processor = owned(new Processor());
        CHECK(processor->initialize(nullptr) == kResultOk);
        Setup(config.rate);
        CHECK(processor->setActive(true) == kResultOk);
        processor->setProcessing(true);
    }
    ~PluginHost() {
        processor->setProcessing(false);
        CHECK(processor->setActive(false) == kResultOk);
        CHECK(processor->terminate() == kResultOk);
    }
    PluginHost(const PluginHost&) = delete;
    PluginHost& operator=(const PluginHost&) = delete;

    // setupProcessing as a host does it, while the processor is inactive.
    void Setup(double rate) {
        config_.rate = rate;
        const int32 size = config_.double_precision ? kSample64 : kSample32;
        CHECK(processor->canProcessSampleSize(size) == kResultTrue);
        ProcessSetup setup{config_.mode, size, config_.max_block, rate};
        CHECK(processor->setupProcessing(setup) == kResultOk);
        data_.unprepare();
        CHECK(data_.prepare(*processor.get(), config_.max_block, size));
        CHECK(data_.numOutputs == 1 && data_.outputs[0].numChannels == 2);
        data_.processMode = config_.mode;
        data_.inputEvents = &events_;
        data_.inputParameterChanges = &changes_;
        data_.outputParameterChanges = &output_;
        // What the plug-in asks for of the song: it gets no more than that.
        const FUnknownPtr<IProcessContextRequirements> asks(processor->unknownCast());
        CHECK(asks);
        requirements_ = asks->getProcessContextRequirements();
    }

    // The host's song from now on: its tempo, whether it plays, and where it
    // stands (in quarter notes) at the current sample. A playing song moves
    // on with the samples.
    // `seek` is false where the position differs because the tempo moved
    // within the last block: the sample count then runs on.
    void SetTransport(bool playing, double tempo, double quarter_notes, bool seek = true) {
        // The sample count jumps with the position, not with the tempo.
        if(seek)
            song_samples_ += std::llround((quarter_notes - SongPosition()) * 60.0
                                          / (tempo > 0.0 ? tempo : 120.0) * config_.rate);
        transport_ = true;
        playing_ = playing;
        tempo_ = tempo;
        song_start_ = quarter_notes;
        song_start_sample_ = position;
    }
    // A host that tells nothing about its song.
    void NoTransport() { transport_ = false; }
    // A host whose sample count always reads 0.
    void NoSampleCount() { sample_count_ = false; }
    // A host that rounds the position down to a multiple of this.
    void RoundPosition(double quarter_notes) { position_grid_ = quarter_notes; }
    // A host that names another tempo than the song has.
    void NameTempo(double tempo) { named_tempo_ = tempo; }
    double SongPosition() const {
        return playing_ ? song_start_
                              + static_cast<double>(position - song_start_sample_) * tempo_
                                    / (60.0 * config_.rate)
                        : song_start_;
    }

    void AddScore(const HostScore& more) { score_.insert(score_.end(), more.begin(), more.end()); }

    // One process() call of `frames` samples, with the score's events of
    // that span. `frames` may be 0: a parameter flush.
    void Process(int frames) {
        CHECK(frames <= config_.max_block);
        events_.clear();
        changes_.clearQueue();
        const std::int64_t end = position + std::max(frames, 1);
        for(; next_ < score_.size() && score_[next_].sample < end; ++next_) {
            const Ev& ev = score_[next_];
            const auto offset = static_cast<int32>(ev.sample - position);
            if(ev.kind == Ev::kParam) {
                int32 index = 0;
                IParamValueQueue* queue =
                    changes_.addParameterData(static_cast<ParamID>(ev.a), index);
                CHECK(queue && queue->addPoint(offset, ev.value, index) == kResultOk);
            } else {
                Event event{};
                event.sampleOffset = offset;
                if(ev.kind == Ev::kNoteOn) {
                    event.type = Event::kNoteOnEvent;
                    event.noteOn.pitch = static_cast<int16>(ev.a);
                    event.noteOn.velocity = static_cast<float>(ev.value);
                    event.noteOn.noteId = ev.id;
                } else {
                    event.type = Event::kNoteOffEvent;
                    event.noteOff.pitch = static_cast<int16>(ev.a);
                    event.noteOff.velocity = static_cast<float>(ev.value);
                    event.noteOff.noteId = ev.id;
                }
                CHECK(events_.addEvent(event) == kResultOk);
            }
        }
        data_.numSamples = frames;
        data_.outputs[0].silenceFlags = 0;
        context_ = {};
        if(transport_) {
            context_.sampleRate = config_.rate;
            context_.projectTimeSamples = sample_count_ ? song_samples_ : 0;
            if(requirements_ & IProcessContextRequirements::kNeedTempo) {
                context_.state |= ProcessContext::kTempoValid;
                context_.tempo = named_tempo_ > 0.0 ? named_tempo_ : tempo_;
            }
            if(requirements_ & IProcessContextRequirements::kNeedProjectTimeMusic) {
                context_.state |= ProcessContext::kProjectTimeMusicValid;
                context_.projectTimeMusic =
                    position_grid_ > 0.0
                        ? std::floor(SongPosition() / position_grid_ + 1e-9) * position_grid_
                        : SongPosition();
            }
            if(playing_ && (requirements_ & IProcessContextRequirements::kNeedTransportState))
                context_.state |= ProcessContext::kPlaying;
        }
        data_.processContext = transport_ ? &context_ : nullptr;
        output_.used = 0;
        {
            const AllocationProbe probe; // only the plug-in's own work
            CHECK(processor->process(data_) == kResultOk);
            allocations += probe.Count();
        }
        for(int32 i = 0; i < output_.used; ++i) {
            const OutputQueue& queue = output_.queues[static_cast<std::size_t>(i)];
            CHECK(queue.points == 1 && queue.offset >= 0 && queue.offset < std::max(frames, 1));
            meters.push_back({queue.id, queue.value});
        }
        bool silent = true;
        for(int i = 0; i < frames; ++i) {
            const double l = config_.double_precision ? data_.outputs[0].channelBuffers64[0][i]
                                                      : data_.outputs[0].channelBuffers32[0][i];
            const double r = config_.double_precision ? data_.outputs[0].channelBuffers64[1][i]
                                                      : data_.outputs[0].channelBuffers32[1][i];
            CHECK(std::isfinite(l) && std::isfinite(r));
            // 64-bit buffers carry the engine's float values, converted.
            CHECK(static_cast<double>(static_cast<float>(l)) == l);
            left.push_back(static_cast<float>(l));
            right.push_back(static_cast<float>(r));
            silent = silent && l == 0.0 && r == 0.0;
        }
        if(frames > 0)
            CHECK((data_.outputs[0].silenceFlags == 3) == silent); // the flags tell the truth
        position += frames;
        if(playing_)
            song_samples_ += frames;
    }

    template <typename NextBlock>
    void Run(std::int64_t total, NextBlock next_block) {
        const std::int64_t end = position + total;
        while(position < end)
            Process(static_cast<int>(std::min<std::int64_t>(
                std::min<std::int64_t>(next_block(), config_.max_block), end - position)));
    }
    void Run(std::int64_t total, int block = 64) {
        Run(total, [block] { return block; });
    }

    std::vector<float> Stereo() const {
        std::vector<float> both = left;
        both.insert(both.end(), right.begin(), right.end());
        return both;
    }
    void Clear() {
        left.clear();
        right.clear();
    }

    IPtr<Processor> processor;
    std::vector<float> left, right;
    // What the processor told the window: parameter and value, in order.
    std::vector<std::pair<ParamID, double>> meters;
    std::int64_t position = 0;
    std::uint64_t allocations = 0;

  private:
    HostConfig config_;
    HostScore score_;
    std::size_t next_ = 0;
    HostProcessData data_;
    EventList events_;
    ParameterChanges changes_;
    OutputChanges output_;
    ProcessContext context_{};
    bool transport_ = false, playing_ = false;
    double tempo_ = 120.0, song_start_ = 0.0;
    std::int64_t song_start_sample_ = 0, song_samples_ = 0;
    bool sample_count_ = true;
    double position_grid_ = 0.0, named_tempo_ = 0.0;
    uint32 requirements_ = 0;
};

struct VaryingBlocks {
    std::size_t at = 0;
    int operator()() { return kVaryingBlocks[at++ % std::size(kVaryingBlocks)]; }
};

// A performance in host samples at `rate`: notes on and around block and
// quantum boundaries, chords denser than four per quantum, every parameter
// moving, bends and model changes, note-offs in between.
// max_volume caps the Volume moves (the firmware comparison keeps the output
// below the limiter's ceiling with it); with_filter adds moves of the
// output filter, which the firmware does not have.
// with_polyphony adds changes of the number of voices: sixteen from the
// start, then down and up again while notes ring. The firmware has four.
HostScore Performance(double rate, std::int64_t total, std::uint32_t seed,
                      double max_volume = 1.0, bool with_filter = true,
                      bool with_polyphony = false) {
    HostScore score;
    Lcg random(seed);
    const auto scaled = [rate](std::int64_t at_48k) {
        return static_cast<std::int64_t>(at_48k * rate / 48000.0);
    };
    for(std::int64_t t : {0, 1, 11, 12, 13, 47, 48, 63, 64, 65, 332, 333, 334, 1023, 1024, 2047,
                          2048, 2049})
        score.push_back(NoteOn(t, 48 + static_cast<int>(t % 36), 100));
    for(int i = 0; i < 9; ++i)
        score.push_back(NoteOn(scaled(3000), 40 + 4 * i, 110));
    std::int64_t t = scaled(3500);
    while(true) {
        t += 1 + static_cast<std::int64_t>(random.Below(1400) * rate / 48000.0);
        if(t >= total)
            break;
        const std::uint32_t kind = random.Below(12);
        if(kind < 5) {
            const std::uint32_t count = 1 + random.Below(4);
            for(std::uint32_t i = 0; i < count; ++i)
                score.push_back(NoteOn(t, static_cast<int>(random.Below(128)),
                                       1 + static_cast<int>(random.Below(127))));
        } else if(kind < 6) {
            score.push_back({t, Ev::kNoteOff, static_cast<int>(random.Below(128)), 0.5});
        } else if(kind < 10) {
            static constexpr ParamID kMoving[] = {kParamTune,     kParamStructure, kParamBrightness,
                                                  kParamDamping,  kParamPosition,  kParamExcitation,
                                                  kParamVolume};
            const ParamID moved = kMoving[random.Below(7)];
            const double value = random.Unit();
            score.push_back(Param(t, moved, moved == kParamVolume ? value * max_volume : value));
        } else if(kind < 11) {
            const std::uint32_t which = random.Below(4);
            if(which == 0)
                score.push_back(Param(t, kParamTuneFree, random.Below(2) ? 1.0 : 0.0));
            else if(which == 1 && with_filter)
                score.push_back(Param(t, kParamFilter, random.Unit()));
            else
                score.push_back(Param(t, kParamPitchBend, random.Unit()));
        } else if(random.Below(3) == 0) {
            score.push_back(Param(t, kParamModel, random.Unit()));
        }
    }
    if(with_polyphony) {
        static constexpr int kChoices[] = {2, 1, 2, 0, 2, 1, 0, 2};
        for(std::size_t i = 0; i < std::size(kChoices); ++i)
            score.push_back(
                Param(total * static_cast<std::int64_t>(i) / std::int64_t{std::size(kChoices)} + (i ? 5 : 0),
                      kParamPolyphony, PolyphonyNormalized(kChoices[i])));
        std::stable_sort(score.begin(), score.end(),
                         [](const Ev& a, const Ev& b) { return a.sample < b.sample; });
    }
    return score;
}

// --- The processor against the firmware engine, at 48 kHz --------------------
//
// At 48 kHz the adapter converts nothing. With the output filter open and the
// level below the limiter's ceiling, the output stage passes every sample as
// it came, so the plug-in must deliver the firmware engine's dry output with
// every event applied on the first quantum at or after its sample. The
// plug-in's own mappings apply on the way in: Damping is mirrored, and Tune
// is rounded to semitones unless free tuning is on. The firmware engine is prepared as in the engine test
// (Dry/Wet set to 0, then silence until its smoothing has reached exactly 0);
// the plug-in renders the same span of silence.
//
// Tolerance, fixed before the first run. The plug-in renders with denormal
// numbers flushed to zero (see StreamAdapter). With the firmware engine put
// in the same mode, every sample must compare equal (==). Left in the default
// mode it may differ where one of them holds a denormal: by sums of values
// below FLT_MIN (1.2e-38); the bound used is 1e-30.

constexpr std::int64_t kWarmUpQuanta = 400;

class FlushDenormals {
  public:
    explicit FlushDenormals(bool on) : saved_(_mm_getcsr()) {
        if(on)
            _mm_setcsr(saved_ | 0x8040u);
    }
    ~FlushDenormals() { _mm_setcsr(saved_); }

  private:
    unsigned int saved_;
};

std::vector<float> RenderFirmware(const HostScore& score, std::int64_t total, bool flush) {
    using namespace torus_classic_reference;
    const FlushDenormals mode(flush);
    FirmwareSynth firmware;
    firmware.Reset(DryEngine::kDefaultSeed);
    firmware.Set(kWet, 0.0f);
    float l[kQ], r[kQ];
    for(std::int64_t q = 0; q < kWarmUpQuanta; ++q)
        firmware.Render(l, r);
    CHECK(firmware.Current(kWet) == 0.0f);
    std::vector<float> left, right;
    std::size_t next = 0;
    float tune = static_cast<float>(kDefaultTune);
    bool tune_free = false;
    const auto set_tune = [&] {
        firmware.Set(kFrequency, static_cast<float>(TuneSounding(tune, tune_free)));
    };
    for(std::int64_t quantum = 0; quantum * kQ < total; ++quantum) {
        // The events of this quantum: those at samples (quantum-1)*12+1 .. quantum*12.
        for(; next < score.size() && (score[next].sample + kQ - 1) / kQ <= quantum; ++next) {
            const Ev& ev = score[next];
            if(ev.kind == Ev::kNoteOn) {
                firmware.NoteOn(static_cast<unsigned>(ev.a),
                                static_cast<unsigned>(std::lround(ev.value * 127.0)));
            } else if(ev.kind == Ev::kParam) {
                const auto value = static_cast<float>(ev.value);
                switch(ev.a) {
                    case kParamTune:
                        tune = value;
                        set_tune();
                        break;
                    case kParamTuneFree:
                        tune_free = IsOn(ev.value);
                        set_tune();
                        break;
                    case kParamStructure: firmware.Set(kStructure, value); break;
                    case kParamBrightness: firmware.Set(kBrightness, value); break;
                    case kParamDamping:
                        firmware.Set(kDamping, static_cast<float>(EngineDamping(ev.value)));
                        break;
                    case kParamPosition: firmware.Set(kPosition, value); break;
                    case kParamExcitation: firmware.Set(kExcitation, value); break;
                    case kParamVolume: firmware.Set(kMaster, value); break;
                    case kParamModel:
                        firmware.SelectModel(static_cast<unsigned>(ModelIndex(ev.value)));
                        break;
                    case kParamPitchBend:
                        firmware.SetBend(static_cast<unsigned>(PitchBendRaw(ev.value)));
                        break;
                    default: break;
                }
            } // note-off: the firmware does nothing
        }
        firmware.Render(l, r);
        left.insert(left.end(), l, l + kQ);
        right.insert(right.end(), r, r + kQ);
    }
    left.resize(static_cast<std::size_t>(total));
    right.resize(static_cast<std::size_t>(total));
    left.insert(left.end(), right.begin(), right.end());
    return left;
}

void TestAgainstFirmware() {
    const std::int64_t warm_up = kWarmUpQuanta * kQ;
    std::size_t compared = 0;
    double worst_unflushed = 0.0;
    for(const std::uint32_t seed : {1u, 2u, 3u}) {
#ifdef NDEBUG
        const std::int64_t total = 20 * 48000;
#else
        const std::int64_t total = 3 * 48000;
#endif
        // Volume at most 50 %, so that the limiter has nothing to do.
        HostScore score = Performance(48000.0, total, seed, 0.5, false);
        // One model each as the starting point, so all six are covered.
        score.insert(score.begin(), Param(0, kParamModel, ModelNormalized(static_cast<int>(seed) * 2 - 1)));
        score.insert(score.begin(), Param(0, kParamVolume, 0.5));
        HostScore shifted = score; // the plug-in plays it after the warm-up
        for(Ev& ev : shifted)
            ev.sample += warm_up;
        PluginHost host({48000.0, 2048, false, kRealtime}, shifted);
        host.Run(warm_up, 64);
        CHECK(Energy(host.Stereo()) == 0.0);
        host.Clear();
        host.Run(total, VaryingBlocks{});
        const auto plugin = host.Stereo();
        CHECK(Energy(plugin) > 1.0);
        CHECK(Peak(plugin) < OutputStage::kCeiling); // the limiter did not act

        const auto firmware = RenderFirmware(score, total, true);
        CHECK(plugin.size() == firmware.size());
        std::size_t different = 0;
        for(std::size_t i = 0; i < plugin.size(); ++i)
            different += plugin[i] != firmware[i];
        CHECK(different == 0);

        const auto unflushed = RenderFirmware(score, total, false);
        for(std::size_t i = 0; i < plugin.size(); ++i)
            worst_unflushed =
                std::max(worst_unflushed, std::fabs(double(plugin[i]) - double(unflushed[i])));
        CHECK(worst_unflushed <= 1e-30);
        compared += plugin.size();
        CHECK(host.allocations == 0);
    }
    std::printf("firmware comparison at 48 kHz: %zu samples equal to the pinned firmware engine "
                "(denormals flushed in both); against the firmware's default float mode the "
                "largest difference is %.3g\n",
                compared, worst_unflushed);
}

// --- One absolute event list, any block size, both sample formats -------------

void TestBlockSizes() {
    for(const double rate : kRates) {
#ifdef NDEBUG
        const auto total = static_cast<std::int64_t>(1.5 * rate);
#else
        const auto total = static_cast<std::int64_t>(0.25 * rate);
#endif
        // With every number of voices in turn, changed while notes ring.
        const HostScore score = Performance(rate, total, 77, 1.0, true, true);
        std::vector<float> reference;
        int variants = 0;
        std::uint32_t triggers = 0;
        for(const bool double_precision : {false, true}) {
            for(int variant = 0; variant <= static_cast<int>(std::size(kBlockSizes)); ++variant) {
                PluginHost host({rate, 2048, double_precision, kRealtime}, score);
                if(variant < static_cast<int>(std::size(kBlockSizes)))
                    host.Run(total, kBlockSizes[variant]);
                else
                    host.Run(total, VaryingBlocks{});
                CHECK(host.allocations == 0);
                const auto out = host.Stereo();
                if(reference.empty()) {
                    reference = out;
                    triggers = host.processor->Engine().TriggerCount();
                    CHECK(Energy(reference) > 1.0);
                    // Loud passages are in it; the limiter holds every sample.
                    CHECK(Peak(reference) <= OutputStage::kCeiling);
                }
                CHECK(out == reference);
                CHECK(host.processor->Engine().TriggerCount() == triggers);
                ++variants;
            }
        }
        std::printf("  %g Hz: %zu events over %lld samples, %d renderings identical (RMS %.4f, "
                    "peak %.4f)\n",
                    rate, score.size(), static_cast<long long>(total), variants, Rms(reference),
                    Peak(reference));
    }
    std::printf("block sizes: blocks of 1, 7, 12, 16, 48, 64, 333, 1024, 2048 and changing "
                "lengths, 32 and 64 bit, give the same samples at all five rates, with 4, 8 "
                "and 16 voices in turn\n");
}

// --- Notes as hosts send them ------------------------------------------------

void TestNoteHandling() {
    const std::int64_t total = 24000;
    const auto render = [&](const HostScore& score) {
        PluginHost host({48000.0, 2048, false, kRealtime}, score);
        host.Run(total, 64);
        return host.Stereo();
    };
    const auto struck = render({NoteOn(100, 60, 100)});
    CHECK(Energy(struck) > 0.1);
    // A note-off, and a note-on with velocity 0, strike nothing and stop nothing.
    CHECK(render({NoteOn(100, 60, 100), {5000, Ev::kNoteOff, 60, 0.0}}) == struck);
    CHECK(render({NoteOn(100, 60, 100), {5000, Ev::kNoteOn, 60, 0.0}}) == struck);
    CHECK(Energy(render({{100, Ev::kNoteOn, 60, 0.0}, {200, Ev::kNoteOff, 60, 1.0}})) == 0.0);
    // The tail is still there long after the note-off.
    CHECK(Energy(std::vector<float>(struck.begin() + 20000, struck.begin() + 24000)) > 0.0);
    // Velocity maps to 1..127: the smallest positive velocity is 1, above 1.0 is 127.
    CHECK(render({{100, Ev::kNoteOn, 60, 1e-6}}) == render({NoteOn(100, 60, 1)}));
    CHECK(render({{100, Ev::kNoteOn, 60, 7.5}}) == render({NoteOn(100, 60, 127)}));
    // Not-a-number and infinite velocities and pitches outside 0..127 are nothing.
    const double nan = std::numeric_limits<double>::quiet_NaN();
    const double inf = std::numeric_limits<double>::infinity();
    CHECK(Energy(render({{100, Ev::kNoteOn, 60, nan}, {100, Ev::kNoteOn, 60, -inf},
                         {100, Ev::kNoteOn, -1, 1.0}, {100, Ev::kNoteOn, 128, 1.0},
                         {100, Ev::kNoteOn, 60, -0.5}}))
          == 0.0);
    // The ends of the range sound.
    CHECK(Energy(render({NoteOn(100, 0, 127)})) > 0.0);
    CHECK(Energy(render({NoteOn(100, 127, 127)})) > 0.0);

    // Offsets a host should not send: before the block, behind it, out of
    // order. They are pulled into the block and into order.
    const auto raw = [&](std::initializer_list<std::pair<int32, int>> notes) {
        IPtr<Processor> processor = owned(new Processor());
        CHECK(processor->initialize(nullptr) == kResultOk);
        ProcessSetup setup{kRealtime, kSample32, 64, 48000.0};
        CHECK(processor->setupProcessing(setup) == kResultOk);
        CHECK(processor->setActive(true) == kResultOk);
        HostProcessData data;
        CHECK(data.prepare(*processor.get(), 64, kSample32));
        EventList events(16);
        data.inputEvents = &events;
        data.numSamples = 64;
        std::vector<float> out;
        for(int block = 0; block < 100; ++block) {
            events.clear();
            if(block == 1)
                for(const auto& [offset, pitch] : notes) {
                    Event event{};
                    event.type = Event::kNoteOnEvent;
                    event.sampleOffset = offset;
                    event.noteOn.pitch = static_cast<int16>(pitch);
                    event.noteOn.velocity = 100.0f / 127.0f;
                    CHECK(events.addEvent(event) == kResultOk);
                }
            CHECK(processor->process(data) == kResultOk);
            out.insert(out.end(), data.outputs[0].channelBuffers32[0],
                       data.outputs[0].channelBuffers32[0] + 64);
        }
        processor->setActive(false);
        processor->terminate();
        return out;
    };
    CHECK(raw({{-500, 60}}) == raw({{0, 60}}));
    CHECK(raw({{100000, 60}}) == raw({{63, 60}}));
    CHECK(raw({{40, 60}, {10, 64}, {std::numeric_limits<int32>::min(), 67}})
          == raw({{40, 60}, {40, 64}, {40, 67}}));
    CHECK(Energy(raw({{std::numeric_limits<int32>::max(), 60}})) > 0.0);
    std::printf("notes: note-off and velocity 0 neither strike nor stop anything; velocity "
                "1..127; invalid pitches, velocities and offsets handled\n");
}

// --- Other sample rates: the same sound, delayed by the reported latency ------

void TestSampleRates() {
    // Acceptance, fixed before the first run: where the 48 kHz rendering has a
    // spectral component within 60 dB of its strongest, the rendering at
    // another rate shows it within 0.02 dB, measured over the same span of
    // time (shifted by the reported latency). The filter's passband ripple is
    // below 0.0001 dB; the rest of the margin is for the measurement itself.
    constexpr double kToleranceDb = 0.02;
    std::printf("  model                rate     latency  components  worst difference\n");
    for(int model = 0; model < kModelCount; ++model) {
        std::vector<std::vector<float>> spectra_left;
        std::vector<double> frequencies;
        for(double hz = 90.0; hz < 15000.0; hz *= 1.085)
            frequencies.push_back(hz);
        std::vector<double> reference;
        for(const double rate : {48000.0, 44100.0, 88200.0, 96000.0, 192000.0}) {
            const auto at = [rate](double seconds) {
                return static_cast<std::int64_t>(std::llround(seconds * rate));
            };
            // Half volume keeps the level below the limiter's ceiling: its gain
            // changes would not be the same at two sample rates.
            HostScore score = {Param(0, kParamModel, ModelNormalized(model)),
                               Param(0, kParamDamping, 0.3), Param(0, kParamBrightness, 0.6),
                               Param(0, kParamVolume, 0.5), Param(0, kParamTuneFree, 1.0)};
            for(int pitch : {45, 52, 57, 61})
                score.push_back(NoteOn(at(0.02), pitch, 110));
            score.push_back(Param(at(0.3), kParamPitchBend, 0.85));
            score.push_back(Param(at(0.5), kParamStructure, 0.3));
            PluginHost host({rate, 2048, false, kRealtime}, score);
            const auto latency = static_cast<std::int64_t>(host.processor->getLatencySamples());
            CHECK(latency == host.processor->Adapter().LatencySamples());
            host.Run(at(1.0) + latency, VaryingBlocks{});
            CHECK(Peak(host.left) < OutputStage::kCeiling && Peak(host.right) < OutputStage::kCeiling);
            const auto from = static_cast<std::size_t>(at(0.1) + latency);
            const auto to = static_cast<std::size_t>(at(0.9) + latency);
            std::vector<double> amplitudes;
            for(const double hz : frequencies)
                amplitudes.push_back(ToneAmplitude(host.left, hz, rate, from, to)
                                     + ToneAmplitude(host.right, hz, rate, from, to));
            if(rate == 48000.0) {
                CHECK(latency == 0);
                reference = amplitudes;
                continue;
            }
            const double strongest = *std::max_element(reference.begin(), reference.end());
            CHECK(strongest > 1e-3);
            double worst = 0.0;
            int counted = 0;
            for(std::size_t i = 0; i < frequencies.size(); ++i) {
                if(reference[i] < strongest * 1e-3)
                    continue;
                worst = std::max(worst, std::fabs(Decibel(amplitudes[i] / reference[i])));
                ++counted;
            }
            std::printf("  %-20s %-8g %5lld    %3d         %.5f dB\n", kModelNames[model], rate,
                        static_cast<long long>(latency), counted, worst);
            CHECK(counted >= 10);
            CHECK(worst <= kToleranceDb);
        }
    }
    // The latency the host is told, per rate.
    const std::pair<double, uint32> expected[] = {
        {44100.0, 49}, {48000.0, 0}, {88200.0, 90}, {96000.0, 97}, {192000.0, 195}};
    for(const auto& [rate, latency] : expected) {
        PluginHost host({rate, 2048, false, kRealtime});
        CHECK(host.processor->getLatencySamples() == latency);
        CHECK(host.processor->getTailSamples() == kInfiniteTail); // fixed, whatever sounds
    }
    // Rates outside the supported range are refused at setup.
    IPtr<Processor> processor = owned(new Processor());
    CHECK(processor->initialize(nullptr) == kResultOk);
    for(const double bad : {0.0, -1.0, 500.0, 1e9, std::numeric_limits<double>::quiet_NaN()}) {
        ProcessSetup setup{kRealtime, kSample32, 64, bad};
        CHECK(processor->setupProcessing(setup) != kResultOk);
    }
    CHECK(processor->canProcessSampleSize(kSample32) == kResultTrue
          && processor->canProcessSampleSize(kSample64) == kResultTrue
          && processor->canProcessSampleSize(7) != kResultTrue);
    SpeakerArrangement stereo = SpeakerArr::kStereo, mono = SpeakerArr::kMono;
    CHECK(processor->setBusArrangements(nullptr, 0, &stereo, 1) == kResultTrue);
    CHECK(processor->setBusArrangements(nullptr, 0, &mono, 1) != kResultTrue);
    CHECK(processor->setBusArrangements(&stereo, 1, &stereo, 1) != kResultTrue); // no audio input
    processor->terminate();
    std::printf("sample rates: all six models keep their spectrum at 44.1, 88.2, 96 and 192 "
                "kHz within %.2f dB of the 48 kHz rendering; latency 49/0/90/97/195 samples\n",
                kToleranceDb);
}

// --- Two instances ------------------------------------------------------------

void TestInstances() {
    const double rate = 48000.0;
    const std::int64_t total = 2 * 48000;
    HostScore a_score = Performance(rate, total, 5);
    a_score.insert(a_score.begin(), Param(0, kParamModel, ModelNormalized(2))); // noisy strings
    const HostScore b_score = Performance(96000.0, 2 * 96000, 6);
    const auto alone = [&] {
        PluginHost a({rate, 2048, false, kRealtime}, a_score);
        a.Run(total, VaryingBlocks{});
        return a.Stereo();
    }();
    CHECK(Energy(alone) > 1.0);

    // Interleaved on one thread; B at another rate, restarted, destroyed and
    // created again between A's blocks.
    {
        PluginHost a({rate, 2048, false, kRealtime}, a_score);
        auto b = std::make_unique<PluginHost>(HostConfig{96000.0, 2048, true, kRealtime}, b_score);
        VaryingBlocks blocks;
        int step = 0;
        while(a.position < total) {
            a.Process(static_cast<int>(std::min<std::int64_t>(blocks(), total - a.position)));
            b->Process(480);
            if(++step % 23 == 0) {
                CHECK(b->processor->setActive(false) == kResultOk);
                b->Setup(step % 2 ? 44100.0 : 192000.0);
                CHECK(b->processor->setActive(true) == kResultOk);
            }
            if(step % 61 == 0)
                b = std::make_unique<PluginHost>(HostConfig{88200.0, 2048, false, kRealtime},
                                                 b_score);
        }
        CHECK(a.Stereo() == alone);
    }

    // In parallel: other threads create, play, load states into, restart and
    // destroy instances while A renders.
    {
        std::atomic<bool> stop{false};
        std::atomic<int> instances{0};
        const auto churn = [&](std::uint32_t seed) {
            Lcg random(seed);
            while(!stop.load()) {
                const double other_rate = kRates[random.Below(5)];
                PluginHost b({other_rate, 2048, random.Below(2) == 0, kRealtime},
                             Performance(other_rate, 20000, random.Next()));
                b.Run(8000, 256);
                CHECK(b.processor->setActive(false) == kResultOk);
                CHECK(b.processor->setActive(true) == kResultOk);
                b.Run(4000, 64);
                instances.fetch_add(1);
            }
        };
        std::thread t1(churn, 1u), t2(churn, 2u), t3(churn, 3u);
        int renderings = 0;
        while(instances.load() < 12 || renderings < 2) {
            PluginHost a({rate, 2048, false, kRealtime}, a_score);
            a.Run(total, VaryingBlocks{});
            CHECK(a.Stereo() == alone);
            ++renderings;
        }
        stop.store(true);
        t1.join();
        t2.join();
        t3.join();
        std::printf("  parallel: %d other instances lived and died during %d renderings of A\n",
                    instances.load(), renderings);
    }

    // Offline, and A's blocks handed from thread to thread.
    {
        PluginHost a({rate, 2048, false, kOffline}, a_score);
        VaryingBlocks blocks;
        while(a.position < total) {
            std::thread worker([&] {
                for(int i = 0; i < 20 && a.position < total; ++i)
                    a.Process(static_cast<int>(
                        std::min<std::int64_t>(blocks(), total - a.position)));
            });
            worker.join();
        }
        CHECK(a.Stereo() == alone);
    }
    // Offline order: all of A then all of B, or the other way round.
    {
        PluginHost b({rate, 2048, false, kOffline}, b_score);
        b.Run(total, 1024);
        PluginHost a({rate, 2048, false, kOffline}, a_score);
        a.Run(total, 1024);
        CHECK(a.Stereo() == alone);
    }
    std::printf("instances: A sounds the same alone, interleaved with B, beside threads that "
                "create, restart and destroy instances, offline and across threads\n");
}

// --- Life cycle ---------------------------------------------------------------

tresult SendNote(Processor& processor, int64 pitch, int64 velocity = 100,
                 const char* id = kNoteMessageId) {
    auto message = owned(new HostMessage());
    message->setMessageID(id);
    message->getAttributes()->setInt(kNoteMessageNote, pitch);
    message->getAttributes()->setInt(kNoteMessageVelocity, velocity);
    return processor.notify(message);
}

std::vector<char> SavedState(Processor& processor) {
    MemoryStream stream;
    CHECK(processor.getState(&stream) == kResultOk);
    return std::vector<char>(stream.getData(), stream.getData() + stream.getSize());
}

tresult LoadState(IComponent& component, const std::vector<char>& bytes) {
    MemoryStream stream;
    int32 written = 0;
    if(!bytes.empty())
        stream.write(const_cast<char*>(bytes.data()), static_cast<int32>(bytes.size()), &written);
    int64 start = 0;
    stream.seek(0, IBStream::kIBSeekSet, &start);
    return component.setState(&stream);
}

std::vector<char> MakeState(int32 version, const std::vector<double>& values) {
    std::vector<char> bytes(sizeof(version) + values.size() * sizeof(double));
    std::memcpy(bytes.data(), &version, sizeof(version));
    if(!values.empty())
        std::memcpy(bytes.data() + sizeof(version), values.data(),
                    values.size() * sizeof(double));
    return bytes;
}

// The parameter values between the threads, step by step: the orderings a
// test cannot force on real threads (review finding TC-R01 and the
// setActive path).
// A whole state of the current version: the eleven values up to 0.3.x (as
// far as given, else as the instrument starts), then the modulation's
// settings as listed and the others as they start.
std::vector<double> WithModulation(
    std::vector<double> values,
    std::initializer_list<std::pair<unsigned, double>> settings = {}) {
    for(std::size_t i = values.size(); i < static_cast<std::size_t>(kSavedParamCount); ++i)
        values.push_back(kDefaults[static_cast<std::size_t>(kSavedIndex[i])]);
    for(const auto& [setting, value] : settings)
        values[static_cast<std::size_t>(kSavedModFirst) + setting] = value;
    return values;
}

void TestParameterState() {
    // What a project does not store is back at rest after a load: the pitch
    // wheel in its centre, the mod wheel and the aftertouch at 0.
    const auto is = [](const ParameterState::Values& values, double all, double bend) {
        for(const int index : kSavedIndex)
            if(values[static_cast<std::size_t>(index)] != all)
                return false;
        return values[kParamPitchBend - kFirstParam] == bend
               && values[kParamModWheel - kFirstParam] == kDefaultModWheel
               && values[kParamAftertouch - kFirstParam] == kDefaultAftertouch;
    };
    const auto saved = [](double value) {
        std::array<double, kSavedParamCount> values;
        values.fill(value);
        return values;
    };
    ParameterState state;
    ParameterState::Values current = state.Current();
    for(int i = 0; i < kParamCount; ++i)
        CHECK(current[i] == kDefaults[i]);
    ParameterState::Loaded loaded;
    CHECK(!state.TakeLoaded(loaded));

    // Automation before any state was loaded counts.
    state.Write(3, 0.25);
    state.Write(8, 0.9);
    state.Write(kParamModWheel - kFirstParam, 0.6);
    CHECK(state.Current()[3] == 0.25 && state.Current()[8] == 0.9 && state.Current()[0] == 0.5);
    CHECK(state.Current()[kParamModWheel - kFirstParam] == 0.6);

    // A loaded state replaces everything at once, at once: the automation
    // before it is history, the pitch wheel is back in its centre.
    state.Load(saved(0.1));
    CHECK(is(state.Current(), 0.1, kDefaultPitchBend));

    // Automation of a block that was already running when the state came:
    // the audio thread has not taken the state yet, so the value belongs to
    // the old one and must not show.
    state.Write(2, 0.77);
    state.Write(8, 0.3);
    CHECK(is(state.Current(), 0.1, kDefaultPitchBend));

    // The audio thread takes the state: complete in itself, once.
    CHECK(state.TakeLoaded(loaded) && is(loaded.values, 0.1, kDefaultPitchBend));
    CHECK(!state.TakeLoaded(loaded));
    state.Adopt(loaded.generation);
    CHECK(is(state.Current(), 0.1, kDefaultPitchBend)); // the old values stay history
    // From now on its automation counts.
    state.Write(2, 0.66);
    current = state.Current();
    CHECK(current[2] == 0.66 && current[1] == 0.1 && current[3] == 0.1);

    // Two states before the audio thread looks again: it gets the newest, and
    // what it wrote meanwhile belongs to neither.
    state.Load(saved(0.2));
    state.Load(saved(0.3));
    state.Write(4, 0.99);
    CHECK(is(state.Current(), 0.3, kDefaultPitchBend));
    CHECK(state.TakeLoaded(loaded) && is(loaded.values, 0.3, kDefaultPitchBend));
    CHECK(!state.TakeLoaded(loaded));
    // Still not adopted (as in setActive before the restart): the loaded state alone.
    CHECK(is(state.Current(), 0.3, kDefaultPitchBend));
    state.Adopt(loaded.generation);
    state.Write(4, 0.5);
    CHECK(state.Current()[4] == 0.5 && state.Current()[5] == 0.3);
    state.Write(-1, 0.7); // no such parameters
    state.Write(kParamCount, 0.7);
    CHECK(state.Current()[0] == 0.3);

    // One thread writing, one reading: a read always returns a pair that was
    // written, never half of one.
    std::atomic<bool> stop{false};
    std::thread writer([&] {
        double value = 0.0;
        while(!stop.load()) {
            value = value >= 0.999 ? 0.0 : value + 0.001;
            for(int i = 0; i < kSavedParamCount; ++i)
                state.Write(i, value);
        }
    });
    for(int i = 0; i < 200000; ++i) {
        current = state.Current();
        for(int k = 0; k < kSavedParamCount; ++k)
            CHECK(current[k] >= 0.0 && current[k] <= 1.0);
    }
    stop.store(true);
    writer.join();
    std::printf("parameter state: a loaded state replaces everything at once; automation "
                "counts only for the state the audio thread has taken\n");
}

void TestKeyboardQueue() {
    PluginHost host({48000.0, 2048, false, kRealtime});
    Processor& processor = *host.processor;
    // A struck key sounds from the next block on, like a note-on at its first sample.
    CHECK(SendNote(processor, 64) == kResultOk);
    host.Run(9600);
    PluginHost midi({48000.0, 2048, false, kRealtime}, {NoteOn(0, 64, kKeyboardVelocity)});
    midi.Run(9600);
    CHECK(host.Stereo() == midi.Stereo() && Energy(host.Stereo()) > 0.01);

    // The queue holds 64 notes; the 65th is refused and says so; one block empties it.
    for(int i = 0; i < 64; ++i)
        CHECK(SendNote(processor, 40 + i) == kResultOk);
    CHECK(SendNote(processor, 110) == kResultFalse);
    host.Process(64);
    CHECK(SendNote(processor, 110) == kResultOk);
    // All 65 accepted notes reach the engine, four per quantum.
    host.Run(4800);
    CHECK(processor.Engine().TriggerCount() == 1u + 64u + 1u);
    CHECK(processor.Engine().PendingNotes() == 0 && processor.Adapter().PendingEvents() == 0);

    // Messages that are not keyboard notes, or carry nonsense, are refused.
    CHECK(SendNote(processor, 128) != kResultOk && SendNote(processor, -1) != kResultOk);
    CHECK(SendNote(processor, 60, 128) != kResultOk && SendNote(processor, 60, -1) != kResultOk);
    CHECK(SendNote(processor, 60, 0) == kResultOk); // the release of a key: no strike
    CHECK(SendNote(processor, 60, 100, "SomethingElse") != kResultOk);
    CHECK(processor.notify(nullptr) != kResultOk);
    host.Run(480);
    CHECK(processor.Engine().TriggerCount() == 66u);

    // Keys struck while the audio is off are not played later.
    CHECK(processor.setActive(false) == kResultOk);
    CHECK(SendNote(processor, 70) == kResultOk);
    CHECK(processor.setActive(true) == kResultOk);
    host.Clear();
    host.Run(4800);
    CHECK(Energy(host.Stereo()) == 0.0 && processor.Engine().TriggerCount() == 0);

    // Keys struck while the host does not call process() at all are dropped
    // once they are older than kKeyboardNoteLifetime.
    for(int i = 0; i < 64; ++i)
        CHECK(SendNote(processor, 40 + i) == kResultOk);
    CHECK(SendNote(processor, 110) == kResultFalse); // full, with nobody reading
    std::this_thread::sleep_for(Processor::kKeyboardNoteLifetime + std::chrono::milliseconds(150));
    host.Run(4800);
    CHECK(Energy(host.Stereo()) == 0.0 && processor.Engine().TriggerCount() == 0);
    CHECK(SendNote(processor, 60) == kResultOk); // and the queue is free again
    host.Run(4800);
    CHECK(processor.Engine().TriggerCount() == 1);

    // A parameter flush, process() without samples, leaves keyboard notes
    // where they are: taken there they would wait in the adapter, past their
    // lifetime, and sound whenever audio resumes.
    CHECK(SendNote(processor, 62) == kResultOk);
    host.Process(0);
    CHECK(processor.Adapter().PendingEvents() == 0);
    host.Run(480);
    CHECK(processor.Engine().TriggerCount() == 2); // audio came in time: played
    CHECK(SendNote(processor, 65) == kResultOk);
    host.Process(0);
    std::this_thread::sleep_for(Processor::kKeyboardNoteLifetime + std::chrono::milliseconds(150));
    host.Process(0);
    host.Run(4800);
    CHECK(processor.Engine().TriggerCount() == 2); // audio came too late: dropped
    CHECK(host.allocations == 0);
    std::printf("screen keyboard: notes reach the engine like MIDI at the block start; 64 wait "
                "at most, a full queue reports it; none survive deactivation or a pause of "
                "more than %lld ms\n",
                static_cast<long long>(Processor::kKeyboardNoteLifetime.count()));
}

// The screen keyboard's notes also leave the plug-in as MIDI, for the host to
// record or pass on: a note-on for a strike, a note-off when the key is let go.
void TestKeyboardMidiOut() {
    IPtr<Processor> processor = owned(new Processor());
    CHECK(processor->initialize(nullptr) == kResultOk);
    CHECK(processor->getBusCount(kEvent, kOutput) == 1 && processor->getBusCount(kEvent, kInput) == 1);
    CHECK(processor->getBusCount(kAudio, kOutput) == 1 && processor->getBusCount(kAudio, kInput) == 0);
    ProcessSetup setup{kRealtime, kSample32, 64, 48000.0};
    CHECK(processor->setupProcessing(setup) == kResultOk);
    CHECK(processor->setActive(true) == kResultOk);
    HostProcessData data;
    CHECK(data.prepare(*processor.get(), 64, kSample32));
    EventList out(64);
    data.outputEvents = &out;
    data.numSamples = 64;
    // What one block sends: 'N' and the pitch for a note-on, 'F' for a note-off.
    // Across all blocks the host never gets a second note-on for a key it
    // holds, nor a note-off for one it does not.
    std::bitset<128> host_holds;
    const auto block = [&](EventList* list = nullptr) {
        list = list ? list : &out;
        list->clear();
        data.outputEvents = list;
        CHECK(processor->process(data) == kResultOk);
        data.outputEvents = &out;
        std::string sent;
        for(int32 i = 0; i < list->getEventCount(); ++i) {
            Event event{};
            CHECK(list->getEvent(i, event) == kResultOk);
            CHECK(event.busIndex == 0 && event.sampleOffset == 0);
            if(event.type == Event::kNoteOnEvent) {
                CHECK(std::fabs(event.noteOn.velocity - kKeyboardVelocity / 127.0f) < 1e-6f);
                CHECK(!host_holds.test(event.noteOn.pitch));
                host_holds.set(event.noteOn.pitch);
                sent += "N" + std::to_string(event.noteOn.pitch) + " ";
            } else {
                CHECK(event.type == Event::kNoteOffEvent);
                CHECK(host_holds.test(event.noteOff.pitch));
                host_holds.reset(event.noteOff.pitch);
                sent += "F" + std::to_string(event.noteOff.pitch) + " ";
            }
        }
        return sent;
    };
    CHECK(block().empty());
    CHECK(SendNote(*processor, 64) == kResultOk);
    CHECK(block() == "N64 " && processor->Engine().TriggerCount() == 1);
    CHECK(block().empty());
    // Letting go ends the host's note; the sound is not touched.
    CHECK(SendNote(*processor, 64, 0) == kResultOk);
    CHECK(block() == "F64 " && processor->Engine().TriggerCount() == 1);
    CHECK(SendNote(*processor, 60, 0) == kResultOk); // a release without a strike: nothing
    CHECK(block().empty());
    // The same key twice without a release in between: the first note is ended first.
    CHECK(SendNote(*processor, 62) == kResultOk && SendNote(*processor, 62) == kResultOk);
    CHECK(block() == "N62 F62 N62 ");
    // A parameter flush leaves the keys where they are.
    CHECK(SendNote(*processor, 65) == kResultOk);
    data.numSamples = 0;
    CHECK(block().empty());
    data.numSamples = 64;
    CHECK(block() == "N65 ");
    // Keys still held when the plug-in is deactivated, their release lost
    // with the queue: the host gets the note-offs at the next block.
    CHECK(SendNote(*processor, 62, 0) == kResultOk);
    CHECK(processor->setActive(false) == kResultOk);
    CHECK(processor->setActive(true) == kResultOk);
    CHECK(block() == "F62 F65 ");
    CHECK(block().empty());
    // A strike and its release in one block: a short tap.
    CHECK(SendNote(*processor, 66) == kResultOk && SendNote(*processor, 66, 0) == kResultOk);
    CHECK(block() == "N66 F66 ");

    // The release of a key is never refused, not even with the queue full of
    // strikes (TC-R08). The strike the host's list has no room for does not
    // reach the host, so it needs no note-off either.
    CHECK(SendNote(*processor, 64) == kResultOk);
    CHECK(block() == "N64 ");
    for(int i = 0; i < 64; ++i)
        CHECK(SendNote(*processor, i) == kResultOk);
    CHECK(SendNote(*processor, 100) == kResultFalse); // full
    CHECK(SendNote(*processor, 64, 0) == kResultOk);
    std::string expected = "F64 ";
    for(int i = 0; i < 63; ++i) // 64 places in the list, the note-off first
        expected += "N" + std::to_string(i) + " ";
    CHECK(block() == expected);
    for(int i = 0; i < 64; ++i)
        CHECK(SendNote(*processor, i, 0) == kResultOk);
    expected.clear();
    for(int i = 0; i < 63; ++i)
        expected += "F" + std::to_string(i) + " ";
    CHECK(block() == expected && host_holds.none());
    CHECK(block().empty());

    // A host list with room for one event: what does not fit comes later.
    EventList tight(1);
    CHECK(SendNote(*processor, 60) == kResultOk && SendNote(*processor, 62) == kResultOk);
    CHECK(block() == "N60 N62 ");
    CHECK(SendNote(*processor, 60, 0) == kResultOk && SendNote(*processor, 62, 0) == kResultOk);
    CHECK(SendNote(*processor, 61) == kResultOk);
    CHECK(block(&tight) == "F60 "); // the note-on of 61 is lost, 61 still sounds
    CHECK(block(&tight) == "F62 ");
    CHECK(block(&tight).empty() && host_holds.none());
    // Struck again while held, the note-off finds no room: the host keeps the
    // old note until the next block and gets no second note-on.
    CHECK(SendNote(*processor, 67) == kResultOk && SendNote(*processor, 68) == kResultOk);
    CHECK(block() == "N67 N68 ");
    CHECK(SendNote(*processor, 68, 0) == kResultOk && SendNote(*processor, 67) == kResultOk);
    CHECK(block(&tight) == "F68 ");
    CHECK(block(&tight) == "F67 ");
    CHECK(block().empty() && host_holds.none());

    // A host that offers no output list: nothing breaks, the strike sounds;
    // a note-off due meanwhile goes out with the next list.
    CHECK(SendNote(*processor, 69) == kResultOk);
    CHECK(block() == "N69 ");
    CHECK(SendNote(*processor, 69, 0) == kResultOk);
    data.outputEvents = nullptr;
    CHECK(SendNote(*processor, 70) == kResultOk);
    const uint32 struck = processor->Engine().TriggerCount();
    CHECK(processor->process(data) == kResultOk);
    CHECK(processor->Engine().TriggerCount() == struck + 1);
    data.outputEvents = &out;
    CHECK(block() == "F69 " && host_holds.none());
    processor->setActive(false);
    processor->terminate();
    std::printf("screen keyboard MIDI out: note-on per strike, note-off per release; no release "
                "is refused, a note-off the host has no room for comes in a later block\n");
}

void TestPauseAndFlush() {
    const std::int64_t total = 48000;
    const HostScore score = Performance(48000.0, total, 9);
    PluginHost straight({48000.0, 2048, false, kRealtime}, score);
    straight.Run(total, 256);

    // A host that stops calling process() for a while and then goes on: time
    // is counted in samples, so nothing changes.
    PluginHost paused({48000.0, 2048, false, kRealtime}, score);
    paused.Run(total / 2, 256);
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    paused.Run(total / 2, 256);
    CHECK(paused.Stereo() == straight.Stereo());

    // Parameter flushes: process() with no samples. The values count at once
    // for getState(), and for the engine from the next audio.
    PluginHost flushed({48000.0, 2048, false, kRealtime});
    Processor& processor = *flushed.processor;
    HostScore changes;
    for(int i = 0; i < 20000; ++i) {
        changes.push_back(Param(0, kParamDamping, (i % 100) / 100.0));
        changes.push_back(Param(0, kParamModel, (i % 6) / 5.0));
        changes.push_back(Param(0, kParamPitchBend, (i % 50) / 49.0));
    }
    changes.push_back(Param(0, kParamTune, 0.75));
    changes.push_back(Param(0, kParamVolume, 0.25));
    for(const Ev& change : changes) { // one flush per value
        flushed.AddScore({change});
        flushed.Process(0);
    }
    CHECK(processor.Adapter().PendingEvents() == 5); // the latest of each, nothing piled up
    CHECK(processor.Adapter().DroppedControlPoints() == 0);
    CHECK(processor.Engine().ControlValue(Control::Tune) == 0.5f); // not yet applied
    const auto saved = SavedState(processor);
    double tune = 0.0;
    std::memcpy(&tune, saved.data() + 4, sizeof(tune));
    CHECK(tune == 0.75);
    flushed.Run(4800);
    CHECK(processor.Engine().ControlValue(Control::Tune) == 0.75f);
    CHECK(processor.Engine().ControlValue(Control::Volume) == 0.25f);
    CHECK(processor.Engine().ControlValue(Control::Damping)
          == static_cast<float>(EngineDamping(0.99)));
    CHECK(processor.Engine().Model() == 19999 % 6);
    CHECK(processor.Adapter().PendingEvents() == 0);
    // Values outside 0..1 and not-a-number are clamped.
    flushed.AddScore({Param(flushed.position, kParamDamping, std::nan("")),
                      Param(flushed.position, kParamPosition, 5.0),
                      Param(flushed.position, kParamStructure, -3.0),
                      Param(flushed.position, 9999, 0.5)});
    flushed.Run(4800);
    CHECK(processor.Engine().ControlValue(Control::Damping) == 1.0f); // 0, mirrored
    CHECK(processor.Engine().ControlValue(Control::Position) == 1.0f);
    CHECK(processor.Engine().ControlValue(Control::Structure) == 0.0f);
    CHECK(flushed.allocations == 0);

    // A block with no place to write still lets time pass.
    {
        IPtr<Processor> bare = owned(new Processor());
        CHECK(bare->initialize(nullptr) == kResultOk);
        ProcessSetup setup{kRealtime, kSample32, 64, 48000.0};
        CHECK(bare->setupProcessing(setup) == kResultOk);
        CHECK(bare->setActive(true) == kResultOk);
        ProcessData data{};
        data.symbolicSampleSize = kSample32;
        data.numSamples = 64;
        CHECK(bare->process(data) == kResultOk);
        CHECK(bare->Adapter().HostPosition() == 64);
        data.numSamples = -5;
        CHECK(bare->process(data) == kResultOk);
        CHECK(bare->Adapter().HostPosition() == 64);
        bare->setActive(false);
        bare->terminate();
    }
    std::printf("pause and flush: a pause changes nothing; flushed parameters count at once "
                "for the state, at the next audio for the sound, without piling up\n");
}

void TestActivationAndRateChange() {
    // What a fresh instance plays with these settings.
    const HostScore settings = {Param(0, kParamModel, ModelNormalized(4)),
                                Param(0, kParamDamping, 0.2), Param(0, kParamTune, 0.6)};
    const auto notes = [](double rate, std::int64_t at) {
        HostScore score;
        for(int pitch : {50, 57, 62})
            score.push_back(NoteOn(at + static_cast<std::int64_t>(0.01 * rate), pitch, 100));
        return score;
    };
    for(const double rate : kRates) {
        // A used instance: other rate, sounding notes, events still waiting.
        const double other = rate == 96000.0 ? 44100.0 : 96000.0;
        PluginHost used({other, 2048, false, kRealtime}, settings);
        used.AddScore(notes(other, 0));
        used.Run(static_cast<std::int64_t>(other / 2), 256);
        CHECK(Energy(used.Stereo()) > 0.01);
        CHECK(SendNote(*used.processor, 72) == kResultOk);
        // Deactivate, new rate, activate: the documented reset.
        CHECK(used.processor->setActive(false) == kResultOk);
        used.Setup(rate);
        CHECK(used.processor->setActive(true) == kResultOk);
        CHECK(used.processor->Adapter().HostPosition() == 0);
        CHECK(used.processor->Adapter().PendingEvents() == 0);
        CHECK(used.processor->Engine().TriggerCount() == 0);
        used.Clear();
        const std::int64_t silence = static_cast<std::int64_t>(rate / 4);
        used.Run(silence, 256);
        CHECK(Energy(used.Stereo()) == 0.0); // nothing of the old notes
        used.Clear();
        used.AddScore(notes(rate, used.position));
        used.Run(static_cast<std::int64_t>(rate / 2), 256);

        // The fresh instance gets its settings as a state, not as changes, so
        // that both start from the same values without a glide.
        PluginHost fresh({rate, 2048, false, kRealtime});
        CHECK(fresh.processor->setActive(false) == kResultOk);
        CHECK(LoadState(*fresh.processor, SavedState(*used.processor)) == kResultOk);
        CHECK(fresh.processor->setActive(true) == kResultOk);
        fresh.Run(silence, 256);
        fresh.Clear();
        fresh.AddScore(notes(rate, fresh.position));
        fresh.Run(static_cast<std::int64_t>(rate / 2), 256);
        CHECK(Energy(fresh.Stereo()) > 0.01);
        {
            const auto a = used.Stereo(), b = fresh.Stereo();
            for(std::size_t i = 0; i < a.size() && i < b.size(); ++i)
                if(a[i] != b[i]) {
                    std::printf("  first difference at %zu of %zu: %.9g and %.9g (rate %g)\n", i,
                                a.size(), a[i], b[i], rate);
                    break;
                }
        }
        CHECK(used.Stereo() == fresh.Stereo());
        CHECK(used.processor->getLatencySamples() == fresh.processor->getLatencySamples());
    }
    std::printf("activation and rate change: silence, time zero, no waiting notes; then the "
                "same samples as a fresh instance, at all five rates\n");
}

void TestState() {
    PluginHost host({48000.0, 2048, false, kRealtime});
    Processor& processor = *host.processor;
    std::vector<double> defaults;
    for(const int index : kSavedIndex)
        defaults.push_back(kDefaults[index]);
    CHECK(SavedState(processor) == MakeState(kStateVersion, defaults));
    CHECK(SavedState(processor).size() == 4 + 8 * kSavedParamCount && kSavedParamCount == 45);
    CHECK(kStateVersion == 4 && processor.Engine().Polyphony() == 4);
    CHECK(kSavedModFirst == 11 && kSavedParamCount == kSavedModFirst + kModParamCount);

    // A valid state is taken over; the model and the number of voices land
    // on their steps, and so do the modulation's lists and switches.
    // (Tune .. Volume, then the filter, the free-tuning switch, the voices;
    // then the modulation: here a shape, a switch and a knob's input.)
    const std::vector<double> values =
        WithModulation({0.1, 0.2, 0.3, 0.4, 0.55, 0.6, 0.5, 0.7, 0.9, 1.0, 0.6},
                       {{kModLfo1Shape, 0.4},
                        {kModLfo1Rate, 0.8},
                        {kModLfo2Sync, 0.7},
                        {kModEnvDecay, 0.33},
                        {ModTargetSource(kModTargetPosition), 0.2},
                        {ModTargetDepth(kModTargetPosition), 0.5}}); // none: the knobs stay
    CHECK(LoadState(processor, MakeState(kStateVersion, values)) == kResultOk);
    std::vector<double> stored = values;
    stored[6] = ModelNormalized(ModelIndex(0.5)); // 0.5 falls on model 3 = 0.6
    stored[10] = PolyphonyNormalized(1);          // 0.6 falls on the second choice = 0.5
    stored[kSavedModFirst + kModLfo1Shape] = ModStepNormalized(1, 3); // Triangle
    stored[kSavedModFirst + kModLfo2Sync] = 1.0;
    stored[kSavedModFirst + ModTargetSource(kModTargetPosition)] =
        ModStepNormalized(1, kModSourceCount - 1); // 0.2 of nine sources: LFO 1
    CHECK(SavedState(processor) == MakeState(kStateVersion, stored));
    host.Run(480);
    CHECK(processor.Engine().Model() == 3);
    CHECK(processor.Engine().Polyphony() == 8);
    CHECK(processor.Engine().ControlValue(Control::Tune) == 0.1f);
    CHECK(processor.Engine().ControlValue(Control::Volume) == 0.7f);
    CHECK(processor.Engine().ControlValue(Control::Damping) == static_cast<float>(EngineDamping(0.4)));
    CHECK(processor.Adapter().Output().FilterValue() == 0.9f);

    // A state of version 1, as 0.1.x saved it, still loads and sounds as it
    // did: Damping had the opposite sense then and Tune was always free.
    {
        PluginHost old({48000.0, 2048, false, kRealtime});
        const std::vector<double> v1 = {0.1, 0.2, 0.3, 0.4, 0.55, 0.6, 0.5, 0.7};
        CHECK(LoadState(*old.processor, MakeState(1, v1)) == kResultOk);
        const std::vector<double> as_now =
            WithModulation({0.1, 0.2, 0.3, 1.0 - 0.4, 0.55, 0.6, ModelNormalized(3), 0.7,
                            kDefaultFilter, 1.0, kDefaultPolyphony});
        CHECK(SavedState(*old.processor) == MakeState(kStateVersion, as_now));
        old.Run(480);
        CHECK(old.processor->Engine().Polyphony() == 4);
        CHECK(old.processor->Engine().ControlValue(Control::Damping)
              == static_cast<float>(EngineDamping(1.0 - 0.4))); // the engine gets 0.4, as before
        CHECK(old.processor->Engine().ControlValue(Control::Tune) == 0.1f); // not rounded
        // A Tune on a whole semitone leaves the switch off.
        std::vector<double> on_semitone = v1;
        on_semitone[0] = 0.75; // +12
        CHECK(LoadState(*old.processor, MakeState(1, on_semitone)) == kResultOk);
        CHECK(SavedState(*old.processor)[4 + 8 * 9] == 0
              && SavedState(*old.processor).size() == 4 + 8 * kSavedParamCount);
        double free_value = 1.0;
        const auto saved = SavedState(*old.processor);
        std::memcpy(&free_value, saved.data() + 4 + 8 * 9, sizeof(free_value));
        CHECK(free_value == 0.0);
        // Cut short or with a bad value, version 1 is refused like any other.
        CHECK(LoadState(*old.processor, MakeState(1, {0.1, 0.2, 0.3, 0.4, 0.5, 0.6, 0.5})) != kResultOk);
        CHECK(LoadState(*old.processor, MakeState(1, {0.1, 0.2, 0.3, 1.4, 0.5, 0.6, 0.5, 0.7})) != kResultOk);
        CHECK(SavedState(*old.processor) == saved);
    }

    // A state of version 2, as 0.2.x saved it, loads unchanged, with four
    // voices: it has no place for their number. From sixteen voices it brings
    // the instrument back to four.
    {
        PluginHost old({48000.0, 2048, false, kRealtime});
        old.AddScore({Param(0, kParamPolyphony, PolyphonyNormalized(2))});
        old.Run(480);
        CHECK(old.processor->Engine().Polyphony() == 16);
        const std::vector<double> v2 = {0.1, 0.2, 0.3, 0.4, 0.55, 0.6, 0.6, 0.7, 0.9, 1.0};
        CHECK(LoadState(*old.processor, MakeState(2, v2)) == kResultOk);
        std::vector<double> as_now = v2;
        as_now.push_back(kDefaultPolyphony);
        as_now = WithModulation(as_now);
        CHECK(SavedState(*old.processor) == MakeState(kStateVersion, as_now));
        old.Run(480);
        CHECK(old.processor->Engine().Polyphony() == 4);
        CHECK(old.processor->Engine().ControlValue(Control::Damping)
              == static_cast<float>(EngineDamping(0.4))); // not mirrored again
        CHECK(old.processor->Adapter().Output().FilterValue() == 0.9f);
        const auto saved = SavedState(*old.processor);
        // Cut short at every length, or with a bad value: refused whole.
        const auto whole = MakeState(2, v2);
        for(std::size_t length = 0; length < whole.size(); ++length)
            CHECK(LoadState(*old.processor,
                            std::vector<char>(whole.begin(),
                                              whole.begin() + static_cast<std::ptrdiff_t>(length)))
                  != kResultOk);
        for(std::size_t index = 0; index < v2.size(); ++index) {
            std::vector<double> broken = v2;
            broken[index] = 1.5;
            CHECK(LoadState(*old.processor, MakeState(2, broken)) != kResultOk);
        }
        CHECK(SavedState(*old.processor) == saved);
    }

    // A state of version 3, as 0.3.x saved it, loads unchanged and without
    // modulation: it has no place for one. A modulation that was set up
    // before is gone with it.
    {
        PluginHost old({48000.0, 2048, false, kRealtime});
        CHECK(LoadState(*old.processor,
                        MakeState(kStateVersion,
                                  WithModulation({}, {{ModTargetSource(kModTargetStructure),
                                                       ModStepNormalized(1, kModSourceCount - 1)},
                                                      {ModTargetDepth(kModTargetStructure), 1.0}})))
              == kResultOk);
        old.Run(480);
        CHECK(old.processor->Bridge().Modulated(kModTargetStructure));
        const std::vector<double> v3 = {0.1, 0.2, 0.3, 0.4, 0.55, 0.6, 0.6, 0.7, 0.9, 1.0, 0.5};
        CHECK(v3.size() == static_cast<std::size_t>(kStateV3Values));
        CHECK(LoadState(*old.processor, MakeState(3, v3)) == kResultOk);
        CHECK(SavedState(*old.processor) == MakeState(kStateVersion, WithModulation(v3)));
        old.Run(480);
        CHECK(!old.processor->Bridge().Mod().AnyActive());
        CHECK(!old.processor->Bridge().Modulated(kModTargetStructure));
        CHECK(old.processor->Engine().Polyphony() == 8);
        CHECK(old.processor->Engine().ControlValue(Control::Structure) == 0.2f);
        const auto saved = SavedState(*old.processor);
        const auto whole = MakeState(3, v3);
        for(std::size_t length = 0; length < whole.size(); ++length)
            CHECK(LoadState(*old.processor,
                            std::vector<char>(whole.begin(),
                                              whole.begin() + static_cast<std::ptrdiff_t>(length)))
                  != kResultOk);
        for(std::size_t index = 0; index < v3.size(); ++index) {
            std::vector<double> broken = v3;
            broken[index] = -0.5;
            CHECK(LoadState(*old.processor, MakeState(3, broken)) != kResultOk);
        }
        // Eleven values under the number of version 4 are a state cut short.
        CHECK(LoadState(*old.processor, MakeState(kStateVersion, v3)) != kResultOk);
        CHECK(SavedState(*old.processor) == saved);
    }

    // Damaged states change nothing: wrong version, cut short at every
    // length, values that are not finite or outside 0..1.
    const auto good = SavedState(processor);
    const double nan = std::numeric_limits<double>::quiet_NaN();
    const double inf = std::numeric_limits<double>::infinity();
    std::vector<std::vector<char>> damaged = {MakeState(0, values),
                                              MakeState(kStateVersion + 1, values),
                                              MakeState(-1, values), {}};
    for(std::size_t length = 1; length < good.size(); ++length)
        damaged.emplace_back(good.begin(), good.begin() + static_cast<std::ptrdiff_t>(length));
    for(int index = 0; index < kSavedParamCount; ++index)
        for(const double bad : {nan, inf, -inf, -0.001, 1.001, 1e300, -1e300}) {
            std::vector<double> broken = values;
            broken[index] = bad;
            damaged.push_back(MakeState(kStateVersion, broken));
        }
    // The sound must not notice a refused state either: compare with an
    // instance that never saw one.
    PluginHost undisturbed({48000.0, 2048, false, kRealtime});
    CHECK(LoadState(*undisturbed.processor, good) == kResultOk);
    undisturbed.Run(480);
    const HostScore notes = {NoteOn(host.position + 10, 60, 100), NoteOn(host.position + 10, 67, 90)};
    host.AddScore(notes);
    undisturbed.AddScore(notes);
    host.Clear();
    undisturbed.Clear();
    for(const auto& bytes : damaged) {
        CHECK(LoadState(processor, bytes) != kResultOk);
        CHECK(SavedState(processor) == good);
        host.Process(64);
        undisturbed.Process(64);
    }
    CHECK(processor.setState(nullptr) != kResultOk && processor.getState(nullptr) != kResultOk);
    CHECK(host.Stereo() == undisturbed.Stereo() && Energy(host.Stereo()) > 0.01);
    std::printf("  %zu damaged states refused without a trace\n", damaged.size());

    // Loading while notes ring: the sound restarts from silence with the new
    // values at the next block, the pitch wheel centred, waiting events gone.
    host.AddScore({Param(host.position, kParamPitchBend, 1.0),
                   NoteOn(host.position + 63, 76, 100)}); // belongs to a quantum not yet rendered
    host.Process(64);
    CHECK(processor.Adapter().PendingEvents() == 1);
    CHECK(SendNote(processor, 79) == kResultOk); // a screen key struck before the load
    const std::vector<double> next =
        WithModulation({0.5, 0.9, 0.1, 0.6, 0.2, 1.0, 1.0, 0.5, 1.0, 0.0, 1.0});
    CHECK(LoadState(processor, MakeState(kStateVersion, next)) == kResultOk);
    CHECK(SavedState(processor) == MakeState(kStateVersion, next)); // at once
    CHECK(SendNote(processor, 72) == kResultOk); // and one struck after it
    host.Clear();
    host.Run(4800);
    // The MIDI note that was waiting and the screen key struck before the load
    // are gone with the old sound; the key struck after it plays the new one.
    CHECK(processor.Engine().TriggerCount() == 1 && processor.Engine().VoiceNote(0) == 72.0f);
    CHECK(processor.Engine().Model() == 5 && processor.Engine().PitchOffset() == 0.0f);
    PluginHost fresh({48000.0, 2048, false, kRealtime});
    CHECK(fresh.processor->setActive(false) == kResultOk);
    CHECK(LoadState(*fresh.processor, MakeState(kStateVersion, next)) == kResultOk);
    CHECK(fresh.processor->setActive(true) == kResultOk);
    fresh.AddScore({NoteOn(0, 72, kKeyboardVelocity)});
    fresh.Run(4800);
    CHECK(host.Stereo() == fresh.Stereo() && Energy(fresh.Stereo()) > 0.001);
    CHECK(host.allocations == 0);

    // A state loaded while the plug-in is inactive, after automation: the
    // restart at activation begins from the loaded state.
    {
        PluginHost inactive({48000.0, 2048, false, kRealtime});
        inactive.AddScore({Param(0, kParamDamping, 0.7), Param(0, kParamPitchBend, 0.9)});
        inactive.Run(4800); // long enough for the 5 ms smoothing to land on the value
        CHECK(inactive.processor->Engine().ControlValue(Control::Damping)
              == static_cast<float>(EngineDamping(0.7)));
        CHECK(inactive.processor->setActive(false) == kResultOk);
        CHECK(LoadState(*inactive.processor, MakeState(kStateVersion, next)) == kResultOk);
        CHECK(inactive.processor->setActive(true) == kResultOk);
        CHECK(inactive.processor->Engine().ControlValue(Control::Damping)
              == static_cast<float>(EngineDamping(0.6)));
        CHECK(inactive.processor->Engine().PitchOffset() == 0.0f);
        CHECK(SavedState(*inactive.processor) == MakeState(kStateVersion, next));
    }

    // Two complete states loaded in turn from a second thread while audio
    // runs in blocks of one sample. After every block the engine holds one of
    // them whole, never a mixture (review finding TC-R01), and getState()
    // returns the state that was just loaded, whatever the audio thread does.
    {
        PluginHost live({48000.0, 2048, false, kRealtime});
        // The modulation stays at rest in both: the check below reads the
        // knobs' own values from the engine.
        const std::vector<double> low = WithModulation(std::vector<double>(kStateV3Values, 0.1)),
                                  high = WithModulation(std::vector<double>(kStateV3Values, 0.9));
        std::atomic<bool> stop{false};
        std::atomic<int> loads{0};
        std::thread loader([&] {
            bool flip = false;
            while(!stop.load()) {
                std::vector<double> state = flip ? high : low;
                flip = !flip;
                CHECK(LoadState(*live.processor, MakeState(kStateVersion, state)) == kResultOk);
                state[6] = ModelNormalized(ModelIndex(state[6])); // the three stepped ones
                state[9] = IsOn(state[9]) ? 1.0 : 0.0;
                state[10] = PolyphonyNormalized(PolyphonyIndex(state[10]));
                CHECK(SavedState(*live.processor) == MakeState(kStateVersion, state));
                loads.fetch_add(1);
            }
        });
        const DryEngine& engine = live.processor->Engine();
        // Tune, Structure, Brightness, Damping, Position, Excitation, Volume as
        // the engine holds them for a state with every value alike.
        using Seven = std::array<float, 7>;
        const auto holds = [&](const Seven& v) {
            return engine.ControlValue(Control::Tune) == v[0]
                   && engine.ControlValue(Control::Structure) == v[1]
                   && engine.ControlValue(Control::Brightness) == v[2]
                   && engine.ControlValue(Control::Damping) == v[3]
                   && engine.ControlValue(Control::Position) == v[4]
                   && engine.ControlValue(Control::Excitation) == v[5]
                   && engine.ControlValue(Control::Volume) == v[6];
        };
        const auto engine_values = [](double value, bool free) {
            const auto v = static_cast<float>(value);
            return Seven{static_cast<float>(TuneSounding(v, free)), v, v,
                         static_cast<float>(EngineDamping(value)), v, v, v};
        };
        const Seven low_set = engine_values(0.1, false), high_set = engine_values(0.9, true);
        const Seven default_set = {0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 0.8f, 1.0f};
        int low_blocks = 0, high_blocks = 0, switches = 0, last = -1;
        for(int block = 0; block < 2000000 && (switches < 2000 || block < 100000); ++block) {
            live.Process(1);
            const bool is_low = holds(low_set), is_high = holds(high_set);
            // Before the first state arrives: the defaults, also complete.
            CHECK(is_low || is_high || holds(default_set));
            CHECK(!is_low || (engine.Model() == 0 && engine.Polyphony() == 4));
            CHECK(!is_high || (engine.Model() == 5 && engine.Polyphony() == 16));
            low_blocks += is_low;
            high_blocks += is_high;
            const int now = is_low ? 0 : (is_high ? 1 : -1);
            switches += now != last;
            last = now;
            if(block % 4096 == 0) {
                live.Clear();
                std::this_thread::yield();
            }
        }
        stop.store(true);
        loader.join();
        CHECK(low_blocks > 0 && high_blocks > 0 && live.allocations == 0);
        std::printf("  %d states loaded in turn during %d one-sample blocks: %d blocks on the "
                    "one, %d on the other, %d changes seen, never a mixture\n",
                    loads.load(), low_blocks + high_blocks, low_blocks, high_blocks, switches);
    }

    // Random and damaged states from another thread while a performance
    // plays: nothing fails, and the last state wins.
    {
        // Two seconds of notes and automation, then audio without events, so
        // that the last check sees the loaded values untouched.
        PluginHost live({48000.0, 2048, false, kRealtime}, Performance(48000.0, 96000, 31));
        std::atomic<bool> stop{false};
        std::atomic<int> loads{0};
        std::thread loader([&] {
            Lcg random(8);
            while(!stop.load()) {
                std::vector<double> state(kSavedParamCount);
                for(double& v : state)
                    v = random.Unit();
                CHECK(LoadState(*live.processor, MakeState(kStateVersion, state)) == kResultOk);
                if(random.Below(3) == 0) // and damaged ones in between
                    CHECK(LoadState(*live.processor, MakeState(kStateVersion + 1, state))
                          != kResultOk);
                loads.fetch_add(1);
                std::this_thread::yield();
            }
        });
        while((loads.load() < 2000 || live.position < 144000) && live.position < 480000)
            live.Process(64);
        stop.store(true);
        loader.join();
        CHECK(loads.load() > 0 && live.allocations == 0);
        const std::vector<double> final_state =
            WithModulation({0.3, 0.4, 0.5, 0.6, 0.7, 0.8, 0.2, 0.9, 1.0, 1.0, 0.5});
        CHECK(LoadState(*live.processor, MakeState(kStateVersion, final_state)) == kResultOk);
        live.Process(64);
        CHECK(live.processor->Engine().ControlValue(Control::Structure) == 0.4f);
        CHECK(live.processor->Engine().Model() == 1);
        CHECK(live.processor->Engine().Polyphony() == 8);
        std::printf("  %d states loaded from a second thread during %lld samples of audio\n",
                    loads.load(), static_cast<long long>(live.position));
    }
    std::printf("state: version 4 and 45 values, versions 1 to 3 converted; damaged states refused whole; loading "
                "restarts the sound with the new values and a centred pitch wheel\n");
}

// --- More than four voices -----------------------------------------------------

void TestPolyphony() {
    const auto chord = [](std::int64_t at, int count) {
        HostScore score;
        for(int i = 0; i < count; ++i)
            score.push_back(NoteOn(at, 36 + 3 * i, 100));
        return score;
    };
    // Four voices, as always: a sixteen-note chord on one sample starts four
    // notes per quantum and ends with the last four.
    {
        PluginHost host({48000.0, 2048, false, kRealtime}, chord(100, 16));
        host.Run(108 + kQ); // the chord's quantum and no more
        CHECK(host.processor->Engine().Polyphony() == 4);
        CHECK(host.processor->Engine().TriggerCount() == 4);
        host.Run(4 * kQ);
        CHECK(host.processor->Engine().TriggerCount() == 16);
        for(unsigned voice = 0; voice < 4; ++voice)
            CHECK(host.processor->Engine().VoiceNote(voice) == 36.0f + 3.0f * (12 + voice));
        CHECK(host.processor->Engine().RenderedBanks() == 1);
    }
    // Sixteen voices: the whole chord starts in its quantum, every note has
    // its voice, and nothing is taken over.
    for(const int choice : {1, 2}) {
        const int voices = kPolyphonyVoices[choice];
        HostScore score = {Param(0, kParamPolyphony, PolyphonyNormalized(choice)),
                           Param(0, kParamDamping, 0.1)};
        const auto notes = chord(100, 16);
        score.insert(score.end(), notes.begin(), notes.end());
        PluginHost host({48000.0, 2048, false, kRealtime}, score);
        host.Run(108 + kQ);
        const DryEngine& engine = host.processor->Engine();
        CHECK(engine.Polyphony() == static_cast<unsigned>(voices));
        CHECK(engine.TriggerCount() == static_cast<unsigned>(voices));
        CHECK(engine.RenderedBanks() == static_cast<unsigned>(voices / 4));
        host.Run(4 * kQ);
        CHECK(engine.TriggerCount() == 16);
        if(voices == 16)
            for(unsigned voice = 0; voice < 16; ++voice)
                CHECK(engine.VoiceNote(voice) == 36.0f + 3.0f * voice);
        host.Run(24000);
        CHECK(Peak(host.Stereo()) <= OutputStage::kCeiling && Energy(host.Stereo()) > 1.0);
        // Back to four voices while all of it rings: the other banks are gone
        // within 4 ms, the first rings on.
        host.AddScore({Param(host.position, kParamPolyphony, 0.0)});
        host.Run(20 * kQ);
        CHECK(engine.Polyphony() == 4 && engine.RenderedBanks() == 1);
        host.Clear();
        host.Run(4800);
        CHECK(Energy(host.Stereo()) > 1e-3);
        CHECK(host.allocations == 0);
    }
    // The number of voices set while no audio runs counts for the project at
    // once and for the sound from the next block.
    {
        PluginHost host({48000.0, 2048, false, kRealtime});
        host.AddScore({Param(0, kParamPolyphony, 1.0)});
        host.Process(0);
        CHECK(host.processor->Engine().Polyphony() == 4);
        const auto saved = SavedState(*host.processor);
        double stored = -1.0;
        std::memcpy(&stored, saved.data() + 4 + 8 * kSavedPolyphony, sizeof(stored));
        CHECK(stored == 1.0);
        host.Process(64);
        CHECK(host.processor->Engine().Polyphony() == 16);
        // Activation keeps it, as it keeps every parameter.
        CHECK(host.processor->setActive(false) == kResultOk);
        CHECK(host.processor->setActive(true) == kResultOk);
        CHECK(host.processor->Engine().Polyphony() == 16);
    }
    std::printf("polyphony: 4, 8 or 16 voices by parameter 111; a sixteen-note chord starts at "
                "once with sixteen voices; going back to four keeps the first bank ringing\n");
}

// --- The modulation -----------------------------------------------------------

double SourceValue(ModSource source) {
    return ModStepNormalized(static_cast<int>(source), kModSourceCount - 1);
}

// The parameter changes that give a knob its input: a source and a depth
// (-1..+1).
HostScore Route(std::int64_t at, int target, ModSource source, double depth) {
    return {Param(at, ModSourceParam(target), SourceValue(source)),
            Param(at, ModDepthParam(target), ModDepthNormalized(depth))};
}

void SortScore(HostScore& score) {
    std::stable_sort(score.begin(), score.end(),
                     [](const Ev& a, const Ev& b) { return a.sample < b.sample; });
}

// A performance with every source at work: all five knobs listen, the mixer
// multiplies an LFO by the wheel, an LFO's rate follows the aftertouch;
// switches, shapes and inputs change on the way, keys are let go.
HostScore ModulatedPerformance(double rate, std::int64_t total, std::uint32_t seed) {
    HostScore score = Performance(rate, total, seed);
    const auto add = [&score](const HostScore& more) {
        score.insert(score.end(), more.begin(), more.end());
    };
    const auto set = [&score](std::int64_t at, unsigned setting, double value) {
        score.push_back(Param(at, ModParam(setting), value));
    };
    add(Route(0, kModTargetBrightness, ModSource::Lfo1, 0.6));
    add(Route(0, kModTargetStructure, ModSource::Envelope, -0.5));
    add(Route(0, kModTargetPosition, ModSource::SampleHold, 0.8));
    add(Route(0, kModTargetDamping, ModSource::Mix, 0.7));
    add(Route(0, kModTargetTune, ModSource::Velocity, 0.5));
    set(0, kModMixASource, SourceValue(ModSource::Lfo2));
    set(0, kModMixADepth, ModDepthNormalized(1.0));
    set(0, kModMixBSource, SourceValue(ModSource::Wheel));
    set(0, kModMixBDepth, ModDepthNormalized(1.0));
    set(0, kModMixMode, 1.0);
    set(0, kModLfo1Rate, ModRateNormalized(7.0));
    set(0, kModLfo2Rate, ModRateNormalized(3.0));
    set(0, kModSampleHoldRate, ModRateNormalized(15.0));
    set(0, kModLfo1RateSource, SourceValue(ModSource::Aftertouch));
    set(0, kModLfo1RateDepth, ModDepthNormalized(0.5));
    set(0, kModEnvDecay, ModTimeNormalized(0.05));
    // The keys of the first notes are let go again, some more than once.
    for(std::int64_t t : {0, 1, 11, 12, 13, 47, 48, 63, 64, 65, 332, 333, 334, 1023, 1024})
        score.push_back(NoteOff(t + 1500 + 7 * (t % 5), 48 + static_cast<int>(t % 36)));
    Lcg random(seed * 31 + 7);
    for(std::int64_t t = 5; t < total;
        t += 1 + static_cast<std::int64_t>(random.Below(700) * rate / 48000.0)) {
        switch(random.Below(8)) {
            case 0:
            case 1: score.push_back(Param(t, kParamModWheel, random.Unit())); break;
            case 2:
            case 3: score.push_back(Param(t, kParamAftertouch, random.Unit())); break;
            case 4: {
                static constexpr unsigned kSwitches[] = {kModLfo1Sync,      kModLfo2Sync,
                                                         kModLfo1Retrigger, kModLfo2Retrigger,
                                                         kModSampleHoldSync, kModMixMode};
                set(t, kSwitches[random.Below(6)], random.Below(2) ? 1.0 : 0.0);
                break;
            }
            case 5: set(t, random.Below(2) ? kModLfo1Shape : kModLfo2Shape, random.Unit()); break;
            case 6:
                set(t, random.Below(static_cast<std::uint32_t>(kModParamCount)), random.Unit());
                break;
            default: score.push_back(NoteOff(t, static_cast<int>(random.Below(128)))); break;
        }
    }
    SortScore(score);
    return score;
}

// With no knob listening the instrument is the one of 0.3.1, sample for
// sample, whatever the sources do; with one listening the result does not
// depend on how the host cuts its blocks.
void TestModulationSound() {
    {
        const std::int64_t total = 96000;
        const HostScore plain = Performance(48000.0, total, 5);
        HostScore busy = plain;
        Lcg random(77);
        for(std::int64_t t = 0; t < total; t += 1 + random.Below(500)) {
            const unsigned setting = random.Below(static_cast<std::uint32_t>(kModParamCount));
            // The first three knobs keep "no source" and get any depth; the
            // other two get any source and keep the depth of none.
            bool skip = false;
            for(int target = 0; target < kModTargetCount; ++target)
                skip = skip || setting == (target < 3 ? ModTargetSource(target)
                                                      : ModTargetDepth(target));
            if(!skip)
                busy.push_back(Param(t, ModParam(setting), random.Unit()));
            if(random.Below(3) == 0)
                busy.push_back(
                    Param(t, random.Below(2) ? kParamModWheel : kParamAftertouch, random.Unit()));
            if(random.Below(5) == 0)
                busy.push_back(NoteOff(t, 48 + static_cast<int>(random.Below(36))));
        }
        SortScore(busy);
        PluginHost quiet({48000.0, 2048, false, kRealtime}, plain);
        PluginHost moving({48000.0, 2048, false, kRealtime}, busy);
        moving.SetTransport(true, 133.0, 17.25);
        quiet.Run(total, VaryingBlocks());
        moving.Run(total, VaryingBlocks());
        CHECK(Energy(quiet.Stereo()) > 0.01);
        CHECK(quiet.Stereo() == moving.Stereo());
        const Modulation& mod = moving.processor->Bridge().Mod();
        CHECK(!mod.AnyActive() && mod.Playing() && mod.Tempo() == 133.0);
        CHECK(moving.meters.empty() && quiet.meters.empty());
        CHECK(quiet.allocations == 0 && moving.allocations == 0);
        std::printf("modulation at rest: %zu changes of its settings, wheel, aftertouch, keys "
                    "and a playing song, but no knob with source and depth: the samples of the "
                    "plain performance\n",
                    busy.size() - plain.size());
    }
    for(const double rate : {48000.0, 44100.0, 96000.0}) {
        const auto total = static_cast<std::int64_t>(rate);
        const HostScore score = ModulatedPerformance(rate, total, 9);
        const auto render = [&](auto next_block, bool with_song) {
            PluginHost host({rate, 2048, false, kRealtime}, score);
            if(with_song)
                host.SetTransport(true, 126.5, 3.0);
            host.Run(total, next_block);
            CHECK(host.allocations == 0);
            CHECK(host.processor->Bridge().Mod().AnyActive());
            return host.Stereo();
        };
        const std::vector<float> reference = render([] { return 64; }, true);
        CHECK(Energy(reference) > 0.01);
        for(const int block : {1, 7, 12, 333, 2048})
            CHECK(render([block] { return block; }, true) == reference);
        CHECK(render(VaryingBlocks(), true) == reference);
        // The song matters (two switches follow it), and so does the modulation.
        const std::vector<float> without_song = render([] { return 64; }, false);
        CHECK(without_song != reference);
        CHECK(render(VaryingBlocks(), false) == without_song);
        PluginHost plain({rate, 2048, false, kRealtime}, Performance(rate, total, 9));
        plain.Run(total, 64);
        CHECK(plain.Stereo() != without_song);
        std::printf("  %g Hz: %zu events with every source at work; identical for blocks of 1, "
                    "7, 12, 64, 333, 2048 and varying sizes, with and without a playing song\n",
                    rate, score.size());
    }
    std::printf("modulation and block sizes: one absolute event list gives one result\n");
}

// What a knob's input does to the engine, by numbers.
void TestModulationTargets() {
    PluginHost host({48000.0, 2048, false, kRealtime});
    const Processor& processor = *host.processor;
    const DryEngine& engine = processor.Engine();
    const EngineBridge& bridge = processor.Bridge();
    const auto settle = [&] { host.Run(4800); }; // 100 ms: the 5 ms smoothing has landed
    const auto close_to = [](float a, double b) { return std::fabs(static_cast<double>(a) - b) < 1e-6; };
    const auto now = [&] { return host.position; };

    // The wheel on Structure, +50 %: the knob's value plus half the wheel.
    host.AddScore({Param(now(), kParamStructure, 0.3)});
    host.AddScore(Route(now(), kModTargetStructure, ModSource::Wheel, 0.5));
    settle();
    CHECK(bridge.Mod().Active(kModTargetStructure) && bridge.Modulated(kModTargetStructure));
    CHECK(engine.ControlValue(Control::Structure) == 0.3f); // the wheel is at rest
    host.AddScore({Param(now(), kParamModWheel, 1.0)});
    settle();
    CHECK(close_to(engine.ControlValue(Control::Structure), 0.8));
    CHECK(close_to(bridge.ModulatedValue(kModTargetStructure), 0.8));
    host.AddScore({Param(now(), kParamModWheel, 0.5)});
    settle();
    CHECK(close_to(engine.ControlValue(Control::Structure), 0.55));
    // The knob moves under its input: the sum follows.
    host.AddScore({Param(now(), kParamStructure, 0.1)});
    settle();
    CHECK(close_to(engine.ControlValue(Control::Structure), 0.35));
    // The sum stays within the knob's travel.
    host.AddScore({Param(now(), kParamStructure, 0.9), Param(now(), kParamModWheel, 1.0)});
    settle();
    CHECK(engine.ControlValue(Control::Structure) == 1.0f);
    host.AddScore(Route(now(), kModTargetStructure, ModSource::Wheel, -1.0));
    settle();
    CHECK(engine.ControlValue(Control::Structure) == 0.0f);
    // No depth: the knob's own value again, exactly, and the engine is left alone.
    host.AddScore({Param(now(), ModDepthParam(kModTargetStructure), 0.5)});
    settle();
    CHECK(!bridge.Modulated(kModTargetStructure) && !bridge.Mod().AnyActive());
    CHECK(engine.ControlValue(Control::Structure) == 0.9f);
    // The same with a depth but no source.
    host.AddScore(Route(now(), kModTargetStructure, ModSource::Wheel, 0.25));
    settle();
    CHECK(close_to(engine.ControlValue(Control::Structure), 1.0) && bridge.Modulated(kModTargetStructure));
    host.AddScore({Param(now(), ModSourceParam(kModTargetStructure), 0.0)});
    settle();
    CHECK(!bridge.Modulated(kModTargetStructure));
    CHECK(engine.ControlValue(Control::Structure) == 0.9f);

    // Damping in the parameter's sense: a positive depth damps more. The
    // engine has it the other way round.
    host.AddScore({Param(now(), kParamDamping, 0.4)});
    host.AddScore(Route(now(), kModTargetDamping, ModSource::Wheel, 0.5));
    settle();
    CHECK(close_to(bridge.ModulatedValue(kModTargetDamping), 0.9));
    CHECK(close_to(engine.ControlValue(Control::Damping), EngineDamping(0.9)));
    host.AddScore(Route(now(), kModTargetDamping, ModSource::None, 0.5));
    settle();
    CHECK(engine.ControlValue(Control::Damping) == static_cast<float>(EngineDamping(0.4)));

    // Tune: twelve semitones at 100 %. In semitones while the lock is closed:
    // the sum is rounded. Free, it is not.
    host.AddScore({Param(now(), kParamTune, TuneNormalized(-3.0)),
                   Param(now(), kParamModWheel, 0.52)});
    host.AddScore(Route(now(), kModTargetTune, ModSource::Wheel, 1.0));
    settle();
    CHECK(engine.ControlValue(Control::Tune) == static_cast<float>(TuneNormalized(3.0))); // -3 + 6.24
    CHECK(close_to(bridge.ModulatedValue(kModTargetTune), TuneNormalized(3.0)));
    host.AddScore({Param(now(), kParamTuneFree, 1.0)});
    settle();
    CHECK(close_to(engine.ControlValue(Control::Tune), TuneNormalized(-3.0 + 12.0 * 0.52)));
    host.AddScore({Param(now(), kParamTuneFree, 0.0), Param(now(), kParamModWheel, 1.0)});
    host.AddScore(Route(now(), kModTargetTune, ModSource::Wheel, -0.5));
    settle();
    CHECK(engine.ControlValue(Control::Tune) == static_cast<float>(TuneNormalized(-9.0)));
    // The knob moves under its input, by a semitone that rounds away alone.
    host.AddScore({Param(now(), kParamTune, TuneNormalized(-2.6))});
    settle();
    CHECK(engine.ControlValue(Control::Tune) == static_cast<float>(TuneNormalized(-9.0))); // -3 - 6
    host.AddScore({Param(now(), ModSourceParam(kModTargetTune), 0.0)});
    settle();
    CHECK(engine.ControlValue(Control::Tune) == static_cast<float>(TuneNormalized(-3.0)));
    CHECK(!bridge.Mod().AnyActive());

    // The aftertouch and the velocity are sources like the wheel.
    host.AddScore({Param(now(), kParamPosition, 0.2), Param(now(), kParamAftertouch, 0.5),
                   Param(now(), kParamBrightness, 0.25)});
    host.AddScore(Route(now(), kModTargetPosition, ModSource::Aftertouch, 1.0));
    host.AddScore(Route(now(), kModTargetBrightness, ModSource::Velocity, 1.0));
    host.AddScore({NoteOn(now() + 24, 60, 64)});
    settle();
    CHECK(close_to(engine.ControlValue(Control::Position), 0.7));
    CHECK(bridge.Mod().Value(ModSource::Velocity) == 64.0f / 127.0f);
    CHECK(close_to(engine.ControlValue(Control::Brightness), 0.25 + 64.0 / 127.0));
    // An LFO swings both ways around the knob's value and stays in its reach.
    host.AddScore(Route(now(), kModTargetPosition, ModSource::Lfo1, 0.25));
    host.AddScore({Param(now(), ModParam(kModLfo1Rate), ModRateNormalized(5.0)),
                   Param(now(), kParamPosition, 0.5)});
    settle();
    float low = 1.0f, high = 0.0f;
    for(int block = 0; block < 2000; ++block) { // 0.5 s: more than two periods
        host.Process(12);
        low = std::min(low, bridge.ModulatedValue(kModTargetPosition));
        high = std::max(high, bridge.ModulatedValue(kModTargetPosition));
    }
    CHECK(low >= 0.25f - 1e-6f && low < 0.26f && high <= 0.75f + 1e-6f && high > 0.74f);
    CHECK(host.allocations == 0);
    std::printf("modulation targets: wheel, aftertouch, velocity and an LFO move Structure, "
                "Damping (in the parameter's sense), Tune (12 semitones, rounded while locked) "
                "and Position; without source or depth the knob's own value, exactly\n");
}

// The gate of the envelope (the held keys), the song's time and what the
// window is told.
void TestModulationPerformance() {
    // Keys held: MIDI keys by their note-offs, screen keys by their release.
    {
        PluginHost host({48000.0, 2048, false, kRealtime});
        Processor& processor = *host.processor;
        const Modulation& mod = processor.Bridge().Mod();
        host.AddScore({Param(0, ModParam(kModEnvAttack), ModTimeNormalized(0.01)),
                       Param(0, ModParam(kModEnvDecay), ModTimeNormalized(0.02)),
                       Param(0, ModParam(kModEnvSustain), 0.6),
                       Param(0, ModParam(kModEnvRelease), ModTimeNormalized(0.02))});
        host.Run(480);
        CHECK(!processor.GateHeld() && !mod.Gate() && mod.Value(ModSource::Envelope) == 0.0f);
        host.AddScore({NoteOn(host.position + 5, 60, 100), NoteOn(host.position + 30, 64, 90)});
        host.Run(240); // 5 ms: in the attack
        CHECK(processor.GateHeld() && mod.Gate());
        const float rising = mod.Value(ModSource::Envelope);
        CHECK(rising > 0.2f && rising < 0.8f);
        host.Run(4800); // attack and decay are over: the sustain level
        CHECK(std::fabs(mod.Value(ModSource::Envelope) - 0.6f) < 0.01f);
        // One of two keys let go: the gate stays. A note-off for a key that
        // is not held, and one with a note-on of velocity 0: nothing, and the gate ends.
        host.AddScore({NoteOff(host.position + 3, 60), NoteOff(host.position + 9, 72)});
        host.Run(480);
        CHECK(processor.GateHeld() && mod.Gate());
        CHECK(std::fabs(mod.Value(ModSource::Envelope) - 0.6f) < 0.01f);
        host.AddScore({NoteOn(host.position + 3, 64, 0)});
        host.Run(48);
        CHECK(!processor.GateHeld() && !mod.Gate());
        host.Run(9600);
        CHECK(mod.Value(ModSource::Envelope) == 0.0f);
        // The sound does not end with the key: a struck resonator rings.
        CHECK(processor.Engine().TriggerCount() == 2);
        // The same key struck twice needs one release.
        host.AddScore({NoteOn(host.position, 67, 100), NoteOn(host.position + 100, 67, 100),
                       NoteOff(host.position + 200, 67)});
        host.Run(150);
        CHECK(mod.Gate());
        host.Run(330);
        CHECK(!mod.Gate());
        // A screen key holds the gate until it is let go.
        CHECK(SendNote(processor, 72) == kResultOk);
        host.Run(480);
        CHECK(processor.GateHeld() && mod.Gate() && mod.Value(ModSource::Velocity) == 100.0f / 127.0f);
        CHECK(SendNote(processor, 74) == kResultOk);
        host.Run(480);
        CHECK(SendNote(processor, 72, 0) == kResultOk);
        host.Run(480);
        CHECK(mod.Gate());
        CHECK(SendNote(processor, 74, 0) == kResultOk);
        host.Run(480);
        CHECK(!processor.GateHeld() && !mod.Gate());
        // A tap that is over before the next block still starts the envelope.
        host.Run(9600);
        CHECK(mod.Value(ModSource::Envelope) == 0.0f);
        CHECK(SendNote(processor, 76) == kResultOk && SendNote(processor, 76, 0) == kResultOk);
        host.Process(64);
        CHECK(mod.Value(ModSource::Envelope) > 0.0f);
        host.Process(64);
        CHECK(!mod.Gate());
        // Keys held when the plug-in is switched off are not held afterwards.
        host.AddScore({NoteOn(host.position, 60, 100)});
        host.Run(480);
        CHECK(mod.Gate());
        CHECK(processor.setActive(false) == kResultOk && processor.setActive(true) == kResultOk);
        host.Run(480);
        CHECK(!processor.GateHeld() && !mod.Gate() && mod.Value(ModSource::Envelope) == 0.0f);
        CHECK(host.allocations == 0);
    }
    // The song: tempo, position and whether it plays, as the host tells them.
    {
        PluginHost host({48000.0, 2048, false, kRealtime});
        const Modulation& mod = host.processor->Bridge().Mod();
        const auto close_to = [&] {
            // Within a quantum of the host's position at the end of the block.
            return std::fabs(mod.SongPosition() - host.SongPosition())
                   < 2.0 * 12.0 / 48000.0 * mod.Tempo() / 60.0 + 1e-5;
        };
        host.Run(480); // a host that tells nothing: 120 BPM, standing
        CHECK(mod.Tempo() == 120.0 && !mod.Playing() && mod.SongPosition() == 0.0);
        host.SetTransport(false, 90.0, 8.0);
        host.Run(480);
        CHECK(mod.Tempo() == 90.0 && !mod.Playing());
        host.SetTransport(true, 90.0, 8.0);
        host.Run(48000, VaryingBlocks());
        CHECK(mod.Playing() && close_to() && std::fabs(mod.SongPosition() - 9.5) < 0.01);
        // A jump back (a loop), a jump far ahead, a start before the song's zero.
        for(const double position : {4.0, 100000.25, -2.0, 1000000.0}) {
            host.SetTransport(true, 90.0, position);
            host.Run(4800, VaryingBlocks());
            CHECK(mod.Playing() && close_to());
        }
        // The tempo changes while the song plays: the position keeps pace.
        host.SetTransport(true, 174.0, host.SongPosition());
        host.Run(48000, VaryingBlocks());
        CHECK(mod.Tempo() == 174.0 && close_to());
        host.SetTransport(false, 174.0, host.SongPosition());
        host.Run(480);
        const double stopped = mod.SongPosition();
        host.Run(4800);
        CHECK(!mod.Playing() && mod.SongPosition() == stopped);
        // No tempo worth the name: the default.
        host.SetTransport(true, 0.0, 0.0);
        host.Run(480);
        CHECK(mod.Tempo() == 120.0);
        host.NoTransport();
        host.Run(480);
        CHECK(mod.Tempo() == 120.0 && !mod.Playing());
        // A synchronised LFO follows the song: after a jump its phase is the
        // song position's, whatever it was before.
        host.AddScore({Param(host.position, ModParam(kModLfo1Sync), 1.0),
                       Param(host.position, ModParam(kModLfo1Rate), ModDivisionNormalized(8))});
        host.SetTransport(true, 120.0, 16.75);
        host.Process(48);
        const double phase = mod.LfoPhase(0);
        const double expected = mod.SongPosition() - std::floor(mod.SongPosition());
        CHECK(std::fabs(phase - expected) < 0.002 || std::fabs(phase - expected) > 0.998);
        CHECK(host.allocations == 0);
    }
    // The window is told what a modulated knob sounds like, now and then;
    // about the others it hears nothing.
    {
        PluginHost host({48000.0, 2048, false, kRealtime});
        host.Run(48000);
        CHECK(host.meters.empty());
        host.AddScore(Route(host.position, kModTargetBrightness, ModSource::Lfo1, 0.5));
        host.AddScore({Param(host.position, ModParam(kModLfo1Rate), ModRateNormalized(2.0))});
        host.Run(48000, 64);
        CHECK(!host.meters.empty() && host.meters.size() <= 35); // every 30 ms at most
        CHECK(host.meters.size() >= 25);
        double low = 1.0, high = 0.0;
        for(const auto& [id, value] : host.meters) {
            CHECK(id == MeterParam(kModTargetBrightness) && value >= 0.0 && value <= 1.0);
            low = std::min(low, value);
            high = std::max(high, value);
        }
        CHECK(low < 0.1 && high > 0.9); // 0.5 +- 0.5
        // A value that stands still is told once: the last one told is the
        // knob's value, as close as the step below which nothing is told.
        host.AddScore(Route(host.position, kModTargetBrightness, ModSource::Wheel, 0.5));
        host.AddScore({Param(host.position, kParamModWheel, 0.4)});
        host.Run(9600);
        const double standing = host.processor->Bridge().ModulatedValue(kModTargetBrightness);
        CHECK(std::fabs(standing - 0.7) < 1e-6);
        CHECK(std::fabs(host.meters.back().second - standing) < Processor::kMeterStep);
        host.meters.clear();
        host.Run(48000);
        CHECK(host.meters.empty());
        // Switched off and on again, it is told again, though it is the same.
        host.AddScore({Param(host.position, ModDepthParam(kModTargetBrightness), 0.5)});
        host.Run(4800);
        CHECK(host.meters.empty());
        host.AddScore({Param(host.position, ModDepthParam(kModTargetBrightness), 0.75)});
        host.Run(4800);
        CHECK(host.meters.size() >= 1 && host.meters.size() <= 4
              && std::fabs(host.meters.back().second - standing) < Processor::kMeterStep);
        // One-sample blocks: no more often than with large ones.
        host.AddScore(Route(host.position, kModTargetBrightness, ModSource::Lfo1, 0.5));
        host.Run(480);
        host.meters.clear();
        host.Run(24000, 1);
        CHECK(!host.meters.empty() && host.meters.size() <= 18);
        CHECK(host.allocations == 0);
    }
    // A restart begins the modulation anew: the same samples as a fresh
    // instance with the same state.
    {
        const std::vector<double> state = WithModulation(
            {},
            {{ModTargetSource(kModTargetBrightness), SourceValue(ModSource::Lfo1)},
             {ModTargetDepth(kModTargetBrightness), 0.9},
             {ModTargetSource(kModTargetPosition), SourceValue(ModSource::SampleHold)},
             {ModTargetDepth(kModTargetPosition), 0.1},
             {ModTargetSource(kModTargetStructure), SourceValue(ModSource::Envelope)},
             {ModTargetDepth(kModTargetStructure), 0.8},
             {kModLfo1Rate, 0.8},
             {kModSampleHoldRate, 0.9}});
        const auto notes = [](std::int64_t at) {
            return HostScore{NoteOn(at + 10, 60, 100), NoteOn(at + 3000, 67, 90),
                             NoteOff(at + 6000, 60), NoteOn(at + 9000, 72, 110)};
        };
        PluginHost used({48000.0, 2048, false, kRealtime});
        CHECK(LoadState(*used.processor, MakeState(kStateVersion, state)) == kResultOk);
        used.AddScore(notes(0));
        used.AddScore({Param(100, kParamModWheel, 0.7), Param(200, kParamAftertouch, 0.3)});
        used.Run(30000, VaryingBlocks());
        CHECK(used.processor->setActive(false) == kResultOk);
        CHECK(used.processor->setActive(true) == kResultOk);
        const std::int64_t silence = 12000;
        used.Run(silence, 256);
        used.Clear();
        used.AddScore(notes(used.position));
        used.Run(24000, 256);
        PluginHost fresh({48000.0, 2048, false, kRealtime});
        CHECK(fresh.processor->setActive(false) == kResultOk);
        CHECK(LoadState(*fresh.processor, SavedState(*used.processor)) == kResultOk);
        CHECK(fresh.processor->setActive(true) == kResultOk);
        fresh.Run(silence, 256);
        fresh.Clear();
        fresh.AddScore(notes(fresh.position));
        fresh.Run(24000, 256);
        CHECK(Energy(fresh.Stereo()) > 0.001 && used.Stereo() == fresh.Stereo());
        // The wheel and the aftertouch are no part of a project.
        CHECK(SavedState(*used.processor) == MakeState(kStateVersion, state));
    }
    std::printf("modulation in performance: held MIDI and screen keys are the envelope's gate; "
                "tempo, position, jumps and stops of the song arrive; the window hears a "
                "modulated knob's value at most every 30 ms; a restart begins the modulation "
                "anew\n");
}

// The cases of Codex's review of 0.4.0 (TC-R15 to TC-R24) that need no window.
void TestModulationReview() {
    const auto beat_distance = [](double a, double b) { return std::fabs(a - b); };
    // TC-R16: a key struck and let go within one quantum gives one quantum of
    // attack, from MIDI and from the screen, whatever the block size.
    {
        const auto tap = [](bool screen, int block, int samples) {
            PluginHost host({48000.0, 2048, false, kRealtime});
            host.Run(480);
            if(screen) {
                CHECK(SendNote(*host.processor, 60) == kResultOk
                      && SendNote(*host.processor, 60, 0) == kResultOk);
            } else {
                host.AddScore({NoteOn(host.position, 60, 100), NoteOff(host.position, 60)});
            }
            host.Run(samples, block);
            CHECK(host.processor->Engine().TriggerCount() == 1 && !host.processor->GateHeld());
            return host.processor->Bridge().Mod().Value(ModSource::Envelope);
        };
        const float peak = tap(false, 12, 12);
        CHECK(peak > 0.03f && peak < 0.05f); // 0.25 ms of an attack of 6.3 ms
        CHECK(tap(true, 12, 12) == peak);
        const float later = tap(false, 12, 2048);
        CHECK(later > 0.0f && later < peak);
        for(const int block : {12, 64, 333, 2048})
            CHECK(tap(true, block, 2048) == later && tap(false, block, 2048) == later);
        // Struck between two quanta, both events land on the next one.
        PluginHost host({48000.0, 2048, false, kRealtime});
        host.AddScore({NoteOn(1, 60, 100), NoteOff(2, 60)});
        host.Run(24);
        CHECK(host.processor->Bridge().Mod().Value(ModSource::Envelope) == peak);
    }
    // TC-R17: notes with numbers are held one by one.
    {
        PluginHost host({48000.0, 2048, false, kRealtime});
        const auto held_after = [&host](HostScore events) {
            for(Ev& ev : events)
                ev.sample = host.position;
            host.AddScore(events);
            host.Run(48);
            CHECK(host.processor->GateHeld() == host.processor->Bridge().Mod().Gate());
            return host.processor->GateHeld();
        };
        CHECK(held_after({NoteOnAs(0, 60, 100, 11), NoteOnAs(0, 60, 100, 12)}));
        CHECK(held_after({NoteOffAs(0, 60, 11)}));
        CHECK(held_after({NoteOffAs(0, 60, 11), NoteOffAs(0, 60, 13), NoteOffAs(0, 62, 12)}));
        CHECK(!held_after({NoteOffAs(0, 60, 12)}));
        // Every number but -1 is one; the same number again is the same note.
        CHECK(held_after({NoteOnAs(0, 60, 100, 0), NoteOnAs(0, 60, 100, -2)}));
        CHECK(held_after({NoteOnAs(0, 60, 100, 0), NoteOffAs(0, 60, 0)}));
        CHECK(!held_after({NoteOffAs(0, 60, -2)}));
        // A note-off without a number ends one note, one with a number also a
        // note struck without.
        CHECK(held_after({NoteOnAs(0, 60, 100, 11), NoteOnAs(0, 60, 100, 12)}));
        CHECK(held_after({NoteOff(0, 60)}));
        CHECK(held_after({NoteOffAs(0, 60, 11)})); // that was the one just ended
        CHECK(!held_after({NoteOff(0, 60)}));
        CHECK(held_after({NoteOn(0, 60, 100)}) && !held_after({NoteOffAs(0, 60, 7)}));
        // More than there is room for: the rest of one pitch counts as the
        // last one struck.
        const int room = static_cast<int>(Processor::kNumberedNotes);
        HostScore many;
        for(int id = 0; id < room + 4; ++id)
            many.push_back(NoteOnAs(0, 60, 100, id));
        CHECK(held_after(many));
        many.clear();
        for(int id = 0; id < room; ++id)
            many.push_back(NoteOffAs(0, 60, id));
        CHECK(held_after(many));
        CHECK(held_after({NoteOffAs(0, 60, room), NoteOffAs(0, 60, room + 1),
                          NoteOffAs(0, 60, room + 2)}));
        CHECK(!held_after({NoteOffAs(0, 60, room + 3)}));
        CHECK(host.allocations == 0);
    }
    // TC-R18: a note-off does not move the strikes of an unordered list.
    {
        const auto render = [](const HostScore& score) {
            PluginHost host({48000.0, 2048, false, kRealtime}, score);
            host.Run(4800, 480);
            return host.Stereo();
        };
        const auto plain = render({NoteOn(0, 60, 100), NoteOn(24, 72, 100)});
        CHECK(Energy(plain) > 1e-4);
        CHECK(render({NoteOn(0, 60, 100), NoteOff(120, 60), NoteOn(24, 72, 100)}) == plain);
    }
    // TC-R19: the note value of a rate is the one the display shows, also
    // where a float would fall on the other side of the edge.
    {
        const double edge = 8.0 / 17.0 - 1e-10;
        CHECK(ModDivisionIndex(edge) == 7 && ModDivisionIndex(static_cast<float>(edge)) == 8);
        PluginHost host({48000.0, 2048, false, kRealtime});
        host.AddScore({Param(0, ModParam(kModLfo1Sync), 1.0), Param(0, ModParam(kModLfo1Rate), edge)});
        host.SetTransport(true, 120.0, 1.2);
        host.Process(12);
        CHECK(std::fabs(host.processor->Bridge().Mod().LfoPhase(0) - 1.2 / kModDivisionBeats[7])
              < 0.001);
    }
    // TC-R20: small jumps arrive, whether the host counts samples or not; a
    // steady song is not told again, so its blocks do not matter.
    {
        for(const bool counts : {true, false}) {
            PluginHost host({48000.0, 2048, false, kRealtime});
            const Modulation& mod = host.processor->Bridge().Mod();
            if(!counts)
                host.NoSampleCount();
            host.SetTransport(true, 120.0, 4.0);
            host.Run(4800, 480);
            CHECK(beat_distance(mod.SongPosition(), host.SongPosition()) < 1e-5);
            for(const double jump : {0.005, -0.005}) {
                host.SetTransport(true, 120.0, host.SongPosition() + jump);
                host.Run(4800, 480);
                CHECK(beat_distance(mod.SongPosition(), host.SongPosition()) < 1e-5);
            }
            // Below a millisecond only the sample count can tell.
            host.SetTransport(true, 120.0, host.SongPosition() + 0.001); // 24 samples
            host.Run(4800, 480);
            const double off = beat_distance(mod.SongPosition(), host.SongPosition());
            CHECK(counts ? off < 1e-5 : off > 0.0009 && off < 0.0011);
        }
        const HostScore score = ModulatedPerformance(48000.0, 48000, 21);
        const auto render = [&score](int block) {
            PluginHost host({48000.0, 2048, false, kRealtime}, score);
            host.NoSampleCount();
            host.SetTransport(true, 126.5, 3.0);
            host.Run(48000, block);
            return host.Stereo();
        };
        const std::vector<float> reference = render(64);
        for(const int block : {1, 7, 333, 2048})
            CHECK(render(block) == reference);
    }
    // TC-R23: an input off for a moment, a quantum or less, is told again.
    {
        PluginHost host({48000.0, 2048, false, kRealtime});
        host.AddScore(Route(0, kModTargetBrightness, ModSource::Wheel, 0.5));
        host.AddScore({Param(0, kParamModWheel, 0.4)});
        host.Run(9600, 480);
        CHECK(!host.meters.empty());
        const double standing = host.meters.back().second;
        for(const int samples : {12, 1, 0}) {
            host.meters.clear();
            const std::int64_t at = host.position + 24;
            host.AddScore({Param(at, ModDepthParam(kModTargetBrightness), 0.5),
                           Param(at + samples, ModDepthParam(kModTargetBrightness), 0.75)});
            host.Run(4800, 480);
            CHECK(!host.meters.empty() && host.meters.size() <= 3);
            CHECK(std::fabs(host.meters.back().second - standing) < Processor::kMeterStep);
        }
        CHECK(host.allocations == 0);
    }
    // TC-R24: a mixer input set to the mixer is an input without a source, in
    // the project as in the sound.
    {
        std::vector<double> self = WithModulation({}, {{kModMixASource, SourceValue(ModSource::Mix)},
                                                       {kModMixBSource, SourceValue(ModSource::Mix)}});
        const std::vector<double> none = WithModulation({}, {});
        PluginHost loaded({48000.0, 2048, false, kRealtime});
        CHECK(LoadState(*loaded.processor, MakeState(kStateVersion, self)) == kResultOk);
        CHECK(SavedState(*loaded.processor) == MakeState(kStateVersion, none));
        PluginHost told({48000.0, 2048, false, kRealtime});
        const auto before = SavedState(*told.processor);
        told.AddScore({Param(0, ModParam(kModMixASource), SourceValue(ModSource::Mix)),
                       Param(0, ModParam(kModMixBSource), SourceValue(ModSource::Mix))});
        told.Run(480);
        CHECK(SavedState(*told.processor) == before);
        IPtr<Controller> controller = owned(new Controller());
        CHECK(controller->initialize(nullptr) == kResultOk);
        for(const unsigned input : {kModMixASource, kModMixBSource}) {
            CHECK(controller->setParamNormalized(ModParam(input), SourceValue(ModSource::Lfo2))
                  == kResultOk);
            CHECK(controller->getParamNormalized(ModParam(input)) == SourceValue(ModSource::Lfo2));
            CHECK(controller->setParamNormalized(ModParam(input), SourceValue(ModSource::Mix))
                  == kResultOk);
            CHECK(controller->getParamNormalized(ModParam(input)) == 0.0);
        }
        // A knob may well listen to the mixer.
        CHECK(controller->setParamNormalized(ModSourceParam(0), SourceValue(ModSource::Mix))
              == kResultOk);
        CHECK(controller->getParamNormalized(ModSourceParam(0)) == SourceValue(ModSource::Mix));
        CHECK(controller->terminate() == kResultOk);
    }
    std::printf("modulation, review of 0.4.0: taps, numbered notes, unordered lists, note values, "
                "small jumps, meters and the mixer's own inputs\n");
}

// The cases of Codex's review of 0.4.1 (TC-R25 to TC-R28).
void TestModulationReview2() {
    // TC-R25: a note held beyond the room for numbered notes stays in one
    // place, so its one release ends it, whatever became free meanwhile.
    {
        const int room = static_cast<int>(Processor::kNumberedNotes);
        const auto start = [room](PluginHost& host) {
            HostScore many;
            for(int id = 0; id < room; ++id)
                many.push_back(NoteOnAs(0, 60, 100, id));
            many.push_back(NoteOnAs(0, 67, 100, 900));
            host.AddScore(many);
            host.Run(48);
        };
        const auto held_after = [](PluginHost& host, HostScore events) {
            for(Ev& ev : events)
                ev.sample = host.position;
            host.AddScore(events);
            host.Run(48);
            CHECK(host.processor->GateHeld() == host.processor->Bridge().Mod().Gate());
            return host.processor->GateHeld();
        };
        HostScore rest;
        for(int id = 1; id < room; ++id)
            rest.push_back(NoteOffAs(0, 60, id));
        // Struck again once there is room.
        {
            PluginHost host({48000.0, 2048, false, kRealtime});
            start(host);
            CHECK(held_after(host, {NoteOffAs(0, 60, 0), NoteOnAs(0, 67, 100, 900)}));
            CHECK(held_after(host, rest));
            CHECK(!held_after(host, {NoteOffAs(0, 67, 900)}));
            CHECK(host.allocations == 0);
        }
        // Another number of the same pitch is another note, in the table now;
        // each ends with its own release, in either order.
        for(const bool first : {true, false}) {
            PluginHost host({48000.0, 2048, false, kRealtime});
            start(host);
            CHECK(held_after(host, {NoteOffAs(0, 60, 0), NoteOnAs(0, 67, 100, 901)}));
            CHECK(held_after(host, rest));
            CHECK(held_after(host, {NoteOffAs(0, 67, first ? 900 : 901)}));
            CHECK(!held_after(host, {NoteOffAs(0, 67, first ? 901 : 900)}));
        }
        // Two beyond the room on one pitch count as the last one: the gate
        // does not stay open, whichever is let go last.
        for(const bool first : {true, false}) {
            PluginHost host({48000.0, 2048, false, kRealtime});
            start(host);
            CHECK(held_after(host, {NoteOnAs(0, 67, 100, 901)}));
            CHECK(held_after(host, {NoteOffAs(0, 60, 0), NoteOnAs(0, 67, 100, 900)}));
            CHECK(held_after(host, rest));
            CHECK(held_after(host, {NoteOffAs(0, 67, first ? 900 : 901)}));
            CHECK(!held_after(host, {NoteOffAs(0, 67, first ? 901 : 900)}));
        }
        // A key without a number is a note of its own beside it, and a
        // release without a number ends both, one after the other.
        {
            PluginHost host({48000.0, 2048, false, kRealtime});
            start(host);
            CHECK(held_after(host, {NoteOn(0, 67, 100), NoteOffAs(0, 60, 0)}));
            CHECK(held_after(host, rest));
            CHECK(held_after(host, {NoteOffAs(0, 67, 900)}));
            CHECK(!held_after(host, {NoteOff(0, 67)}));
        }
        {
            PluginHost host({48000.0, 2048, false, kRealtime});
            start(host);
            CHECK(held_after(host, {NoteOn(0, 67, 100), NoteOffAs(0, 60, 0)}));
            CHECK(held_after(host, rest));
            CHECK(held_after(host, {NoteOff(0, 67)}));
            CHECK(!held_after(host, {NoteOff(0, 67)}));
        }
        // A restart knows of none.
        {
            PluginHost host({48000.0, 2048, false, kRealtime});
            start(host);
            CHECK(host.processor->setActive(false) == kResultOk
                  && host.processor->setActive(true) == kResultOk);
            CHECK(!held_after(host, {}));
            CHECK(held_after(host, {NoteOnAs(0, 67, 100, 900)}));
            CHECK(!held_after(host, {NoteOffAs(0, 67, 900)}));
        }
    }
    // TC-R26: a loop of exactly one block begins anew with every block; also
    // with a call without samples in between.
    for(const bool flush : {false, true}) {
        PluginHost host({48000.0, 2048, false, kRealtime});
        const Modulation& mod = host.processor->Bridge().Mod();
        host.AddScore({Param(0, ModParam(kModSampleHoldSync), 1.0),
                       Param(0, ModParam(kModSampleHoldRate), 0.0),
                       Param(0, ModParam(kModSampleHoldSmooth), 0.0)});
        host.Run(48);
        const double start = 2966.0 / 24000.0; // 34 samples before a 1/32
        double end = 0.0;
        float value = 0.0f;
        for(int pass = 0; pass < 200; ++pass) {
            host.SetTransport(true, 120.0, start);
            host.Process(24);
            if(flush) {
                host.SetTransport(true, 120.0, start);
                host.Process(0);
            }
            if(pass == 0) {
                end = mod.SongPosition();
                value = mod.Value(ModSource::SampleHold);
            }
            CHECK(mod.SongPosition() == end && mod.Value(ModSource::SampleHold) == value);
        }
        CHECK(std::fabs(end - start - 24.0 / 24000.0) < 1e-6);
        CHECK(host.allocations == 0);
    }
    // TC-R27: a position the host rounds, to 1/96 or to the MIDI clock's
    // 1/24, does not disturb a song whose sample count runs on: the same
    // samples at every block size, and the same as from an exact host.
    {
        const HostScore score = ModulatedPerformance(48000.0, 96000, 21);
        const auto render = [&score](double grid, int block) {
            PluginHost host({48000.0, 2048, false, kRealtime}, score);
            host.RoundPosition(grid);
            host.SetTransport(true, 126.5, 3.0);
            host.Run(96000, block);
            CHECK(std::fabs(host.processor->Bridge().Mod().SongPosition() - host.SongPosition())
                  < 1e-3);
            return host.Stereo();
        };
        const std::vector<float> exact = render(0.0, 64);
        for(const double grid : {1.0 / 96.0, 1.0 / 24.0})
            for(const int block : {12, 64, 333, 2048})
                CHECK(render(grid, block) == exact);
    }
    // The other side of it: what is no rounding is still followed.
    {
        // A tempo that moved within a block: at once.
        PluginHost host({48000.0, 2048, false, kRealtime});
        const Modulation& mod = host.processor->Bridge().Mod();
        host.SetTransport(true, 120.0, 4.0);
        host.Run(4800, 480);
        host.SetTransport(true, 140.0, host.SongPosition() + 0.004, false);
        host.Run(480, 480);
        CHECK(std::fabs(mod.SongPosition() - host.SongPosition()) < 1e-5);
        // A song a little faster than the tempo the host names: within a few
        // milliseconds, for as long as it plays.
        for(const double song : {120.2, 119.8}) {
            for(const int block : {64, 480}) {
                PluginHost drifting({48000.0, 2048, false, kRealtime});
                drifting.NameTempo(120.0);
                drifting.SetTransport(true, song, 4.0);
                double furthest = 0.0;
                for(int second = 0; second < 20; ++second) {
                    drifting.Run(48000, block);
                    furthest = std::max(furthest,
                                        std::fabs(drifting.processor->Bridge().Mod().SongPosition()
                                                  - drifting.SongPosition()));
                }
                CHECK(furthest > 0.001 && furthest < 0.01); // 0.067 without
            }
        }
        // A jump the sample count does not show, larger than any rounding.
        PluginHost jumping({48000.0, 2048, false, kRealtime});
        jumping.SetTransport(true, 120.0, 4.0);
        jumping.Run(4800, 480);
        jumping.SetTransport(true, 120.0, jumping.SongPosition() + 0.06, false);
        jumping.Run(480, 480);
        CHECK(std::fabs(jumping.processor->Bridge().Mod().SongPosition() - jumping.SongPosition())
              < 1e-5);
    }
    // TC-R28: a drag of a ring ends once, also if the host's answer to the
    // end, or to the beginning, leads back to the ring.
    for(const char during : {'e', 'b', 'p'}) {
        std::string told;
        ModRing* view = nullptr;
        bool answered = false; // the host answers once
        const auto tell = [&told, &view, &answered, during](char kind) {
            told += kind;
            if(kind == during && !answered) {
                answered = true;
                view->LetGo();
            }
        };
        ModRing::Callbacks callbacks;
        callbacks.begin = [tell] { tell('b'); };
        callbacks.change = [tell](double) { tell('p'); };
        callbacks.end = [tell] { tell('e'); };
        const auto ring = VSTGUI::makeOwned<ModRing>(VSTGUI::CRect(0, 0, 14, 14), "Test", true,
                                                     std::move(callbacks));
        view = ring;
        VSTGUI::MouseDownEvent down(VSTGUI::CPoint(5, 100), VSTGUI::MouseButton::Left);
        ring->onMouseDownEvent(down);
        VSTGUI::MouseMoveEvent move(VSTGUI::CPoint(5, 50), VSTGUI::MouseButton::Left);
        ring->onMouseMoveEvent(move);
        VSTGUI::MouseMoveEvent further(VSTGUI::CPoint(5, 40), VSTGUI::MouseButton::Left);
        ring->onMouseMoveEvent(further);
        VSTGUI::MouseCancelEvent cancel;
        ring->onMouseCancelEvent(cancel);
        CHECK(told == (during == 'e' ? "bppe" : during == 'b' ? "be" : "bpe"));
    }
    std::printf("modulation, review of 0.4.1: notes beyond the table, loops of one block, rounded "
                "positions, drift, a ring let go from within the host's answer\n");
}

// --- The controller -----------------------------------------------------------

std::string Text(Controller& controller, ParamID id, double normalized) {
    String128 string{};
    CHECK(controller.getParamStringByValue(id, normalized, string) == kResultOk);
    return StringConvert::convert(string);
}

bool Typed(Controller& controller, ParamID id, const char* text, ParamValue& normalized) {
    String128 string{};
    StringConvert::convert(std::string(text), string);
    return controller.getParamValueByString(id, string, normalized) == kResultOk;
}

void TestController() {
    IPtr<Controller> controller = owned(new Controller());
    CHECK(controller->initialize(nullptr) == kResultOk);
    CHECK(controller->getParameterCount() == kControllerParamCount && kControllerParamCount == 53);

    // The parameters as the host sees them: first those up to 0.3.x.
    const struct {
        ParamID id;
        const char* title;
        int32 steps;
        double default_value;
    } expected[] = {{100, "Tune", 0, 0.5},       {101, "Structure", 0, 0.5},
                    {102, "Brightness", 0, 0.5}, {103, "Damping", 0, 0.5},
                    {104, "Position", 0, 0.5},   {105, "Excitation", 0, 0.8},
                    {106, "Model", 5, 0.0},      {107, "Volume", 0, 1.0},
                    {108, "Pitch Bend", 0, 0.5}, {109, "Filter", 0, 1.0},
                    {110, "Tune Free", 1, 0.0},  {111, "Polyphony", 2, 0.0}};
    for(int i = 0; i < static_cast<int>(std::size(expected)); ++i) {
        ParameterInfo info{};
        CHECK(controller->getParameterInfo(i, info) == kResultOk);
        CHECK(info.id == expected[i].id && info.stepCount == expected[i].steps);
        CHECK(StringConvert::convert(info.title) == expected[i].title);
        CHECK(info.defaultNormalizedValue == expected[i].default_value);
        // Everything can be automated but the number of voices.
        CHECK(((info.flags & ParameterInfo::kCanAutomate) != 0) == (info.id != kParamPolyphony));
        CHECK(((info.flags & ParameterInfo::kIsList) != 0)
              == (info.id == kParamModel || info.id == kParamTuneFree
                  || info.id == kParamPolyphony));
        CHECK(controller->getParamNormalized(info.id) == expected[i].default_value);
    }

    // Since 0.4.0: the modulation. Its 34 settings in the order of
    // ModSetting, then the mod wheel and the aftertouch, then the five values
    // the processor writes for the window.
    {
        const struct {
            ParamID id;
            const char* title;
            int32 steps;
            double default_value;
        } mod[] = {{112, "LFO 1 Shape", 3, 0.0},
                   {113, "LFO 1 Rate", 0, 0.5},
                   {114, "LFO 1 Sync", 1, 0.0},
                   {115, "LFO 1 Retrigger", 1, 0.0},
                   {116, "LFO 1 Rate Mod Source", 8, 0.0},
                   {117, "LFO 1 Rate Mod Depth", 0, 0.5},
                   {118, "LFO 2 Shape", 3, 0.0},
                   {119, "LFO 2 Rate", 0, 0.25},
                   {120, "LFO 2 Sync", 1, 0.0},
                   {121, "LFO 2 Retrigger", 1, 0.0},
                   {122, "LFO 2 Rate Mod Source", 8, 0.0},
                   {123, "LFO 2 Rate Mod Depth", 0, 0.5},
                   {124, "Env Attack", 0, 0.2},
                   {125, "Env Decay", 0, 0.6},
                   {126, "Env Sustain", 0, 0.5},
                   {127, "Env Release", 0, 0.65},
                   {128, "S&H Rate", 0, 0.7},
                   {129, "S&H Sync", 1, 0.0},
                   {130, "S&H Smooth", 0, 0.0},
                   {131, "Mix Mode", 1, 0.0},
                   {132, "Mix A Source", 8, 0.0},
                   {133, "Mix A Depth", 0, 0.5},
                   {134, "Mix B Source", 8, 0.0},
                   {135, "Mix B Depth", 0, 0.5},
                   {136, "Tune Mod Source", 8, 0.0},
                   {137, "Tune Mod Depth", 0, 0.5},
                   {138, "Structure Mod Source", 8, 0.0},
                   {139, "Structure Mod Depth", 0, 0.5},
                   {140, "Brightness Mod Source", 8, 0.0},
                   {141, "Brightness Mod Depth", 0, 0.5},
                   {142, "Damping Mod Source", 8, 0.0},
                   {143, "Damping Mod Depth", 0, 0.5},
                   {144, "Position Mod Source", 8, 0.0},
                   {145, "Position Mod Depth", 0, 0.5},
                   {146, "Mod Wheel", 0, 0.0},
                   {147, "Aftertouch", 0, 0.0},
                   {148, "Tune Modulated", 0, 0.0},
                   {149, "Structure Modulated", 0, 0.0},
                   {150, "Brightness Modulated", 0, 0.0},
                   {151, "Damping Modulated", 0, 0.0},
                   {152, "Position Modulated", 0, 0.0}};
        CHECK(std::size(mod) == kControllerParamCount - 12);
        for(int i = 0; i < static_cast<int>(std::size(mod)); ++i) {
            ParameterInfo info{};
            CHECK(controller->getParameterInfo(12 + i, info) == kResultOk);
            CHECK(info.id == mod[i].id && info.stepCount == mod[i].steps);
            CHECK(StringConvert::convert(info.title) == mod[i].title);
            CHECK(info.defaultNormalizedValue == mod[i].default_value);
            CHECK(controller->getParamNormalized(info.id) == mod[i].default_value);
            const bool meter = info.id >= kParamMeterFirst;
            // Lists and switches are chosen in the window; everything
            // continuous can be automated; the meters are read only.
            CHECK(((info.flags & ParameterInfo::kIsList) != 0) == (mod[i].steps > 0));
            CHECK(((info.flags & ParameterInfo::kCanAutomate) != 0) == (mod[i].steps == 0 && !meter));
            CHECK(((info.flags & ParameterInfo::kIsReadOnly) != 0) == meter);
            if(IsModParam(info.id)) {
                // The step count the host sees is the one the modulation uses,
                // and the default the one a fresh instance has.
                CHECK(ModSettingSteps(ModSettingOf(info.id)) == mod[i].steps);
                CHECK(kDefaults[info.id - kFirstParam] == mod[i].default_value);
            }
        }
        // Sources and shapes by name; typed by name in any case or by number.
        const ParamID source = ModSourceParam(kModTargetBrightness);
        for(int choice = 0; choice < kModSourceCount; ++choice) {
            const double value = ModStepNormalized(choice, kModSourceCount - 1);
            CHECK(Text(*controller, source, value) == kModSourceNames[choice]);
            CHECK(controller->normalizedParamToPlain(source, value) == choice);
            CHECK(controller->plainParamToNormalized(source, choice) == value);
        }
        CHECK(Text(*controller, source, 0.0) == "None" && Text(*controller, source, 1.0) == "Aftertouch");
        CHECK(Text(*controller, ModParam(kModLfo2Shape), 1.0) == "Saw");
        CHECK(Text(*controller, ModParam(kModMixMode), 0.0) == "Sum"
              && Text(*controller, ModParam(kModMixMode), 1.0) == "Product");
        ParamValue typed = 0.3;
        CHECK(Typed(*controller, source, " lfo 2 ", typed)
              && typed == ModStepNormalized(2, kModSourceCount - 1));
        CHECK(Typed(*controller, source, "9", typed) && typed == 1.0);
        CHECK(Typed(*controller, ModParam(kModLfo1Shape), "TRIANGLE", typed)
              && typed == ModStepNormalized(1, 3));
        typed = 0.3;
        for(const char* text : {"0", "10", "1.5", "LFO", "LFO 3", "-1"})
            CHECK(!Typed(*controller, source, text, typed) && typed == 0.3);
        // Depth: -100 to +100 %, none in the middle.
        const ParamID depth = ModDepthParam(kModTargetBrightness);
        CHECK(Text(*controller, depth, 0.0) == "-100" && Text(*controller, depth, 0.5) == "0"
              && Text(*controller, depth, 0.7) == "40" && Text(*controller, depth, 1.0) == "100");
        CHECK(Typed(*controller, depth, "-40 %", typed) && std::fabs(typed - 0.3) < 1e-12);
        CHECK(Typed(*controller, depth, "250", typed) && typed == 1.0);
        CHECK(ModDepth(0.5) == 0.0 && ModDepth(0.0) == -1.0 && ModDepth(1.0) == 1.0);
        // A rate is a frequency, or a note value while its Sync is on.
        const ParamID rate = ModParam(kModLfo1Rate), sync = ModParam(kModLfo1Sync);
        CHECK(Text(*controller, rate, 0.5) == "1.00 Hz" && Text(*controller, rate, 0.0) == "0.05 Hz"
              && Text(*controller, rate, 1.0) == "20.00 Hz");
        CHECK(Typed(*controller, rate, "2 Hz", typed) && std::fabs(ModRateHz(typed) - 2.0) < 1e-9);
        CHECK(Typed(*controller, rate, "0,5", typed) && std::fabs(ModRateHz(typed) - 0.5) < 1e-9);
        typed = 0.3;
        CHECK(!Typed(*controller, rate, "1/4", typed) && typed == 0.3);
        CHECK(controller->setParamNormalized(sync, 1.0) == kResultOk);
        CHECK(Text(*controller, rate, 0.5) == "1/4" && Text(*controller, rate, 0.0) == "8 bars"
              && Text(*controller, rate, 1.0) == "1/32");
        // The other rates keep their own reading.
        CHECK(Text(*controller, ModParam(kModLfo2Rate), 0.5) == "1.00 Hz"
              && Text(*controller, ModParam(kModSampleHoldRate), 0.5) == "1.00 Hz");
        for(int division = 0; division < kModDivisionCount; ++division) {
            CHECK(Typed(*controller, rate, kModDivisionNames[division], typed)
                  && ModDivisionIndex(typed) == division);
            CHECK(Text(*controller, rate, typed) == kModDivisionNames[division]);
        }
        typed = 0.3;
        CHECK(!Typed(*controller, rate, "2 Hz", typed) && typed == 0.3);
        CHECK(controller->setParamNormalized(sync, 0.0) == kResultOk);
        CHECK(Text(*controller, rate, 0.5) == "1.00 Hz");
        CHECK(controller->setParamNormalized(ModParam(kModSampleHoldSync), 1.0) == kResultOk);
        CHECK(Text(*controller, ModParam(kModSampleHoldRate), 0.5) == "1/4"
              && Text(*controller, rate, 0.5) == "1.00 Hz");
        CHECK(controller->setParamNormalized(ModParam(kModSampleHoldSync), 0.0) == kResultOk);
        // The envelope's times.
        const ParamID attack = ModParam(kModEnvAttack);
        CHECK(Text(*controller, attack, 0.0) == "1.0 ms" && Text(*controller, attack, 0.5) == "100 ms"
              && Text(*controller, attack, 1.0) == "10.00 s");
        CHECK(Typed(*controller, attack, "250 ms", typed)
              && std::fabs(ModTimeSeconds(typed) - 0.25) < 1e-9);
        CHECK(Typed(*controller, attack, "2 s", typed)
              && std::fabs(ModTimeSeconds(typed) - 2.0) < 1e-9);
        CHECK(Typed(*controller, attack, "40", typed)
              && std::fabs(ModTimeSeconds(typed) - 0.04) < 1e-9);
        CHECK(Text(*controller, ModParam(kModEnvSustain), 0.5) == "50");
        CHECK(Text(*controller, kParamModWheel, 1.0) == "100");
    }

    // Tune in whole semitones, the default: shown, typed and sounding so.
    CHECK(Text(*controller, kParamTune, 0.5) == "0" && Text(*controller, kParamTune, 0.0) == "-24");
    CHECK(Text(*controller, kParamTune, 0.5 + 0.37 / 48.0) == "0");
    CHECK(Text(*controller, kParamTune, 0.5 + 6.6 / 48.0) == "7");
    {
        ParamValue snapped = 0.0;
        CHECK(Typed(*controller, kParamTune, "7.4 st", snapped)
              && std::fabs(TuneSemitones(snapped) - 7.0) < 1e-9);
        CHECK(Typed(*controller, kParamTune, "-99", snapped) && snapped == 0.0);
    }
    CHECK(TuneSounding(0.5 + 0.37 / 48.0, false) == 0.5 && TuneSounding(0.0, false) == 0.0);
    CHECK(TuneSounding(0.5 + 0.37 / 48.0, true) == 0.5 + 0.37 / 48.0);
    for(int semitones = -24; semitones <= 24; ++semitones) // every semitone is a fixed point
        CHECK(std::fabs(TuneSemitones(TuneSounding(TuneNormalized(semitones), false)) - semitones)
              < 1e-9);
    CHECK(Text(*controller, kParamTuneFree, 0.0) == "Off" && Text(*controller, kParamTuneFree, 1.0) == "On");
    CHECK(Text(*controller, kParamTuneFree, 0.49) == "Off" && Text(*controller, kParamTuneFree, 0.5) == "On");
    {
        ParamValue on = 0.5;
        CHECK(Typed(*controller, kParamTuneFree, " ON ", on) && on == 1.0);
        CHECK(Typed(*controller, kParamTuneFree, "off", on) && on == 0.0);
        CHECK(Typed(*controller, kParamTuneFree, "1", on) && on == 1.0);
    }
    // Damping: a higher value damps more; the engine gets the mirror image.
    CHECK(EngineDamping(0.0) == 1.0 && EngineDamping(1.0) == 0.0 && EngineDamping(0.5) == 0.5);
    CHECK(EngineDamping(std::nan("")) == 1.0);
    // The filter: its cutoff in Hz, "off" when fully open.
    CHECK(Text(*controller, kParamFilter, 1.0) == "off" && Text(*controller, kParamFilter, 0.0) == "100");
    CHECK(Text(*controller, kParamFilter, kFilterTop) == "20000");
    {
        ParamValue filter = 0.0;
        CHECK(Typed(*controller, kParamFilter, "1000 Hz", filter)
              && std::fabs(FilterHz(filter) - 1000.0) < 1e-6);
        CHECK(Typed(*controller, kParamFilter, "OFF", filter) && filter == 1.0);
        CHECK(Typed(*controller, kParamFilter, "5", filter) && filter == 0.0); // clamped
    }

    // With free tuning on, Tune is continuous.
    CHECK(controller->setParamNormalized(kParamTuneFree, 1.0) == kResultOk);
    CHECK(Text(*controller, kParamTune, 0.5) == "0.00" && Text(*controller, kParamTune, 0.0) == "-24.00");
    CHECK(Text(*controller, kParamTune, 1.0) == "24.00");
    CHECK(Text(*controller, kParamTune, 0.5 + 0.37 / 48.0) == "0.37");
    CHECK(Text(*controller, kParamTune, 0.5 - 0.001 / 48.0) == "0.00"); // no "-0.00"
    CHECK(controller->normalizedParamToPlain(kParamTune, 0.75) == 12.0);
    CHECK(controller->plainParamToNormalized(kParamTune, -12.0) == 0.25);
    CHECK(Text(*controller, kParamStructure, 0.5) == "0.500" && Text(*controller, kParamDamping, 1.0) == "1.000");
    CHECK(Text(*controller, kParamVolume, 1.0) == "100.0" && Text(*controller, kParamVolume, 0.0) == "0.0");
    CHECK(Text(*controller, kParamVolume, 0.255) == "25.5");
    CHECK(Text(*controller, kParamPitchBend, 0.5) == "0.00" && Text(*controller, kParamPitchBend, 0.0) == "-2.00");
    CHECK(Text(*controller, kParamPitchBend, 1.0) == "2.00");
    // A MIDI pitch wheel in its centre (8192 of 16383) is exactly no bend.
    CHECK(PitchBendSemitones(8192.0 / 16383.0) == 0.0 && PitchBendSemitones(0.5) == 0.0);
    CHECK(PitchBendSemitones(0.0) == -2.0 && PitchBendSemitones(1.0) == 2.0);

    // The model: display, typed text, normalized value and engine agree on
    // the VST3 step rule, for every value a host or a MIDI controller can send.
    for(int model = 0; model < kModelCount; ++model) {
        CHECK(Text(*controller, kParamModel, ModelNormalized(model)) == kModelNames[model]);
        ParamValue normalized = -1.0;
        CHECK(Typed(*controller, kParamModel, kModelNames[model], normalized)
              && normalized == ModelNormalized(model));
        std::string shouted = kModelNames[model];
        for(char& c : shouted)
            c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        CHECK(Typed(*controller, kParamModel, ("  " + shouted + " ").c_str(), normalized)
              && normalized == ModelNormalized(model));
        CHECK(Typed(*controller, kParamModel, std::to_string(model + 1).c_str(), normalized)
              && normalized == ModelNormalized(model));
        CHECK(controller->normalizedParamToPlain(kParamModel, ModelNormalized(model)) == model);
        CHECK(controller->plainParamToNormalized(kParamModel, model) == ModelNormalized(model));
    }
    {
        PluginHost host({48000.0, 2048, false, kRealtime});
        std::vector<double> candidates;
        for(int cc = 0; cc < 128; ++cc)
            candidates.push_back(cc / 127.0);
        for(int i = 0; i <= 600; ++i)
            candidates.push_back(i / 600.0);
        for(int step = 1; step <= 5; ++step) // just below and on every boundary
            for(const double delta : {-1e-12, 0.0, 1e-12})
                candidates.push_back(step / 6.0 + delta);
        for(const double value : candidates) {
            const int model = ModelIndex(value);
            CHECK(model == std::min(5, static_cast<int>(value * 6)));
            CHECK(Text(*controller, kParamModel, value) == kModelNames[model]);
            host.AddScore({Param(host.position, kParamModel, value)});
            host.Process(16);
            CHECK(host.processor->Engine().DesiredModel() == static_cast<unsigned>(model));
        }
    }

    // The number of voices: 4, 8 or 16, by the same step rule, shown, typed
    // and in the engine.
    CHECK(Text(*controller, kParamPolyphony, 0.0) == "4" && Text(*controller, kParamPolyphony, 0.5) == "8");
    CHECK(Text(*controller, kParamPolyphony, 1.0) == "16");
    {
        ParamValue voices = 0.123;
        CHECK(Typed(*controller, kParamPolyphony, "16", voices) && voices == 1.0);
        CHECK(Typed(*controller, kParamPolyphony, " 8 voices ", voices) && voices == 0.5);
        CHECK(Typed(*controller, kParamPolyphony, "4", voices) && voices == 0.0);
        for(const char* text : {"0", "5", "12", "32", "-4", "8.5", "sixteen"}) {
            voices = 0.123;
            CHECK(!Typed(*controller, kParamPolyphony, text, voices) && voices == 0.123);
        }
        for(int choice = 0; choice < kPolyphonyChoices; ++choice) {
            CHECK(controller->normalizedParamToPlain(kParamPolyphony, PolyphonyNormalized(choice))
                  == choice);
            CHECK(controller->plainParamToNormalized(kParamPolyphony, choice)
                  == PolyphonyNormalized(choice));
        }
        PluginHost host({48000.0, 2048, false, kRealtime});
        for(int i = 0; i <= 300; ++i) {
            const double value = i / 300.0;
            const int expected_voices = value < 1.0 / 3.0 ? 4 : (value < 2.0 / 3.0 ? 8 : 16);
            CHECK(PolyphonyVoices(value) == expected_voices);
            CHECK(Text(*controller, kParamPolyphony, value) == std::to_string(expected_voices));
            host.AddScore({Param(host.position, kParamPolyphony, value)});
            host.Process(16);
            CHECK(host.processor->Engine().Polyphony() == static_cast<unsigned>(expected_voices));
        }
    }

    // Typed values: strict. One finite number, optionally the unit, nothing
    // else; on refusal the output value stays as it was.
    double value = 7.0;
    for(const auto& [text, unit, parsed] :
        {std::tuple{"50", "%", 50.0}, std::tuple{" 50 % ", "%", 50.0},
         std::tuple{"+2.5", "", 2.5}, std::tuple{"2,5", "", 2.5}, std::tuple{"-7ST", "st", -7.0},
         std::tuple{"1e2", "", 100.0}, std::tuple{"-0.5", "st", -0.5}})
        CHECK(ParseTypedNumber(text, unit, value) && value == parsed);
    const char* const junk[] = {"",     "   ",  "foo",  "12junk",   "nan",      "NaN",  "inf",
                                "+inf", "-inf", "1,2,3", "st",      "5 s",      "--5",  "+",
                                "+-5",  "++5",  "-+5",  "+-5 st",   "infinity", "1e999", "0x10",
                                "5 5",  "1.2.3", "%",   "1e",       "-",        "."};
    for(const char* text : junk) {
        value = 7.0;
        CHECK(!ParseTypedNumber(text, "st", value));
        CHECK(value == 7.0);
        for(int i = 0; i < kParamCount; ++i) {
            const ParamID param = kFirstParam + static_cast<ParamID>(i);
            // "5 s" is five seconds for the envelope's times, and only there.
            if(std::string(text) == "5 s"
               && (param == ModParam(kModEnvAttack) || param == ModParam(kModEnvDecay)
                   || param == ModParam(kModEnvRelease)))
                continue;
            ParamValue normalized = 0.123;
            CHECK(!Typed(*controller, param, text, normalized));
            CHECK(normalized == 0.123);
        }
    }
    ParamValue normalized = 0.0;
    CHECK(Typed(*controller, kParamTune, "-7.5 st", normalized)
          && std::fabs(TuneSemitones(normalized) + 7.5) < 1e-12);
    CHECK(Typed(*controller, kParamTune, "+30", normalized) && normalized == 1.0); // clamped
    CHECK(Typed(*controller, kParamTune, "-99 st", normalized) && normalized == 0.0);
    CHECK(Typed(*controller, kParamTune, "0,37", normalized)
          && std::fabs(TuneSemitones(normalized) - 0.37) < 1e-12); // not snapped to semitones
    CHECK(Typed(*controller, kParamStructure, "0.25", normalized) && normalized == 0.25);
    CHECK(Typed(*controller, kParamStructure, "3", normalized) && normalized == 1.0);
    CHECK(Typed(*controller, kParamVolume, "50 %", normalized) && normalized == 0.5);
    CHECK(Typed(*controller, kParamVolume, "50", normalized) && normalized == 0.5);
    CHECK(Typed(*controller, kParamVolume, "250", normalized) && normalized == 1.0);
    CHECK(Typed(*controller, kParamPitchBend, "1", normalized)
          && std::fabs(PitchBendSemitones(normalized) - 1.0) < 1e-3);
    CHECK(Typed(*controller, kParamPitchBend, "-2 st", normalized) && normalized == 0.0);
    for(const char* text : {"0", "7", "2.5", "Modal", "Stereo Strings 2", "-1"}) {
        normalized = 0.123;
        CHECK(!Typed(*controller, kParamModel, text, normalized) && normalized == 0.123);
    }

    // MIDI: the firmware's controller numbers, on all 16 channels of bus 0.
    IMidiMapping* mapping = nullptr;
    CHECK(controller->queryInterface(IMidiMapping::iid, reinterpret_cast<void**>(&mapping))
          == kResultOk);
    const std::pair<int, ParamID> map[] = {
        {kPitchBend, kParamPitchBend}, {20, kParamTune},     {21, kParamStructure},
        {22, kParamBrightness},        {23, kParamDamping},  {24, kParamPosition},
        {25, kParamExcitation},        {28, kParamModel},    {33, kParamVolume},
        {74, kParamFilter},            {kCtrlModWheel, kParamModWheel},
        {kAfterTouch, kParamAftertouch}}; // the last two since 0.4.0, for the modulation
    for(int16 channel = 0; channel < 16; ++channel) {
        for(const auto& [number, param] : map) {
            ParamID id = 0;
            CHECK(mapping->getMidiControllerAssignment(0, channel,
                                                       static_cast<CtrlNumber>(number), id)
                  == kResultTrue);
            CHECK(id == param);
        }
        int mapped = 0;
        for(int number = 0; number < kCountCtrlNumber; ++number) {
            ParamID id = 0;
            mapped += mapping->getMidiControllerAssignment(0, channel,
                                                           static_cast<CtrlNumber>(number), id)
                      == kResultTrue;
        }
        CHECK(mapped == 12); // none of the firmware's reverb or polyphony controllers
        for(int number = 0; number < kCountCtrlNumber; ++number) { // and none for the voices
            ParamID assigned = 0;
            if(mapping->getMidiControllerAssignment(0, channel, static_cast<CtrlNumber>(number),
                                                    assigned)
               == kResultTrue)
                CHECK(assigned != kParamPolyphony);
        }
        ParamID id = 0;
        for(const int unused : {26, 27, 29, 30, 31, 32, 2, 7, 64, int{kCtrlPolyPressure}})
            CHECK(mapping->getMidiControllerAssignment(0, channel,
                                                       static_cast<CtrlNumber>(unused), id)
                  != kResultTrue);
        CHECK(mapping->getMidiControllerAssignment(1, channel, 20, id) != kResultTrue);
    }
    ParamID id = 0;
    CHECK(mapping->getMidiControllerAssignment(0, 16, 20, id) != kResultTrue);
    CHECK(mapping->getMidiControllerAssignment(0, -1, 20, id) != kResultTrue);
    mapping->release();

    // The controller takes over what the processor saved; the pitch wheel
    // returns to its centre on both sides, the mod wheel and the aftertouch
    // to rest.
    {
        PluginHost host({48000.0, 2048, false, kRealtime});
        const std::vector<double> values =
            WithModulation({0.1, 0.2, 0.3, 0.4, 0.55, 0.6, 0.8, 0.7, 0.35, 1.0, 0.5},
                           {{kModLfo1Sync, 1.0},
                            {kModLfo1Rate, 0.5},
                            {kModEnvRelease, 0.9},
                            {ModTargetSource(kModTargetTune), 1.0},
                            {ModTargetDepth(kModTargetTune), 0.125}});
        CHECK(LoadState(*host.processor, MakeState(kStateVersion, values)) == kResultOk);
        CHECK(controller->setParamNormalized(kParamPitchBend, 0.9) == kResultOk);
        CHECK(controller->setParamNormalized(kParamModWheel, 0.8) == kResultOk);
        CHECK(controller->setParamNormalized(kParamAftertouch, 0.7) == kResultOk);
        const auto load = [&](const std::vector<char>& bytes) {
            MemoryStream stream;
            int32 written = 0;
            if(!bytes.empty())
                stream.write(const_cast<char*>(bytes.data()), static_cast<int32>(bytes.size()),
                             &written);
            int64 start = 0;
            stream.seek(0, IBStream::kIBSeekSet, &start);
            return controller->setComponentState(&stream);
        };
        const auto saved = SavedState(*host.processor);
        CHECK(load(saved) == kResultOk);
        for(int i = 0; i < kSavedParamCount; ++i)
            CHECK(controller->getParamNormalized(
                      kFirstParam + static_cast<ParamID>(kSavedIndex[static_cast<std::size_t>(i)]))
                  == values[static_cast<std::size_t>(i)]);
        CHECK(controller->getParamNormalized(kParamPitchBend) == kDefaultPitchBend);
        CHECK(controller->getParamNormalized(kParamModWheel) == kDefaultModWheel
              && controller->getParamNormalized(kParamAftertouch) == kDefaultAftertouch);
        // The rate of LFO 1 reads as the state's Sync has it.
        CHECK(Text(*controller, ModParam(kModLfo1Rate), 0.5) == "1/4");
        // A state of version 3 brings the modulation back to its start.
        CHECK(load(MakeState(3, {0.1, 0.2, 0.3, 0.4, 0.55, 0.6, 0.8, 0.7, 0.35, 1.0, 0.5}))
              == kResultOk);
        for(int setting = 0; setting < kModParamCount; ++setting)
            CHECK(controller->getParamNormalized(ModParam(static_cast<unsigned>(setting)))
                  == ModSettingDefault(static_cast<unsigned>(setting)));
        CHECK(Text(*controller, ModParam(kModLfo1Rate), 0.5) == "1.00 Hz");
        CHECK(load(saved) == kResultOk);
        // Damaged: nothing changes, the pitch wheel included.
        CHECK(controller->setParamNormalized(kParamPitchBend, 0.9) == kResultOk);
        std::vector<double> broken = values;
        broken[3] = std::numeric_limits<double>::quiet_NaN();
        for(const auto& bytes :
            {MakeState(kStateVersion, broken), MakeState(kStateVersion + 1, values),
             std::vector<char>(saved.begin(), saved.end() - 1), std::vector<char>{}}) {
            CHECK(load(bytes) != kResultOk);
            for(int i = 0; i < kSavedParamCount; ++i)
                CHECK(controller->getParamNormalized(
                          kFirstParam + static_cast<ParamID>(kSavedIndex[static_cast<std::size_t>(i)]))
                      == values[static_cast<std::size_t>(i)]);
            CHECK(controller->getParamNormalized(kParamPitchBend) == 0.9);
        }
        CHECK(controller->setComponentState(nullptr) != kResultOk);
    }

    // The controller's own state: the window's zoom, whether the keyboard
    // shows, (version 2) where its octave keys have put it, and (version 3)
    // which page the window shows.
    constexpr int32 kNone = -1000;
    const auto window_state = [](int32 version, double zoom, int keyboard, int32 transpose,
                                 int32 page = -1000) { // kNone
        auto stream = owned(new MemoryStream());
        int32 written = 0;
        stream->write(&version, sizeof(version), &written);
        stream->write(&zoom, sizeof(zoom), &written);
        if(keyboard >= 0) {
            int8 flag = static_cast<int8>(keyboard);
            stream->write(&flag, sizeof(flag), &written);
        }
        if(transpose != kNone)
            stream->write(&transpose, sizeof(transpose), &written);
        if(page != kNone) {
            int8 byte = static_cast<int8>(page);
            stream->write(&byte, sizeof(byte), &written);
        }
        int64 start = 0;
        stream->seek(0, IBStream::kIBSeekSet, &start);
        return stream;
    };
    const auto is = [&](double zoom, bool keyboard, int32 transpose, int page = 0) {
        MemoryStream state;
        CHECK(controller->getState(&state) == kResultOk);
        CHECK(state.getSize() == 4 + 8 + 1 + 4 + 1 && kControllerStateVersion == 3);
        CHECK(state.getData()[17] == page && controller->WindowSettings().page == page);
        int32 version = 0, saved_transpose = 0;
        double saved_zoom = 0.0;
        std::memcpy(&version, state.getData(), sizeof(version));
        std::memcpy(&saved_zoom, state.getData() + 4, sizeof(saved_zoom));
        std::memcpy(&saved_transpose, state.getData() + 13, sizeof(saved_transpose));
        return version == kControllerStateVersion && saved_zoom == zoom
               && (state.getData()[12] != 0) == keyboard && saved_transpose == transpose
               && controller->WindowSettings().transpose == transpose;
    };
    CHECK(is(1.0, true, -12)); // keyboard shown by default, at C3..C5
    CHECK(controller->setState(window_state(2, 1.5, 0, 24)) == kResultOk);
    CHECK(is(1.5, false, 24));
    CHECK(controller->setState(window_state(3, 1.25, 1, 12, 1)) == kResultOk);
    CHECK(is(1.25, true, 12, 1)); // the modulation's page
    // Version 2 has no page: the window shows the engine's again.
    CHECK(controller->setState(window_state(2, 1.5, 0, 24)) == kResultOk);
    CHECK(is(1.5, false, 24, 0));
    // Version 1 has no transposition: the keyboard starts at C3..C5 again.
    CHECK(controller->setState(window_state(1, 10.0, 1, kNone)) == kResultOk);
    CHECK(is(kMaxEditorZoom, true, -12)); // finite but out of range: pulled in
    CHECK(controller->setState(window_state(2, 0.01, 0, -24)) == kResultOk);
    CHECK(is(kMinEditorZoom, false, -24));
    for(const auto& bad :
        {window_state(4, 1.5, 1, 0, 0), window_state(3, 1.5, 1, 0), window_state(3, 1.5, 1, 0, 2),
         window_state(3, 1.5, 1, 0, -1), window_state(3, 1.5, 1, 0, 255),
         window_state(0, 1.5, 1, kNone), window_state(1, 1.5, -1, kNone),
         window_state(2, 1.5, 1, kNone), window_state(2, 1.5, 1, 6), window_state(2, 1.5, 1, 36),
         window_state(2, 1.5, 1, -36),
         window_state(1, std::numeric_limits<double>::quiet_NaN(), 1, kNone),
         window_state(1, std::numeric_limits<double>::infinity(), 1, kNone),
         window_state(1, 1.5, 2, kNone), window_state(1, 1.5, 255, kNone)}) {
        CHECK(controller->setState(bad) != kResultOk);
        CHECK(is(kMinEditorZoom, false, -24)); // a rejected state changes nothing
    }
    CHECK(ClampKeyboardTranspose(-13) == -12 && ClampKeyboardTranspose(100) == 24
          && ClampKeyboardTranspose(-100) == -24 && ClampKeyboardTranspose(11) == 0);
    MemoryStream empty;
    CHECK(controller->setState(&empty) != kResultOk && controller->setState(nullptr) != kResultOk);
    // No host messages available: a screen key plays nothing and nothing breaks.
    CHECK(!controller->PlayNote(60));
    CHECK(!controller->PlayNote(-1) && !controller->PlayNote(128));
    controller->terminate();
    std::printf("controller: 53 parameters (twelve of the instrument, 34 of the modulation, "
                "wheel, aftertouch, five meters), value texts, strict typed values (\"+-5\" "
                "refused), step rules shared with engine and modulation, MIDI map, states\n");
}

// --- Window geometry ----------------------------------------------------------

// Tune on both sides of every half semitone: the semitone the controller
// shows is the one the engine plays, as automation and from a loaded state;
// with FREE on the engine gets the value itself (TC-R07).
void TestTuneRounding() {
    IPtr<Controller> controller = owned(new Controller());
    CHECK(controller->initialize(nullptr) == kResultOk);
    PluginHost host({48000.0, 2048, false, kRealtime});
    Processor& processor = *host.processor;
    std::vector<double> values = {0.51041666249999995, 0.48958332916666669}; // Codex' cases
    for(int semitone = -24; semitone < 24; ++semitone) {
        const double edge = TuneNormalized(semitone + 0.5);
        const auto as_float = static_cast<float>(edge);
        for(const double at : {edge, static_cast<double>(as_float),
                               static_cast<double>(std::nextafter(as_float, 0.0f)),
                               static_cast<double>(std::nextafter(as_float, 1.0f))}) {
            for(const double v : {at, std::nextafter(at, 0.0), std::nextafter(at, 1.0), at - 1e-9,
                                  at + 1e-9})
                values.push_back(v);
        }
    }
    std::vector<double> state;
    for(const int index : kSavedIndex)
        state.push_back(kDefaults[index]);
    int mismatches = 0;
    for(const double v : values) {
        const int shown = std::stoi(Text(*controller, kParamTune, v));
        const auto expected = static_cast<float>(TuneNormalized(shown));
        CHECK(shown == TuneStep(v));
        // Loaded with FREE on, then off: the engine starts from the value.
        state[0] = v;
        state[kSavedTuneFree] = 1.0;
        CHECK(LoadState(processor, MakeState(kStateVersion, state)) == kResultOk);
        host.Run(12);
        CHECK(processor.Engine().ControlValue(Control::Tune) == static_cast<float>(v));
        state[kSavedTuneFree] = 0.0;
        CHECK(LoadState(processor, MakeState(kStateVersion, state)) == kResultOk);
        host.Run(12);
        mismatches += processor.Engine().ControlValue(Control::Tune) != expected;
        // As automation, from the semitone below the edge's.
        host.AddScore({Param(host.position, kParamTune, TuneNormalized(shown - 1))});
        host.Run(4800);
        host.AddScore({Param(host.position, kParamTune, v)});
        host.Run(4800);
        mismatches += processor.Engine().ControlValue(Control::Tune) != expected;
    }
    CHECK(mismatches == 0);
    CHECK(host.allocations == 0);
    std::printf("tune rounding: %zu values at the 48 half-semitone edges; display, automation "
                "and loaded state agree on the semitone\n",
                values.size());
}

void TestViewLayout() {
    constexpr double width = 620.0, height = 68.0;
    int white = 0, black = 0;
    for(int note = kKeyboardLowNote; note <= kKeyboardHighNote; ++note) {
        const KeyRect key = KeyRectFor(note, width, height);
        // 620 / 15 is no whole number: allow for the rounding of the last key's edge.
        CHECK(key.left >= 0.0 && key.right <= width + 1e-9 && key.bottom <= height);
        const double centre = (key.left + key.right) / 2.0;
        if(IsBlackKey(note)) {
            ++black;
            CHECK(NoteAt(centre, height * 0.3, width, height) == note);
            const double boundary = (WhiteKeyIndex(note) + 1) * width / kKeyboardWhiteKeys;
            CHECK(NoteAt(boundary - 1.0, height * 0.9, width, height) == note - 1);
            CHECK(NoteAt(boundary + 1.0, height * 0.9, width, height) == note + 1);
        } else {
            ++white;
            CHECK(NoteAt(centre, height * 0.9, width, height) == note);
        }
    }
    CHECK(white == kKeyboardWhiteKeys && black == 10);
    CHECK(kKeyboardLowNote == 60 && kKeyboardHighNote == 84 && kKeyboardVelocity == 100);
    for(const auto& [x, y] : {std::pair{-1.0, 10.0}, {width, 10.0}, {10.0, height}, {10.0, -1.0}})
        CHECK(NoteAt(x, y, width, height) == -1);

    // The model selector: six cells, each found at its centre, gaps between.
    constexpr double selector_width = 620.0, selector_height = 56.0;
    for(int model = 0; model < kModelCount; ++model) {
        const KeyRect cell = ModelRectFor(model, selector_width, selector_height);
        CHECK(cell.left >= 0.0 && cell.right <= selector_width + 1e-9);
        CHECK(cell.top >= 0.0 && cell.bottom <= selector_height + 1e-9);
        CHECK(ModelAt((cell.left + cell.right) / 2, (cell.top + cell.bottom) / 2, selector_width,
                      selector_height)
              == model);
        CHECK(ModelAt(cell.left + 0.5, cell.top + 0.5, selector_width, selector_height) == model);
    }
    const KeyRect first = ModelRectFor(0, selector_width, selector_height);
    CHECK(ModelAt(first.right + kModelGap / 2, 5.0, selector_width, selector_height) == -1);
    CHECK(ModelAt(5.0, first.bottom + kModelGap / 2, selector_width, selector_height) == -1);
    CHECK(ModelAt(-1.0, 5.0, selector_width, selector_height) == -1);
    std::printf("layout: 25 keys C4..C6 and six model cells, each where it is drawn\n");
}

void TestEditorResize() {
    using Clock = DragConstraint::Clock;
    const auto same = [](EditorSize a, EditorSize b) {
        return a.width == b.width && a.height == b.height;
    };
    Clock::time_point now{};
    const auto request = [&](DragConstraint& drag, EditorSize asked, EditorSize current,
                             double scale, bool keyboard) {
        now += std::chrono::milliseconds(10);
        return drag.Apply(asked, current, scale, keyboard, now);
    };
    const EditorSize base = EditorSizeFor(1.0, false);
    const EditorSize with_keys = EditorSizeFor(1.0, true);
    CHECK(same(base, {660, 250}) && same(with_keys, {660, 336}));
    {
        DragConstraint drag; // an edge stays under the mouse, the other side follows
        CHECK(same(request(drag, {990, 250}, base, 1.0, false), {990, 375}));
        CHECK(same(request(drag, {660, 500}, base, 1.0, false), {1320, 500}));
    }
    // Limits: 50 % and 200 %, also on a scaled display.
    const EditorSize scaled = EditorSizeFor(1.5, false);
    for(const auto& [asked, current, scale, expected] :
        {std::tuple{EditorSize{10, 10}, base, 1.0, EditorSize{330, 125}},
         std::tuple{EditorSize{9000, 250}, base, 1.0, EditorSize{1320, 500}},
         std::tuple{EditorSize{10, 10}, scaled, 1.5, EditorSize{495, 188}},
         std::tuple{EditorSize{9000, 375}, scaled, 1.5, EditorSize{1980, 750}}}) {
        DragConstraint drag;
        CHECK(same(request(drag, asked, current, scale, false), expected));
    }
    // Every granted size has the layout's aspect ratio within a pixel.
    for(const bool keyboard : {false, true})
        for(const bool corner : {false, true})
            for(int width = 200; width <= 1500; width += 7)
                for(int height = 80; height <= 800; height += 31) {
                    const EditorSize size = ConstrainEditorSize(
                        {width, height}, EditorSizeFor(1.0, keyboard), 1.0, keyboard, corner);
                    CHECK(std::abs(size.height
                                   - size.width * EditorBaseHeight(keyboard) / kEditorWidth)
                          < 1.0);
                    CHECK(size.width >= 330 && size.width <= 1320);
                }
    // A corner drag grows steadily, also when the mouse meets the old height.
    for(const bool keyboard : {false, true}) {
        const EditorSize anchor = EditorSizeFor(1.0, keyboard);
        DragConstraint drag;
        EditorSize current = anchor;
        for(int step = 1; step <= 60; ++step) {
            const EditorSize mouse = {anchor.width + 7 * step, anchor.height + 2 * step};
            const EditorSize next = request(drag, mouse, current, 1.0, keyboard);
            CHECK(next.width >= current.width && next.height >= current.height);
            CHECK(next.width - current.width <= 8);
            current = next;
        }
    }
    // A window size leads back to the zoom it was made for.
    for(const bool keyboard : {false, true})
        for(const double scale : {1.0, 1.25, 1.5, 2.0})
            for(const double zoom : {0.5, 0.75, 1.0, 1.3, 2.0}) {
                const EditorSize size = EditorSizeFor(scale * zoom, keyboard);
                CHECK(std::fabs(EditorZoomForSize(size.width, size.height, scale, keyboard) - zoom)
                      < 0.005);
            }
    CHECK(ClampEditorZoom(std::nan("")) == kMinEditorZoom);
    std::printf("editor resize: aspect ratio kept, zoom 50..200 %%\n");
}

// --- The editor in a window, with a host stand-in ------------------------------

// Answers the window's size requests. Accepting, it does what a host does:
// resizes its window, then calls the view's onSize().
class FakeFrame : public IPlugFrame {
  public:
    tresult PLUGIN_API resizeView(IPlugView* view, ViewRect* size) override {
        ++requests;
        view->getSize(&size_at_request);
        if(auto* editor = dynamic_cast<Editor*>(view)) {
            const VSTGUI::CRect frame = editor->getFrame()->getViewSize();
            frame_at_request = {static_cast<int>(frame.getWidth()),
                                static_cast<int>(frame.getHeight())};
        }
        if(!accept)
            return kResultFalse;
        view->onSize(size);
        return kResultTrue;
    }
    tresult PLUGIN_API queryInterface(const TUID, void** obj) override {
        *obj = nullptr;
        return kNoInterface;
    }
    uint32 PLUGIN_API addRef() override { return 1; }
    uint32 PLUGIN_API release() override { return 1; }

    bool accept = true;
    int requests = 0;
    ViewRect size_at_request{};
    EditorSize frame_at_request{};
};

// Records what the controller tells the host.
class FakeHandler : public IComponentHandler, public IComponentHandler2 {
  public:
    struct Edit {
        char kind; // 'b'egin, 'p'erform, 'e'nd
        ParamID id;
        ParamValue value;
    };
    tresult PLUGIN_API beginEdit(ParamID id) override {
        edits.push_back({'b', id, 0.0});
        return kResultOk;
    }
    tresult PLUGIN_API performEdit(ParamID id, ParamValue value) override {
        edits.push_back({'p', id, value});
        return kResultOk;
    }
    tresult PLUGIN_API endEdit(ParamID id) override {
        edits.push_back({'e', id, 0.0});
        return kResultOk;
    }
    tresult PLUGIN_API restartComponent(int32) override {
        ++restarts;
        return kResultOk;
    }
    tresult PLUGIN_API setDirty(TBool state) override {
        dirty += state ? 1 : 0;
        return kResultOk;
    }
    tresult PLUGIN_API requestOpenEditor(FIDString) override { return kResultFalse; }
    tresult PLUGIN_API startGroupEdit() override { return kResultOk; }
    tresult PLUGIN_API finishGroupEdit() override { return kResultOk; }
    tresult PLUGIN_API queryInterface(const TUID iid, void** obj) override {
        if(FUnknownPrivate::iidEqual(iid, IComponentHandler::iid)
           || FUnknownPrivate::iidEqual(iid, FUnknown::iid)) {
            *obj = static_cast<IComponentHandler*>(this);
            return kResultOk;
        }
        if(FUnknownPrivate::iidEqual(iid, IComponentHandler2::iid)) {
            *obj = static_cast<IComponentHandler2*>(this);
            return kResultOk;
        }
        *obj = nullptr;
        return kNoInterface;
    }
    uint32 PLUGIN_API addRef() override { return 1; }
    uint32 PLUGIN_API release() override { return 1; }

    std::vector<Edit> edits;
    int restarts = 0, dirty = 0;
};

void PumpMessages() {
    MSG message;
    while(PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
}

int ChildWindows(HWND parent) {
    int count = 0;
    for(HWND child = GetWindow(parent, GW_CHILD); child; child = GetWindow(child, GW_HWNDNEXT))
        ++count;
    return count;
}

void TestEditorInWindow() {
    using VSTGUI::CRect;
    const auto make_parent = [] {
        HWND window = CreateWindowExW(0, L"STATIC", L"", WS_POPUP, 0, 0, 2400, 1400, nullptr,
                                      nullptr, GetModuleHandleW(nullptr), nullptr);
        CHECK(window != nullptr);
        return window;
    };
    HWND parent = make_parent(), second_parent = make_parent();

    // Both halves, connected as a host connects them.
    IPtr<HostApplication> application = owned(new HostApplication());
    IPtr<Processor> processor = owned(new Processor());
    IPtr<Controller> controller = owned(new Controller());
    CHECK(processor->initialize(application) == kResultOk);
    CHECK(controller->initialize(application) == kResultOk);
    CHECK(processor->connect(controller) == kResultOk);
    CHECK(controller->connect(processor) == kResultOk);
    FakeHandler handler;
    CHECK(controller->setComponentHandler(&handler) == kResultOk);

    const auto same = [](EditorSize a, EditorSize b) {
        return a.width == b.width && a.height == b.height;
    };
    const auto view_size = [](IPlugView* view) {
        ViewRect size{};
        CHECK(view->getSize(&size) == kResultOk);
        return EditorSize{size.getWidth(), size.getHeight()};
    };
    const auto frame_size = [](Editor* editor) {
        const CRect size = editor->getFrame()->getViewSize();
        return EditorSize{static_cast<int>(size.getWidth()), static_cast<int>(size.getHeight())};
    };
    const auto as_editor = [](IPlugView* view) {
        auto* editor = dynamic_cast<Editor*>(view);
        CHECK(editor != nullptr);
        return editor;
    };
    const auto open_view = [&](FakeFrame& frame, HWND window) {
        IPtr<IPlugView> view = owned(controller->createView(ViewType::kEditor));
        CHECK(view != nullptr);
        CHECK(view->isPlatformTypeSupported(kPlatformTypeHWND) == kResultTrue);
        CHECK(view->setFrame(&frame) == kResultOk);
        CHECK(view->attached(window, kPlatformTypeHWND) == kResultOk);
        return view;
    };
    CHECK(controller->createView("something else") == nullptr);

    // Automation while no window is open reaches the controller only.
    CHECK(controller->setParamNormalized(kParamDamping, 0.9) == kResultOk);
    CHECK(controller->setParamNormalized(kParamModel, ModelNormalized(4)) == kResultOk);
    CHECK(controller->OpenEditorCount() == 0);

    // Opening: the window shows what the parameters are.
    FakeFrame host;
    IPtr<IPlugView> view = open_view(host, parent);
    Editor* editor = as_editor(view);
    CHECK(controller->OpenEditorCount() == 1);
    CHECK(ChildWindows(parent) == 1);
    CHECK(editor->KeyboardVisible());
    CHECK(same(view_size(view), {660, 336}) && same(frame_size(editor), {660, 336}));
    CHECK(editor->ShownModel() == 4 && editor->ShownKnobValue(kParamDamping) == 0.9f);
    CHECK(editor->ShownKnobValue(kParamVolume) == 1.0f);
    CHECK(view->canResize() == kResultTrue);

    // Automation while it is open moves knob and selector.
    CHECK(controller->setParamNormalized(kParamDamping, 0.25) == kResultOk);
    CHECK(controller->setParamNormalized(kParamModel, 0.17) == kResultOk); // step 1
    CHECK(editor->ShownKnobValue(kParamDamping) == 0.25f && editor->ShownModel() == 1);
    CHECK(handler.edits.empty()); // none of this was an edit by the user

    // A click on the selector is one: begin, perform, end.
    editor->ChooseModel(5);
    CHECK(handler.edits.size() == 3 && handler.edits[0].kind == 'b'
          && handler.edits[1].kind == 'p' && handler.edits[2].kind == 'e');
    CHECK(handler.edits[1].id == kParamModel && handler.edits[1].value == 1.0);
    CHECK(controller->getParamNormalized(kParamModel) == 1.0 && editor->ShownModel() == 5);
    editor->ChooseModel(99);
    CHECK(handler.edits.size() == 3);
    handler.edits.clear();

    // The number of voices and the tuning lock follow their parameters, and a
    // click on either is an edit like the one above. The lock shows the
    // opposite of Tune Free: closed while Tune moves in semitones.
    CHECK(controller->setParamNormalized(kParamPolyphony, 0.0) == kResultOk);
    CHECK(controller->setParamNormalized(kParamTuneFree, 0.0) == kResultOk);
    CHECK(editor->ShownPolyphony() == 0 && editor->ShownTuneLock() == 1);
    CHECK(controller->setParamNormalized(kParamPolyphony, 1.0) == kResultOk);
    CHECK(controller->setParamNormalized(kParamTuneFree, 1.0) == kResultOk);
    CHECK(editor->ShownPolyphony() == 2 && editor->ShownTuneLock() == 0);
    CHECK(handler.edits.empty());
    editor->ChoosePolyphony(1);
    CHECK(handler.edits.size() == 3 && handler.edits[0].kind == 'b'
          && handler.edits[1].kind == 'p' && handler.edits[2].kind == 'e');
    CHECK(handler.edits[1].id == kParamPolyphony && handler.edits[1].value == 0.5);
    CHECK(controller->getParamNormalized(kParamPolyphony) == 0.5 && editor->ShownPolyphony() == 1);
    editor->ChoosePolyphony(3);
    editor->ChoosePolyphony(-1);
    CHECK(handler.edits.size() == 3);
    handler.edits.clear();
    editor->SetTuneFree(false);
    CHECK(handler.edits.size() == 3 && handler.edits[1].id == kParamTuneFree
          && handler.edits[1].value == 0.0);
    CHECK(editor->ShownTuneLock() == 1);
    handler.edits.clear();
    CHECK(controller->setParamNormalized(kParamPolyphony, 0.0) == kResultOk);

    // A knob, moved the way VSTGUI moves it: the host hears begin, perform
    // and end exactly once each (review finding TC-R02), also for nested
    // edits such as a wheel turn during a drag.
    const auto kinds = [&] {
        std::string text;
        for(const auto& edit : handler.edits)
            text += edit.kind;
        return text;
    };
    VSTGUI::CKnob* knob = editor->KnobOf(kParamBrightness);
    CHECK(knob != nullptr && editor->KnobOf(kParamModel) == nullptr);
    knob->beginEdit();
    knob->setValue(0.3f);
    knob->valueChanged();
    knob->endEdit();
    CHECK(kinds() == "bpe");
    for(const auto& edit : handler.edits)
        CHECK(edit.id == kParamBrightness);
    CHECK(handler.edits[1].value == static_cast<double>(0.3f));
    CHECK(controller->getParamNormalized(kParamBrightness) == static_cast<double>(0.3f));
    handler.edits.clear();
    knob->beginEdit();
    knob->beginEdit();
    knob->setValue(0.4f);
    knob->valueChanged();
    knob->endEdit();
    knob->endEdit();
    CHECK(kinds() == "bpe");
    handler.edits.clear();

    // The modulation inputs: a ring at each of the five knobs, at the rate of
    // each LFO and two in the mixer. Picking a source and setting a depth are
    // edits like the others; automation shows without one.
    {
        using VSTGUI::CPoint;
        for(int ring = 0; ring < Editor::kRingCount; ++ring)
            CHECK(editor->RingView(ring) != nullptr && editor->ShownModSource(ring) == 0
                  && editor->ShownModDepth(ring) == 0.0);
        CHECK(editor->RingView(-1) == nullptr && editor->RingView(Editor::kRingCount) == nullptr);
        // The mixer cannot listen to itself; every other input can.
        CHECK(editor->RingView(Editor::kRingMixA)->Offered().size() == kModSourceCount - 1
              && editor->RingView(Editor::kRingMixB)->Offered().size() == kModSourceCount - 1
              && editor->RingView(kModTargetTune)->Offered().size() == kModSourceCount);
        ModKnob* brightness = editor->TargetKnob(kModTargetBrightness);
        CHECK(brightness != nullptr && brightness == editor->KnobOf(kParamBrightness));
        CHECK(editor->TargetKnob(kModTargetCount) == nullptr && !brightness->ModShown());
        const ParamID source = ModSourceParam(kModTargetBrightness);
        const ParamID depth = ModDepthParam(kModTargetBrightness);
        editor->ChooseModSource(kModTargetBrightness, static_cast<int>(ModSource::Lfo1));
        CHECK(kinds() == "bpe" && handler.edits[1].id == source
              && handler.edits[1].value == SourceValue(ModSource::Lfo1));
        CHECK(editor->ShownModSource(kModTargetBrightness) == 1 && !brightness->ModShown());
        handler.edits.clear();
        editor->SetModDepth(kModTargetBrightness, 0.4);
        CHECK(kinds() == "bpe" && handler.edits[1].id == depth
              && handler.edits[1].value == ModDepthNormalized(0.4));
        CHECK(std::fabs(editor->ShownModDepth(kModTargetBrightness) - 0.4) < 1e-12);
        // An LFO swings both ways: the arc on the knob reaches 40 % of its
        // travel to either side.
        CHECK(brightness->ModShown() && std::fabs(brightness->ModLow() + 0.4) < 1e-12
              && std::fabs(brightness->ModHigh() - 0.4) < 1e-12);
        editor->ChooseModSource(kModTargetBrightness, kModSourceCount);
        editor->ChooseModSource(Editor::kRingCount, 1);
        editor->SetModDepth(-1, 0.5);
        CHECK(kinds() == "bpe");
        handler.edits.clear();
        // The wheel pushes one way only, the way of the depth.
        CHECK(controller->setParamNormalized(source, SourceValue(ModSource::Wheel)) == kResultOk);
        CHECK(editor->ShownModSource(kModTargetBrightness) == static_cast<int>(ModSource::Wheel));
        CHECK(brightness->ModLow() == 0.0 && std::fabs(brightness->ModHigh() - 0.4) < 1e-12);
        CHECK(controller->setParamNormalized(depth, ModDepthNormalized(-0.25)) == kResultOk);
        CHECK(std::fabs(brightness->ModLow() + 0.25) < 1e-12 && brightness->ModHigh() == 0.0);
        // Tune: twelve of its 48 semitones at 100 %.
        CHECK(controller->setParamNormalized(ModSourceParam(kModTargetTune),
                                             SourceValue(ModSource::Wheel))
              == kResultOk);
        CHECK(controller->setParamNormalized(ModDepthParam(kModTargetTune), 1.0) == kResultOk);
        CHECK(std::fabs(editor->TargetKnob(kModTargetTune)->ModHigh() - 0.25) < 1e-12);
        CHECK(controller->setParamNormalized(ModSourceParam(kModTargetTune), 0.0) == kResultOk);
        CHECK(!editor->TargetKnob(kModTargetTune)->ModShown());
        // What the processor reports is the dot on the arc.
        CHECK(brightness->ModValue() == -1.0);
        CHECK(controller->setParamNormalized(MeterParam(kModTargetBrightness), 0.62) == kResultOk);
        CHECK(brightness->ModValue() == 0.62);
        CHECK(handler.edits.empty());
        // The ring moved the way the mouse moves it. One notch of the wheel
        // is 1 %; a drag of 50 pixels upwards is 50 %; Ctrl and a click is none.
        ModRing* ring = editor->RingView(kModTargetBrightness);
        VSTGUI::MouseWheelEvent wheel;
        wheel.deltaY = 1.0;
        ring->onMouseWheelEvent(wheel);
        CHECK(kinds() == "bpe" && handler.edits[1].id == depth);
        CHECK(std::fabs(ModDepth(handler.edits[1].value) + 0.24) < 1e-12 && wheel.consumed);
        handler.edits.clear();
        VSTGUI::MouseDownEvent down(CPoint(5, 100), VSTGUI::MouseButton::Left);
        ring->onMouseDownEvent(down);
        VSTGUI::MouseMoveEvent small(CPoint(6, 99), VSTGUI::MouseButton::Left);
        ring->onMouseMoveEvent(small);
        CHECK(handler.edits.empty()); // within a click's slack: no drag yet
        VSTGUI::MouseMoveEvent move(CPoint(5, 50), VSTGUI::MouseButton::Left);
        ring->onMouseMoveEvent(move);
        ring->onMouseMoveEvent(move); // the same place again: no second value
        VSTGUI::MouseUpEvent up(CPoint(5, 50), VSTGUI::MouseButton::Left);
        ring->onMouseUpEvent(up);
        CHECK(kinds() == "bpe" && std::fabs(ModDepth(handler.edits[1].value) - 0.26) < 1e-12);
        CHECK(std::fabs(ring->Depth() - 0.26) < 1e-12);
        handler.edits.clear();
        VSTGUI::MouseDownEvent reset(CPoint(5, 100), VSTGUI::MouseButton::Left);
        reset.modifiers.add(VSTGUI::ModifierKey::Control);
        ring->onMouseDownEvent(reset);
        CHECK(kinds() == "bpe" && handler.edits[1].value == 0.5 && ring->Depth() == 0.0);
        CHECK(!brightness->ModShown()); // a source without a depth moves nothing
        ring->onMouseDownEvent(reset); // none already: nothing to tell
        CHECK(kinds() == "bpe");
        handler.edits.clear();
        CHECK(controller->setParamNormalized(source, 0.0) == kResultOk);

        // The pages: the engine's knobs or the modulation's sources.
        CHECK(editor->Page() == kEditorPageEngine && editor->PageShown(kEditorPageEngine)
              && !editor->PageShown(kEditorPageModulation));
        editor->SetPage(kEditorPageModulation);
        CHECK(editor->PageShown(kEditorPageModulation) && !editor->PageShown(kEditorPageEngine));
        CHECK(controller->WindowSettings().page == kEditorPageModulation);
        editor->SetPage(7);
        CHECK(editor->Page() == kEditorPageModulation);
        // The page is no musical parameter either.
        CHECK(handler.edits.empty());
        // A switch of the page, and a rate that becomes a note value with it.
        const ParamID rate = ModParam(kModLfo1Rate), sync = ModParam(kModLfo1Sync);
        VSTGUI::CKnob* rate_knob = editor->KnobOf(rate);
        CHECK(rate_knob != nullptr && editor->KnobOf(sync) == nullptr);
        CHECK(editor->ShownKnobValue(rate) == static_cast<float>(kModDefaultRate1));
        editor->SetModSwitch(sync, true);
        CHECK(kinds() == "bpe" && handler.edits[1].id == sync && handler.edits[1].value == 1.0);
        editor->SetModSwitch(rate, true); // no switch
        CHECK(kinds() == "bpe");
        handler.edits.clear();
        rate_knob->beginEdit();
        rate_knob->setValue(0.31f);
        rate_knob->valueChanged();
        rate_knob->endEdit();
        const double division = ModDivisionNormalized(ModDivisionIndex(0.31f));
        CHECK(kinds() == "bpe" && handler.edits[1].value == division);
        CHECK(editor->ShownKnobValue(rate) == static_cast<float>(division));
        handler.edits.clear();
        // A list of the page lands on its steps.
        VSTGUI::CKnob* shape = editor->KnobOf(ModParam(kModLfo2Shape));
        CHECK(shape != nullptr);
        shape->beginEdit();
        shape->setValue(0.6f);
        shape->valueChanged();
        shape->endEdit();
        CHECK(kinds() == "bpe" && handler.edits[1].value == ModStepNormalized(2, 3));
        handler.edits.clear();
        // The mixer's inputs and its mode.
        editor->ChooseModSource(Editor::kRingMixA, static_cast<int>(ModSource::Lfo2));
        editor->SetModSwitch(ModParam(kModMixMode), true);
        CHECK(kinds() == "bpebpe" && handler.edits[1].id == ModParam(kModMixASource)
              && handler.edits[4].id == ModParam(kModMixMode));
        CHECK(editor->ShownModSource(Editor::kRingMixA) == static_cast<int>(ModSource::Lfo2));
        handler.edits.clear();
        editor->SetPage(kEditorPageEngine);
        CHECK(editor->PageShown(kEditorPageEngine) && !editor->PageShown(kEditorPageModulation));
        CHECK(controller->WindowSettings().page == kEditorPageEngine && handler.edits.empty());
        // While synchronised a rate moves one note value per step of the
        // wheel (TC-R19). `sync` is on here.
        CHECK(editor->KnobOf(rate)->getWheelInc() == 1.0f / static_cast<float>(kModDivisionCount));
        CHECK(controller->setParamNormalized(sync, 0.0) == kResultOk);
        CHECK(editor->KnobOf(rate)->getWheelInc() == 0.01f);
        // A page that goes, by the button or by a loaded project, ends the
        // edits that are open on it (TC-R22).
        for(const bool by_project : {false, true}) {
            handler.edits.clear();
            editor->KnobOf(kParamDamping)->beginEdit();
            if(by_project) {
                EditorSettings other = editor->Settings();
                other.page = kEditorPageModulation;
                editor->ApplySettings(other);
            } else {
                editor->SetPage(kEditorPageModulation);
            }
            CHECK(handler.edits.size() == 2 && handler.edits[0].kind == 'b'
                  && handler.edits[1].kind == 'e' && handler.edits[1].id == kParamDamping);
            editor->SetPage(kEditorPageEngine);
        }
        handler.edits.clear();
        const ParamID back[] = {sync, ModParam(kModMixMode), ModParam(kModMixASource),
                                ModParam(kModLfo2Shape)};
        for(const ParamID id : back)
            CHECK(controller->setParamNormalized(id, 0.0) == kResultOk);
        CHECK(controller->setParamNormalized(rate, kModDefaultRate1) == kResultOk);
    }

    // KEYS off, host agrees: the window changes only once the host has agreed.
    int requests = host.requests;
    editor->SetKeyboardVisible(false);
    CHECK(host.requests == requests + 1);
    CHECK(host.size_at_request.getHeight() == 336 && host.frame_at_request.height == 336);
    CHECK(!editor->KeyboardVisible());
    CHECK(same(view_size(view), {660, 250}) && same(frame_size(editor), {660, 250}));
    // The keyboard switch is no musical parameter: the host hears of no edit.
    CHECK(handler.edits.empty());
    CHECK(!controller->WindowSettings().keyboard);

    // KEYS on, host refuses: nothing changes, nothing is cut off.
    host.accept = false;
    requests = host.requests;
    editor->SetKeyboardVisible(true);
    CHECK(host.requests == requests + 1 && host.frame_at_request.height == 250);
    CHECK(!editor->KeyboardVisible() && !controller->WindowSettings().keyboard);
    CHECK(same(view_size(view), {660, 250}) && same(frame_size(editor), {660, 250}));

    // The same at the smallest zoom.
    host.accept = true;
    editor->ApplySettings({kMinEditorZoom, false});
    CHECK(same(view_size(view), {330, 125}) && same(frame_size(editor), {330, 125}));
    host.accept = false;
    editor->SetKeyboardVisible(true);
    CHECK(!editor->KeyboardVisible() && same(frame_size(editor), {330, 125}));

    // A loaded project brings the keyboard, the host keeps the window: the
    // content shrinks below 50 % to fit; the saved zoom stays as it was.
    editor->ApplySettings({kMinEditorZoom, true});
    CHECK(editor->KeyboardVisible() && same(frame_size(editor), {330, 125}));
    const double display = editor->getFrame()->getTransform().m11;
    CHECK(EditorBaseHeight(true) * display <= 125.0 + 1e-9 && kEditorWidth * display <= 330.0 + 1e-9);
    CHECK(editor->Settings().zoom == kMinEditorZoom);
    // A host that forces a tiny window: still nothing cut off.
    ViewRect tiny(0, 0, 100, 40);
    CHECK(view->onSize(&tiny) == kResultOk);
    const double squeezed = editor->getFrame()->getTransform().m11;
    CHECK(EditorBaseHeight(true) * squeezed <= 40.0 + 1e-9 && kEditorWidth * squeezed <= 100.0 + 1e-9);
    ViewRect nothing(0, 0, 0, 0);
    CHECK(view->onSize(&nothing) != kResultOk && view->onSize(nullptr) != kResultOk);

    // Display scale after opening, and a user drag, host agreeing.
    host.accept = true;
    editor->ApplySettings({1.0, true});
    CHECK(same(view_size(view), {660, 336}));
    CHECK(editor->setContentScaleFactor(1.5f) == kResultOk);
    CHECK(same(view_size(view), {990, 504}) && same(frame_size(editor), {990, 504}));
    CHECK(editor->setContentScaleFactor(0.0f) != kResultOk
          && editor->setContentScaleFactor(std::numeric_limits<float>::quiet_NaN()) != kResultOk);
    ViewRect constrained(0, 0, 5000, 504);
    CHECK(view->checkSizeConstraint(&constrained) == kResultTrue);
    CHECK(constrained.getWidth() == 1980 && constrained.getHeight() == 1008); // 200 % of 1.5
    ViewRect dragged(0, 0, 1320, 672);
    CHECK(view->onSize(&dragged) == kResultOk);
    CHECK(std::fabs(editor->Settings().zoom - 1320.0 / 990.0) < 1e-9);
    CHECK(std::fabs(controller->WindowSettings().zoom - 1320.0 / 990.0) < 1e-9);

    // A second view at the same time, in another window: both follow.
    FakeFrame second_host;
    IPtr<IPlugView> second = open_view(second_host, second_parent);
    Editor* second_editor = as_editor(second);
    CHECK(controller->OpenEditorCount() == 2 && ChildWindows(second_parent) == 1);
    CHECK(second_editor->ShownModel() == 5);
    CHECK(controller->setParamNormalized(kParamTune, 0.3) == kResultOk);
    CHECK(controller->setParamNormalized(kParamModel, ModelNormalized(2)) == kResultOk);
    CHECK(editor->ShownKnobValue(kParamTune) == 0.3f && second_editor->ShownKnobValue(kParamTune) == 0.3f);
    CHECK(editor->ShownModel() == 2 && second_editor->ShownModel() == 2);
    // A screen key reaches the processor through the host's messages.
    CHECK(controller->PlayNote(64));
    {
        ProcessSetup setup{kRealtime, kSample32, 64, 48000.0};
        CHECK(processor->setupProcessing(setup) == kResultOk);
        CHECK(processor->setActive(true) == kResultOk);
        CHECK(controller->PlayNote(64));
        HostProcessData data;
        CHECK(data.prepare(*processor.get(), 64, kSample32));
        data.numSamples = 64;
        CHECK(processor->process(data) == kResultOk);
        CHECK(processor->Engine().TriggerCount() == 1); // the one struck while active
        CHECK(controller->ReleaseNote(64)); // letting go travels the same way
        CHECK(processor->setActive(false) == kResultOk);
    }

    // A knob still held when its window is closed: the host hears the end of
    // that edit, once (review finding TC-R04). Here with removed().
    editor->KnobOf(kParamDamping)->beginEdit();
    editor->KnobOf(kParamDamping)->beginEdit(); // and a wheel turn on top
    editor->KnobOf(kParamTune)->beginEdit();
    CHECK(handler.edits.size() == 2);
    CHECK(view->removed() == kResultOk);
    CHECK(handler.edits.size() == 4 && handler.edits[2].kind == 'e' && handler.edits[3].kind == 'e');
    // One end for each of the two knobs, in the order the window holds them.
    CHECK(handler.edits[2].id == kParamTune && handler.edits[3].id == kParamDamping);
    handler.edits.clear();
    // The first is closed properly, the second stays and still follows.
    CHECK(controller->OpenEditorCount() == 1 && ChildWindows(parent) == 0);
    view = nullptr;
    CHECK(controller->setParamNormalized(kParamTune, 0.6) == kResultOk);
    CHECK(second_editor->ShownKnobValue(kParamTune) == 0.6f);

    // Opened again, with the settings the first one had; and the display
    // scale told before the window exists.
    view = owned(controller->createView(ViewType::kEditor));
    editor = as_editor(view);
    CHECK(view->setFrame(&host) == kResultOk);
    CHECK(editor->setContentScaleFactor(2.0f) == kResultOk);
    const EditorSize expected = EditorSizeFor(2.0 * 1320.0 / 990.0, true);
    CHECK(same(view_size(view), expected)); // asked before opening
    CHECK(view->attached(parent, kPlatformTypeHWND) == kResultOk);
    CHECK(same(view_size(view), expected) && same(frame_size(editor), expected));
    CHECK(controller->OpenEditorCount() == 2);
    // The same view removed and attached once more.
    CHECK(view->removed() == kResultOk && controller->OpenEditorCount() == 1);
    CHECK(view->attached(parent, kPlatformTypeHWND) == kResultOk);
    CHECK(controller->OpenEditorCount() == 2 && ChildWindows(parent) == 1);
    CHECK(editor->ShownKnobValue(kParamTune) == 0.6f);

    // A host that drops a window without removed(): the controller forgets
    // it, its native window goes, and later changes do not reach it. A knob
    // held at that moment still ends its edit.
    editor->KnobOf(kParamVolume)->beginEdit();
    view = nullptr;
    CHECK(handler.edits.size() == 2 && handler.edits[0].kind == 'b' && handler.edits[1].kind == 'e');
    CHECK(handler.edits[1].id == kParamVolume);
    handler.edits.clear();
    CHECK(controller->OpenEditorCount() == 1 && ChildWindows(parent) == 0);
    CHECK(controller->setParamNormalized(kParamVolume, 0.3) == kResultOk);
    CHECK(second_editor->ShownKnobValue(kParamVolume) == 0.3f);
    // A loaded window state reaches the remaining window.
    {
        MemoryStream state;
        const int32 version = 1; // without a transposition: C3..C5
        const double zoom = 0.75;
        int8 keyboard = 0;
        int32 written = 0;
        state.write(const_cast<int32*>(&version), sizeof(version), &written);
        state.write(const_cast<double*>(&zoom), sizeof(zoom), &written);
        state.write(&keyboard, sizeof(keyboard), &written);
        int64 start = 0;
        state.seek(0, IBStream::kIBSeekSet, &start);
        CHECK(controller->setState(&state) == kResultOk);
        CHECK(!second_editor->KeyboardVisible() && second_editor->Settings().zoom == 0.75);
        CHECK(same(frame_size(second_editor), EditorSizeFor(0.75, false)));
    }
    second = nullptr; // dropped as well
    CHECK(controller->OpenEditorCount() == 0 && ChildWindows(second_parent) == 0);
    CHECK(controller->setParamNormalized(kParamVolume, 0.5) == kResultOk);
    PumpMessages(); // timers and messages of the closed windows find nobody
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    PumpMessages();
    CHECK(handler.edits.empty());
    // The window changes above asked the host to save the project, not more.
    CHECK(handler.dirty >= 1 && handler.restarts == 0);

    CHECK(controller->setComponentHandler(nullptr) == kResultOk);
    processor->disconnect(controller);
    controller->disconnect(processor);
    processor->terminate();
    controller->terminate();
    DestroyWindow(parent);
    DestroyWindow(second_parent);
    std::printf("editor in a window: shows automation, asks before resizing, refusals change "
                "nothing, two views, reopening, scale before and after opening, dropped "
                "windows forgotten\n");
}

} // namespace

int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0); // progress survives a crash
    moduleHandle = GetModuleHandleW(nullptr);
    CHECK(InitModule()); // what a plug-in's DLL entry does: sets up VSTGUI
    TestAgainstFirmware();
    TestBlockSizes();
    TestNoteHandling();
    TestSampleRates();
    TestInstances();
    TestParameterState();
    TestKeyboardQueue();
    TestKeyboardMidiOut();
    TestPauseAndFlush();
    TestActivationAndRateChange();
    TestState();
    TestPolyphony();
    TestModulationSound();
    TestModulationTargets();
    TestModulationPerformance();
    TestModulationReview();
    TestModulationReview2();
    TestController();
    TestTuneRounding();
    TestViewLayout();
    TestEditorResize();
    TestEditorInWindow();
    DeinitModule();
    std::printf("PASS\n");
    return 0;
}
