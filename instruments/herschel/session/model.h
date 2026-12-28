#pragma once

#include "device_session.h"
#include "document.h"

#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace taureon::herschel {

// Everything the window shows and does, except the audio. Belongs to the host's UI
// thread; the MIDI work runs on the session's thread.
class Model {
  public:
    struct Port {
        midi::MidiRouteIdentity identity;
        std::string name;
    };
    // What a project remembers.
    struct Saved {
        std::string input;  // serialized route, empty if never chosen
        std::string output;
        std::string input_name;
        std::string output_name;
        Bytes dump; // the selected object as SysEx
        bool lower = false;
    };
    enum Change : unsigned { kNothing = 0, kStatus = 1, kPatch = 2 };

    explicit Model(DeviceSession::TransportFactory factory, SessionTiming timing = {});

    // Starts the session's thread and lists the ports. Opens no port.
    void Start();
    // Collects what the session did meanwhile. Returns a combination of Change.
    unsigned Poll();

    void RefreshPorts();
    const std::vector<Port>& inputs() const { return inputs_; }
    const std::vector<Port>& outputs() const { return outputs_; }
    std::string InputName() const { return saved_input_name_; }
    std::string OutputName() const { return saved_output_name_; }
    void ChooseInput(std::size_t index);
    void ChooseOutput(std::size_t index);
    bool Connected() const;
    void ToggleConnection();

    void Read(const std::string& object_name);
    void CancelRead();

    bool LoadFile(const std::string& utf8_path);
    bool SaveFile(const std::string& utf8_path, bool all);
    bool Select(std::size_t entry);

    const Document& document() const { return document_; }
    // The line of text for the user; from a file action or from the session.
    SessionStatus status() const;

    Saved Save() const;
    void Restore(const Saved& saved);

  private:
    void UpdatePorts();
    void Note(std::string message, bool problem);

    const DeviceSession::TransportFactory factory_;
    const SessionTiming timing_;
    std::unique_ptr<DeviceSession> session_;
    std::uint64_t seen_revision_ = 0;

    std::vector<Port> inputs_, outputs_;
    std::optional<midi::MidiRouteIdentity> input_, output_;
    std::string saved_input_name_, saved_output_name_;

    Document document_;
    // A file message stays until the session has something new to say.
    std::optional<SessionStatus> note_;
    std::string session_message_;
};

} // namespace taureon::herschel
