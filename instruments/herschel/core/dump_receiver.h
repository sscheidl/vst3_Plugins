#pragma once

#include "file_dump.h"

#include <optional>
#include <string>
#include <vector>

namespace taureon::herschel {

// One object as the synth or a file delivered it.
struct DumpObject {
    std::uint8_t model = kModelDesktop;
    std::string name; // the synth's object name, e.g. "PatchX A000" or "Upper Patch"
    std::optional<FirmwareVersion> version;
    Bytes data;    // exactly the declared length
    Bytes padding; // what the last packet carried beyond it, kept for exact rebuilding
    Bytes raw;     // the messages themselves, from the header to the end message
};

// The object as SysEx messages again: header, packets of 128 bytes, end message. For
// files; this version never sends these to the synth.
Bytes BuildDump(const DumpObject& object);

enum class DumpError {
    kNone,
    kMalformed,    // wrong lengths, data bytes above 7F
    kFileType,     // not "BIN "
    kTooLarge,     // the header declares more than kMaxObjectSize
    kChecksum,     // still wrong after the allowed repeats
    kPacketOrder,  // a packet is missing or out of order
    kTooMuchData,  // more data than the header declares
    kIncomplete,   // the end message came before all data
    kInterrupted,  // a new header came before the end message
    kCancelled,    // the synth cancelled
};

const char* ToString(DumpError error);

// Puts one object together from header, packets and end message.
class DumpReceiver {
  public:
    static constexpr std::size_t kMaxObjectSize = 256 * 1024;
    static constexpr int kMaxRepeats = 3;

    enum class Event {
        kIgnored,   // not part of a dump
        kStarted,   // header accepted
        kProgress,  // packet accepted
        kDuplicate, // the last packet once more
        kRepeat,    // packet damaged; the reply asks for it again
        kComplete,  // Take() has the object
        kFailed,    // see error()
    };

    struct Result {
        Event event = Event::kIgnored;
        // What a receiver answers according to the file dump standard. The caller
        // decides whether to send it.
        std::optional<Handshake> reply;
        // A header arrived while another object was unfinished; that one is lost.
        bool interrupted = false;
    };

    // With `can_repeat` a damaged packet is asked for again, otherwise it ends the dump.
    void Reset(bool can_repeat = false);

    Result Feed(ByteView message);

    bool active() const { return active_; }
    DumpError error() const { return error_; }
    std::uint32_t expected_size() const { return header_.length; }
    std::size_t received_size() const { return encoded_.size() / 8 * 7; }
    DumpObject Take();

  private:
    Result Fail(DumpError error);
    Result OnHeader(const DumpHeader& header, ByteView message);
    Result OnPacket(const DumpPacket& packet, ByteView message);
    Result OnHandshake(const Handshake& handshake, ByteView message);

    bool can_repeat_ = false;
    bool active_ = false;
    DumpError error_ = DumpError::kNone;
    DumpHeader header_;
    std::uint32_t packets_ = 0;
    int repeats_ = 0;
    Bytes last_packet_;
    Bytes encoded_;
    Bytes raw_;
    DumpObject object_;
};

} // namespace taureon::herschel
