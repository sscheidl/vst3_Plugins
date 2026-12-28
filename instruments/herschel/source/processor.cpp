#include "processor.h"

#include "plugin_ids.h"
#include "state_io.h"

#include "pluginterfaces/vst/ivstmessage.h"
#include "pluginterfaces/vst/ivstparameterchanges.h"

#include <algorithm>
#include <cstring>

namespace taureon::herschel {

using namespace Steinberg;
using namespace Steinberg::Vst;

Processor::Processor() {
    setControllerClass(kControllerUID);
}

tresult PLUGIN_API Processor::initialize(FUnknown* context) {
    const tresult result = AudioEffect::initialize(context);
    if(result != kResultOk)
        return result;
    // Optional: a host may send the synth's audio in here instead of using a Windows device.
    addAudioInput(STR16("Audio In"), SpeakerArr::kStereo, kAux, 0);
    addAudioOutput(STR16("Stereo Out"), SpeakerArr::kStereo);
    // Declared now so that later versions can pass notes on; this one ignores them.
    addEventInput(STR16("MIDI In"), 16);
    return kResultOk;
}

tresult PLUGIN_API Processor::terminate() {
    capture_.Stop();
    return AudioEffect::terminate();
}

tresult PLUGIN_API Processor::setBusArrangements(SpeakerArrangement* inputs, int32 numIns,
                                                 SpeakerArrangement* outputs, int32 numOuts) {
    if(numIns != 1 || numOuts != 1 || !inputs || !outputs || inputs[0] != SpeakerArr::kStereo
       || outputs[0] != SpeakerArr::kStereo)
        return kResultFalse;
    return kResultTrue;
}

tresult PLUGIN_API Processor::setActive(TBool state) {
    active_ = state != 0;
    if(active_)
        gain_ = LevelGain(level_.load());
    RestartCapture();
    return AudioEffect::setActive(state);
}

uint32 PLUGIN_API Processor::getLatencySamples() {
    if(source_.id.empty())
        return 0;
    return ReturnQueue::TargetFill(processSetup.sampleRate,
                                   static_cast<uint32>(std::max(processSetup.maxSamplesPerBlock, 0)));
}

void Processor::RestartCapture() {
    if(active_ && !source_.id.empty())
        capture_.Start(source_.id, static_cast<std::uint32_t>(source_.first_channel),
                       processSetup.sampleRate, getLatencySamples());
    else
        capture_.Stop();
}

tresult PLUGIN_API Processor::process(ProcessData& data) {
    if(data.inputParameterChanges) {
        const int32 count = data.inputParameterChanges->getParameterCount();
        for(int32 i = 0; i < count; ++i) {
            IParamValueQueue* queue = data.inputParameterChanges->getParameterData(i);
            int32 offset = 0;
            ParamValue value = 0.0;
            if(queue && queue->getParameterId() == kParamAudioLevel && queue->getPointCount() > 0
               && queue->getPoint(queue->getPointCount() - 1, offset, value) == kResultOk)
                level_.store(Clamp01(value));
        }
    }
    if(data.numSamples <= 0 || data.numOutputs < 1 || !data.outputs
       || data.symbolicSampleSize != kSample32)
        return kResultOk;
    AudioBusBuffers& output = data.outputs[0];
    if(output.numChannels < 2 || !output.channelBuffers32 || !output.channelBuffers32[0]
       || !output.channelBuffers32[1])
        return kResultOk;
    const AudioBusBuffers* input = data.numInputs > 0 && data.inputs ? &data.inputs[0] : nullptr;
    if(input
       && (input->numChannels < 2 || !input->channelBuffers32 || !input->channelBuffers32[0]
           || !input->channelBuffers32[1]))
        input = nullptr;

    const float target = LevelGain(level_.load());
    const float step = (target - gain_) / static_cast<float>(data.numSamples);
    float* left = output.channelBuffers32[0];
    float* right = output.channelBuffers32[1];
    const Sample32* in_left = input ? input->channelBuffers32[0] : nullptr;
    const Sample32* in_right = input ? input->channelBuffers32[1] : nullptr;
    // A recording in real time has no place in a bounce that runs faster than it.
    const bool live = data.processMode != kOffline;

    bool audible = false;
    // In pieces, because input and output may be the same memory.
    constexpr int32 kPiece = 256;
    float back_left[kPiece], back_right[kPiece];
    for(int32 start = 0; start < data.numSamples; start += kPiece) {
        const int32 count = std::min(kPiece, data.numSamples - start);
        if(!live || !queue_.Read(back_left, back_right, static_cast<std::uint32_t>(count))) {
            std::fill_n(back_left, count, 0.0f);
            std::fill_n(back_right, count, 0.0f);
        }
        for(int32 i = 0; i < count; ++i) {
            const int32 at = start + i;
            gain_ += step;
            const float l = gain_ * (back_left[i] + (in_left ? in_left[at] : 0.0f));
            const float r = gain_ * (back_right[i] + (in_right ? in_right[at] : 0.0f));
            left[at] = l;
            right[at] = r;
            audible = audible || l != 0.0f || r != 0.0f;
        }
    }
    gain_ = target;
    for(int32 channel = 2; channel < output.numChannels; ++channel)
        if(output.channelBuffers32[channel])
            std::fill_n(output.channelBuffers32[channel], data.numSamples, 0.0f);
    output.silenceFlags = audible ? 0 : 3;
    return kResultOk;
}

tresult PLUGIN_API Processor::getState(IBStream* state) {
    if(!state)
        return kInvalidArgument;
    IBStreamer stream(state, kLittleEndian);
    if(!stream.writeInt32(kStateVersion) || !stream.writeDouble(level_.load())
       || !stream.writeInt32(source_.first_channel)
       || !WriteBlock(stream, source_.id.data(), source_.id.size())
       || !WriteBlock(stream, source_.name.data(), source_.name.size()))
        return kResultFalse;
    return kResultOk;
}

tresult PLUGIN_API Processor::setState(IBStream* state) {
    if(!state)
        return kInvalidArgument;
    IBStreamer stream(state, kLittleEndian);
    int32 version = 0;
    double level = 0.0;
    Source source;
    if(!stream.readInt32(version) || version != kStateVersion || !stream.readDouble(level)
       || !stream.readInt32(source.first_channel) || source.first_channel < 0
       || !ReadBlock(stream, source.id, kMaxStateText)
       || !ReadBlock(stream, source.name, kMaxStateText))
        return kResultFalse;
    level_.store(Clamp01(level));
    const bool changed = source.id != source_.id || source.first_channel != source_.first_channel;
    source_ = source;
    if(changed)
        RestartCapture();
    return kResultOk;
}

void Processor::SendStatus() {
    IPtr<IMessage> message = owned(allocateMessage());
    if(!message)
        return;
    message->setMessageID(kAudioStatusMessage);
    IAttributeList& list = *message->getAttributes();
    const WasapiCapture::Status status = capture_.status();
    const ReturnQueue::Counters counters = queue_.counters();
    SetText(list, kAttributeId, source_.id);
    SetText(list, kAttributeName, source_.name);
    SetText(list, kAttributeText, status.message);
    list.setInt(kAttributeChannel, source_.first_channel);
    list.setInt(kAttributeState, static_cast<int64>(status.state));
    list.setInt(kAttributeGaps, static_cast<int64>(counters.underruns + counters.skips));
    list.setInt(kAttributeLatency, getLatencySamples());
    list.setFloat(kAttributePeak, queue_.TakePeak());
    sendMessage(message);
}

tresult PLUGIN_API Processor::notify(IMessage* message) {
    if(!message || !message->getMessageID())
        return kInvalidArgument;
    if(std::strcmp(message->getMessageID(), kAudioQueryMessage) == 0) {
        SendStatus();
        return kResultOk;
    }
    if(std::strcmp(message->getMessageID(), kAudioSelectMessage) != 0)
        return AudioEffect::notify(message);
    IAttributeList* list = message->getAttributes();
    int64 channel = 0;
    if(!list || list->getInt(kAttributeChannel, channel) != kResultOk || channel < 0
       || channel > 1023)
        return kInvalidArgument;
    source_ = {GetText(*list, kAttributeId), GetText(*list, kAttributeName),
               static_cast<int32>(channel)};
    RestartCapture();
    SendStatus();
    return kResultOk;
}

FUnknown* CreateProcessorInstance(void*) {
    return Processor::createInstance(nullptr);
}

} // namespace taureon::herschel
