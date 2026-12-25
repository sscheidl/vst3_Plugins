#include "rack.h"
#include "identity.h"
#include "spsc_queue.h"
#include "state.h"

#include "pluginterfaces/vst/ivstevents.h"
#include "pluginterfaces/vst/ivstmessage.h"
#include "pluginterfaces/vst/ivstparameterchanges.h"
#include "pluginterfaces/vst/ivstprocesscontext.h"
#include "public.sdk/source/vst/vstaudioeffect.h"

#include <atomic>
#include <cstring>

namespace eurorack_pilot {
using namespace Steinberg;
using namespace Steinberg::Vst;

namespace {

class Processor final : public AudioEffect {
public:
    Processor() {
        setControllerClass(profile::controller);
    }

    tresult PLUGIN_API initialize(FUnknown* context) override {
        const auto result = AudioEffect::initialize(context);
        if(result != kResultOk)
            return result;
        addEventInput(STR16("MIDI In"), 16);
        addAudioOutput(STR16("Stereo Out"), SpeakerArr::kStereo);
        if(!rack_.Prepare() || !adapter_.Prepare(kRate))
            return kResultFalse;
        rack_.Reset(Defaults());
        return kResultOk;
    }

    tresult PLUGIN_API setBusArrangements(SpeakerArrangement*, int32 num_inputs,
                                         SpeakerArrangement* outputs, int32 num_outputs) override {
        return num_inputs == 0 && num_outputs == 1 && outputs && outputs[0] == SpeakerArr::kStereo
                   ? kResultTrue : kResultFalse;
    }

    tresult PLUGIN_API setupProcessing(ProcessSetup& setup) override {
        elements_synth::RateRatio ratio;
        if(!elements_synth::MakeRateRatio(setup.sampleRate, ratio))
            return kResultFalse;
        const auto result = AudioEffect::setupProcessing(setup);
        if(result != kResultOk)
            return result;
        if(!adapter_.Prepare(setup.sampleRate))
            return kResultFalse;
        latency_.store(static_cast<uint32>(adapter_.LatencySamples()));
        return kResultOk;
    }

    tresult PLUGIN_API canProcessSampleSize(int32 size) override {
        return size == kSample32 || size == kSample64 ? kResultTrue : kResultFalse;
    }
    uint32 PLUGIN_API getLatencySamples() override { return latency_.load(); }
    uint32 PLUGIN_API getTailSamples() override { return kInfiniteTail; }
    uint32 PLUGIN_API getProcessContextRequirements() override {
        return profile::generator ? static_cast<uint32>(IProcessContextRequirements::kNeedTempo) : 0u;
    }

    tresult PLUGIN_API setActive(TBool active) override {
        if(active) {
            Values loaded;
            state_.Take(loaded);
            Reset(state_.Current());
            events::EngineEvent ignored;
            while(screen_keys_.Pop(ignored)) {}
        }
        return AudioEffect::setActive(active);
    }

    tresult PLUGIN_API getState(IBStream* output) override {
        return WriteValues(output, state_.Current()) ? kResultOk : kResultFalse;
    }

    tresult PLUGIN_API setState(IBStream* input) override {
        Values values;
        if(!ReadValues(input, values))
            return kResultFalse;
        state_.Load(values);
        return kResultOk;
    }

    tresult PLUGIN_API notify(IMessage* message) override {
        if(!message || !message->getMessageID() || std::strcmp(message->getMessageID(), "PilotKey"))
            return AudioEffect::notify(message);
        const auto attributes = message->getAttributes();
        int64 pitch = 0, velocity = 0;
        if(!attributes || attributes->getInt("pitch", pitch) != kResultOk
           || attributes->getInt("velocity", velocity) != kResultOk
           || pitch < 0 || pitch > 127 || velocity < 0 || velocity > 127)
            return kInvalidArgument;
        // The monoscreen keyboard releases its last key before striking a
        // new one. Reserve a slot for its release even if audio is stopped.
        if(velocity > 0) {
            if(screen_key_ >= 0 || screen_keys_.SizeForProducer() >= 63)
                return kResultFalse;
            screen_key_ = static_cast<int>(pitch);
        } else {
            if(screen_key_ != pitch)
                return kResultOk;
            screen_key_ = -1;
        }
        return screen_keys_.Push(events::NoteEvent(events::kScreenChannel, static_cast<int>(pitch),
                                                   static_cast<int>(velocity)))
                   ? kResultOk : kResultFalse;
    }

    tresult PLUGIN_API process(ProcessData& data) override {
        Values loaded;
        if(state_.Take(loaded))
            Reset(loaded);

        const int32 last_sample = std::max<int32>(0, data.numSamples - 1);
        const bool rendering = data.numSamples > 0;
        if(rendering)
            FlushParameters();
        if(data.inputParameterChanges)
            ReadParameters(*data.inputParameterChanges, last_sample, rendering);
        if(data.numSamples <= 0)
            return kResultOk;
        if(profile::generator)
            ReadTempo(data.processContext);
        events::EngineEvent keyboard_note;
        while(screen_keys_.Pop(keyboard_note))
            adapter_.AddEvent(0, keyboard_note);
        if(data.inputEvents)
            ReadNotes(*data.inputEvents, last_sample);
        if(data.symbolicSampleSize == kSample64)
            Render<double>(data);
        else
            Render<float>(data);
        return kResultOk;
    }

private:
    void Reset(const Values& values) {
        adapter_.Reset();
        rack_.Reset(values);
        tempo_ = 120.0f;
        deferred_.fill(false);
    }

