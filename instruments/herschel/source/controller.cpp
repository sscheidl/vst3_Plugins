#include "controller.h"

#include "parameters.h"
#include "plugin_ids.h"
#include "state_io.h"

#include <taureon/transports/winmm/WinmmTransport.hpp>

#include "pluginterfaces/base/ustring.h"
#include "public.sdk/source/vst/utility/stringconvert.h"
#include "public.sdk/source/vst/vstparameters.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <utility>

namespace taureon::herschel {

using namespace Steinberg;
using namespace Steinberg::Vst;

namespace {

// The level in dB. The lowest position is silence and reads "-inf".
class LevelParameter : public Parameter {
  public:
    LevelParameter()
    : Parameter(STR16("Audio Level"), kParamAudioLevel, STR16("dB"), kDefaultLevel, 0,
                ParameterInfo::kCanAutomate) {}

    void toString(ParamValue normalized, String128 string) const SMTG_OVERRIDE {
        char text[32];
        if(normalized > 0.0)
            std::snprintf(text, sizeof(text), "%+.1f", LevelDb(normalized));
        else
            std::snprintf(text, sizeof(text), "-inf");
        UString(string, 128).fromAscii(text);
    }
    bool fromString(const TChar* string, ParamValue& normalized) const SMTG_OVERRIDE {
        if(!string)
            return false;
        const std::string text = StringConvert::convert(string);
        if(text.starts_with("-inf")) {
            normalized = 0.0;
            return true;
        }
        char* end = nullptr;
        const double db = std::strtod(text.c_str(), &end);
        if(end == text.c_str())
            return false;
        normalized = LevelNormalized(db);
        return true;
    }
    ParamValue toPlain(ParamValue normalized) const SMTG_OVERRIDE { return LevelDb(normalized); }
    ParamValue toNormalized(ParamValue db) const SMTG_OVERRIDE { return LevelNormalized(db); }

