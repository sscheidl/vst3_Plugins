#include "model.h"

#include <taureon/core/midi/RoutePersistence.hpp>

#include <utility>

namespace taureon::herschel {

namespace {

std::string Serialize(const std::optional<midi::MidiRouteIdentity>& route) {
    if(!route)
        return {};
    midi::PersistedMidiRoute persisted;
    persisted.identity = *route;
    const auto text = midi::serialize_route(persisted);
    return text ? text.value() : std::string();
}

std::optional<midi::MidiRouteIdentity> Deserialize(const std::string& text,
                                                   midi::MidiDirection direction) {
    if(text.empty())
        return std::nullopt;
    const auto route = midi::deserialize_route(text);
    if(!route || route.value().identity.direction != direction)
        return std::nullopt;
    return route.value().identity;
}

// Windows names the ports after the device. Only a proposal; the user decides.
bool LooksLikeTheSynth(const std::string& name) {
    return name.find("UB-X") != std::string::npos || name.find("UBX") != std::string::npos
           || name.find("UB-x") != std::string::npos;
}

} // namespace

Model::Model(DeviceSession::TransportFactory factory, SessionTiming timing)
    : factory_(std::move(factory)), timing_(timing) {}

void Model::Start() {
    if(!session_)
        session_ = std::make_unique<DeviceSession>(factory_, timing_);
    session_->RefreshPorts();
}

unsigned Model::Poll() {
    if(!session_)
        return kNothing;
    const std::uint64_t revision = session_->revision();
    if(revision == seen_revision_)
        return kNothing;
    seen_revision_ = revision;

    unsigned changes = kStatus;
    for(ReceivedObject& received : session_->TakeReceived()) {
        if(received.unsolicited && received.continues && !document_.empty()) {
            document_.Append(std::move(received.object));
        } else {
            std::vector<DumpObject> one;
            one.push_back(std::move(received.object));
            document_.Replace(std::move(one), "from the synth");
        }
        changes |= kPatch;
    }
    UpdatePorts();
    const std::string message = session_->status().message;
    if(message != session_message_) {
        session_message_ = message;
        note_.reset();
    }
    return changes;
}

void Model::UpdatePorts() {
    inputs_.clear();
    outputs_.clear();
    for(const midi::MidiEndpointDescriptor& port : session_->ports()) {
        auto& list =
            port.identity.direction == midi::MidiDirection::input ? inputs_ : outputs_;
        list.push_back({port.identity, port.display_name});
    }
    for(std::size_t i = 0; !input_ && i < inputs_.size(); ++i)
        if(LooksLikeTheSynth(inputs_[i].name))
            ChooseInput(i);
    for(std::size_t i = 0; !output_ && i < outputs_.size(); ++i)
        if(LooksLikeTheSynth(outputs_[i].name))
            ChooseOutput(i);
}

void Model::RefreshPorts() {
    if(session_)
        session_->RefreshPorts();
}

void Model::ChooseInput(std::size_t index) {
    if(index >= inputs_.size())
        return;
    input_ = inputs_[index].identity;
    saved_input_name_ = inputs_[index].name;
}

void Model::ChooseOutput(std::size_t index) {
    if(index >= outputs_.size())
        return;
    output_ = outputs_[index].identity;
    saved_output_name_ = outputs_[index].name;
}

bool Model::Connected() const {
    if(!session_)
        return false;
    const LinkState state = session_->status().state;
    return state == LinkState::kConnected || state == LinkState::kReading;
}

void Model::ToggleConnection() {
    if(!session_)
        return;
    if(Connected())
        session_->Disconnect();
    else if(input_ && output_)
        session_->Connect(*input_, *output_);
    else
        Note("Choose a MIDI input and a MIDI output first.", true);
}

void Model::Read(const std::string& object_name) {
    if(session_)
        session_->Read(object_name);
}

void Model::CancelRead() {
    if(session_)
        session_->CancelRead();
}

bool Model::LoadFile(const std::string& utf8_path) {
    const std::filesystem::path path = PathFromUtf8(utf8_path);
    const std::string name = FileNameUtf8(path);
    std::string error;
    std::vector<DumpObject> objects = LoadSyxFile(path, error);
    if(objects.empty()) {
        Note(name + ": " + error, true);
        return false;
    }
    const std::size_t count = objects.size();
    document_.Replace(std::move(objects), "from " + name);
    Note("Loaded " + std::to_string(count) + (count == 1 ? " object" : " objects") + " from "
             + name + (error.empty() ? "." : ", " + error + "."),
         !error.empty());
    return true;
}

bool Model::SaveFile(const std::string& utf8_path, bool all) {
    const std::filesystem::path path = PathFromUtf8(utf8_path);
    const Bytes bytes = all ? document_.AllDumps() : document_.CurrentDump();
    std::string error;
    if(bytes.empty()) {
        Note("There is nothing to save yet.", true);
        return false;
    }
    if(!SaveSyxFile(path, bytes, error)) {
        Note(FileNameUtf8(path) + ": " + error, true);
        return false;
    }
    Note("Saved " + FileNameUtf8(path) + ", " + std::to_string(bytes.size()) + " bytes.", false);
    return true;
}

bool Model::Select(std::size_t entry) {
    return document_.Select(entry);
}

SessionStatus Model::status() const {
    SessionStatus status = session_ ? session_->status() : SessionStatus{};
    if(status.message.empty())
        status.message = "Not connected.";
    if(note_) {
        status.message = note_->message;
        status.problem = note_->problem;
    }
    return status;
}

void Model::Note(std::string message, bool problem) {
    note_ = SessionStatus{};
    note_->message = std::move(message);
    note_->problem = problem;
}

Model::Saved Model::Save() const {
    Saved saved;
    saved.input = Serialize(input_);
    saved.output = Serialize(output_);
    saved.input_name = saved_input_name_;
    saved.output_name = saved_output_name_;
    saved.dump = document_.CurrentDump();
    saved.lower = !document_.entries().empty() && document_.entries()[document_.selected()].lower;
    return saved;
}

void Model::Restore(const Saved& saved) {
    input_ = Deserialize(saved.input, midi::MidiDirection::input);
    output_ = Deserialize(saved.output, midi::MidiDirection::output);
    saved_input_name_ = input_ ? saved.input_name : std::string();
    saved_output_name_ = output_ ? saved.output_name : std::string();
    document_.Replace(ParseSyx(saved.dump).objects, "from the project");
    if(saved.lower)
        document_.Select(1);
}

} // namespace taureon::herschel