    void FlushParameters() {
        for(int index = 0; index <= events::kBend; ++index) {
            if(deferred_[index]) {
                adapter_.AddEvent(0, events::Parameter(index, deferred_values_[index]));
                deferred_[index] = false;
            }
        }
    }

    void ReadParameters(IParameterChanges& changes, int32 last_sample, bool rendering) {
        for(int32 i = 0; i < changes.getParameterCount(); ++i) {
            auto* queue = changes.getParameterData(i);
            if(!queue || queue->getParameterId() > events::kBend)
                continue;
            const auto index = static_cast<int>(queue->getParameterId());
            for(int32 point = 0; point < queue->getPointCount(); ++point) {
                int32 offset = 0;
                ParamValue value = 0;
                if(queue->getPoint(point, offset, value) != kResultOk || !std::isfinite(value))
                    continue;
                auto normalized = static_cast<float>(std::clamp(value, 0.0, 1.0));
                if(index == Generate)
                    normalized = normalized >= 0.5f ? 1.0f : 0.0f;
                if(index < Count)
                    state_.Automate(index, normalized);
                if(rendering) {
                    adapter_.AddEvent(std::clamp(offset, int32{0}, last_sample),
                                      events::Parameter(index, normalized));
                } else {
                    deferred_[index] = true;
                    deferred_values_[index] = normalized;
                }
            }
        }
    }

    void ReadTempo(const ProcessContext* context) {
        float tempo = 120.0f;
        if(context && (context->state & ProcessContext::kTempoValid)
           && std::isfinite(context->tempo) && context->tempo > 0)
            tempo = static_cast<float>(std::clamp(context->tempo, 20.0, 400.0));
        if(tempo != tempo_) {
            adapter_.AddEvent(0, events::Parameter(events::kTempo, tempo));
            tempo_ = tempo;
        }
    }

    void ReadNotes(IEventList& notes, int32 last_sample) {
        int32 previous = 0;
        for(int32 i = 0; i < notes.getEventCount(); ++i) {
            Event event{};
            if(notes.getEvent(i, event) != kResultOk || event.busIndex != 0)
                continue;
            const bool strike = event.type == Event::kNoteOnEvent;
            if(!strike && event.type != Event::kNoteOffEvent)
                continue;
            const int pitch = strike ? event.noteOn.pitch : event.noteOff.pitch;
            const int channel = strike ? event.noteOn.channel : event.noteOff.channel;
            if(pitch < 0 || pitch > 127 || channel < 0 || channel >= events::kScreenChannel)
                continue;
            int velocity = 0;
            if(strike && event.noteOn.velocity > 0 && std::isfinite(event.noteOn.velocity))
                velocity = std::max(1, static_cast<int>(std::lround(127.0f * std::min(1.0f, event.noteOn.velocity))));
            previous = std::clamp(event.sampleOffset, previous, last_sample);
            const auto id = strike ? event.noteOn.noteId : event.noteOff.noteId;
            adapter_.AddEvent(previous, events::NoteEvent(channel, pitch, velocity, id));
        }
    }

    template <class Sample>
    void Render(ProcessData& data) {
        AudioBusBuffers* bus = data.numOutputs > 0 && data.outputs ? &data.outputs[0] : nullptr;
        Sample** channels = nullptr;
        if(bus) {
            if constexpr(sizeof(Sample) == sizeof(float))
                channels = bus->channelBuffers32;
            else
                channels = bus->channelBuffers64;
        }
        uint64 silent = (bus && bus->numChannels == 2) ? 3 : 0;
        std::array<float, 256> left{}, right{};
        for(int32 offset = 0; offset < data.numSamples;) {
            const auto frames = std::min<int32>(static_cast<int32>(left.size()), data.numSamples - offset);
            adapter_.Process(left.data(), right.data(), frames);
            if(channels && bus->numChannels == 2) {
                for(int channel = 0; channel < 2; ++channel) {
                    if(!channels[channel])
                        continue;
                    const auto& input = channel == 0 ? left : right;
                    for(int32 i = 0; i < frames; ++i) {
                        const float value = std::isfinite(input[i]) ? std::clamp(input[i], -1.0f, 1.0f) : 0.0f;
                        channels[channel][offset + i] = static_cast<Sample>(value);
                        if(value != 0.0f)
                            silent &= ~(uint64{1} << channel);
                    }
                }
            }
            offset += frames;
        }
        if(bus)
            bus->silenceFlags = silent;
    }

    Rack rack_;
    elements_synth::StreamAdapter adapter_{rack_};
    ParameterState state_;
    std::atomic<uint32> latency_{0};
    float tempo_ = 120.0f;
    elements_synth::SpscQueue<events::EngineEvent, 64> screen_keys_;
    int screen_key_ = -1; // screen keyboard message producer only
    std::array<bool, events::kBend + 1> deferred_{};
    std::array<float, events::kBend + 1> deferred_values_{};
};

} // namespace

FUnknown* CreateProcessor(void*) { return static_cast<IAudioProcessor*>(new Processor); }

} // namespace eurorack_pilot