    OBJ_METHODS(LevelParameter, Parameter)
};

std::unique_ptr<midi::IMidiTransport> MakeWinmmTransport() {
    return std::make_unique<midi::winmm::WinmmTransport>();
}

} // namespace

Controller::Controller(DeviceSession::TransportFactory factory)
: factory_(factory ? std::move(factory) : DeviceSession::TransportFactory(MakeWinmmTransport)) {}

tresult PLUGIN_API Controller::initialize(FUnknown* context) {
    const tresult result = EditController::initialize(context);
    if(result != kResultOk)
        return result;
    parameters.addParameter(new LevelParameter());
    // No thread and no port before the first window opens.
    model_ = std::make_unique<Model>(factory_);
    return kResultOk;
}

tresult PLUGIN_API Controller::terminate() {
    model_.reset(); // closes the ports and ends the session's thread
    return EditController::terminate();
}

tresult PLUGIN_API Controller::setComponentState(IBStream* state) {
    if(!state)
        return kInvalidArgument;
    IBStreamer stream(state, kLittleEndian);
    int32 version = 0;
    double level = 0.0;
    if(!stream.readInt32(version) || version != kStateVersion || !stream.readDouble(level))
        return kResultFalse;
    setParamNormalized(kParamAudioLevel, Clamp01(level));
    return kResultOk;
}

tresult PLUGIN_API Controller::getState(IBStream* state) {
    if(!state || !model_)
        return kInvalidArgument;
    model_->Poll(); // a dump that came while no window was open belongs to the project too
    const Model::Saved saved = model_->Save();
    IBStreamer stream(state, kLittleEndian);
    bool good = stream.writeInt32(kControllerStateVersion) && stream.writeDouble(zoom_);
    for(const std::string* text :
        {&saved.input, &saved.input_name, &saved.output, &saved.output_name})
        good = good && WriteBlock(stream, text->data(), text->size());
    good = good && stream.writeInt32(saved.lower ? 1 : 0)
           && WriteBlock(stream, saved.dump.data(), saved.dump.size());
    return good ? kResultOk : kResultFalse;
}

tresult PLUGIN_API Controller::setState(IBStream* state) {
    if(!state || !model_)
        return kInvalidArgument;
    IBStreamer stream(state, kLittleEndian);
    int32 version = 0, lower = 0;
    double zoom = 1.0;
    Model::Saved saved;
    if(!stream.readInt32(version) || version != kControllerStateVersion || !stream.readDouble(zoom))
        return kResultFalse;
    for(std::string* text : {&saved.input, &saved.input_name, &saved.output, &saved.output_name})
        if(!ReadBlock(stream, *text, kMaxStateText))
            return kResultFalse;
    if(!stream.readInt32(lower) || !ReadBlock(stream, saved.dump, kMaxStateDump))
        return kResultFalse;
    saved.lower = lower != 0;
    zoom_ = ClampEditorZoom(zoom);
    model_->Restore(saved);
    for(const OpenEditor& open : editors_)
        open.editor->ApplyZoom(zoom_);
    Refresh(Model::kStatus | Model::kPatch);
    return kResultOk;
}

tresult PLUGIN_API Controller::setParamNormalized(ParamID tag, ParamValue value) {
    const tresult result = EditController::setParamNormalized(tag, value);
    if(result == kResultOk && tag == kParamAudioLevel)
        for(const OpenEditor& open : editors_)
            open.editor->ShowLevel(getParamNormalized(tag));
    return result;
}

void Controller::Refresh(unsigned changes) {
    for(const OpenEditor& open : editors_)
        open.editor->Refresh(changes);
}

void Controller::Tick() {
    if(!model_)
        return;
    const unsigned changes = model_->Poll();
    if(changes & Model::kPatch)
        setDirty(true); // the patch is part of the project
    if(changes)
        Refresh(changes);
}

void Controller::PatchChanged() {
    setDirty(true);
    Refresh(Model::kStatus | Model::kPatch);
}

void Controller::QueryAudio() {
    if(IPtr<IMessage> message = owned(allocateMessage())) {
        message->setMessageID(kAudioQueryMessage);
        sendMessage(message);
    }
}

void Controller::SelectAudio(const std::string& id, const std::string& name, int first_channel) {
    IPtr<IMessage> message = owned(allocateMessage());
    if(!message)
        return;
    message->setMessageID(kAudioSelectMessage);
    IAttributeList& list = *message->getAttributes();
    SetText(list, kAttributeId, id);
    SetText(list, kAttributeName, name);
    list.setInt(kAttributeChannel, first_channel);
    const int64 before = audio_.latency;
    sendMessage(message); // the answer comes in through notify()
    setDirty(true);
    // The host may switch the audio off and on again for this.
    if(audio_.latency != before && componentHandler)
        componentHandler->restartComponent(kLatencyChanged);
}

tresult PLUGIN_API Controller::notify(IMessage* message) {
    if(!message || !message->getMessageID()
       || std::strcmp(message->getMessageID(), kAudioStatusMessage) != 0)
        return EditController::notify(message);
    IAttributeList* list = message->getAttributes();
    if(!list)
        return kInvalidArgument;
    int64 channel = 0, state = 0, gaps = 0, latency = 0;
    double peak = 0.0;
    list->getInt(kAttributeChannel, channel);
    list->getInt(kAttributeState, state);
    list->getInt(kAttributeGaps, gaps);
    list->getInt(kAttributeLatency, latency);
    list->getFloat(kAttributePeak, peak);
    audio_.id = GetText(*list, kAttributeId);
    audio_.name = GetText(*list, kAttributeName);
    audio_.text = GetText(*list, kAttributeText);
    audio_.first_channel = static_cast<int>(channel);
    audio_.failed = state == static_cast<int64>(WasapiCapture::State::kFailed);
    audio_.running = state == static_cast<int64>(WasapiCapture::State::kRunning);
    audio_.gaps = gaps;
    audio_.latency = latency;
    audio_.peak = peak;
    for(const OpenEditor& open : editors_)
        open.editor->ShowAudio(audio_);
    return kResultOk;
}

IPlugView* PLUGIN_API Controller::createView(FIDString name) {
    if(!name || std::strcmp(name, ViewType::kEditor) != 0 || !model_)
        return nullptr;
    return new Editor(*this);
}

void Controller::editorAttached(EditorView* view) {
    auto* editor = dynamic_cast<Editor*>(view);
    if(!editor)
        return;
    for(const OpenEditor& open : editors_)
        if(open.view == view)
            return;
    editors_.push_back({view, editor});
}

void Controller::editorRemoved(EditorView* view) {
    std::erase_if(editors_, [view](const OpenEditor& open) { return open.view == view; });
}

void Controller::editorDestroyed(EditorView* view) {
    editorRemoved(view);
}

FUnknown* CreateControllerInstance(void*) {
    return Controller::createInstance(nullptr);
}

} // namespace taureon::herschel
