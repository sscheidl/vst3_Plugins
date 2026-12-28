#pragma once

#include "sysex_stream.h"

#include <optional>
#include <string>
#include <string_view>
#include <variant>

namespace taureon::herschel {

// The messages of Behringer's file dump, as docs/PROTOCOL.md describes them.
// Everything here is pure: bytes in, values out, and back.

inline constexpr std::uint8_t kModelDesktop = 0x3A;  // UB-Xa D
inline constexpr std::uint8_t kModelKeyboard = 0x21; // UB-Xa
inline constexpr std::uint8_t kDeviceAll = 0x7F;
inline constexpr std::size_t kFileNameLength = 16;
inline constexpr std::size_t kMaxPacketData = 128;

struct FirmwareVersion {
    std::uint8_t major = 0;
    std::uint8_t minor = 0;
    std::uint8_t patch = 0;
    bool operator==(const FirmwareVersion&) const = default;
};

// The version this program names in its requests: 0.3.124.
inline constexpr FirmwareVersion kRequestVersion{0x00, 0x03, 0x7C};

std::string ToString(const FirmwareVersion& version);

struct DumpRequest {
    std::uint8_t model = kModelDesktop;
    std::uint8_t device = kDeviceAll;
    std::string name; // without the padding
    std::optional<FirmwareVersion> version;
};

struct DumpHeader {
    std::uint8_t model = kModelDesktop;
    std::uint8_t device = kDeviceAll;
    std::uint32_t length = 0; // bytes of the unpacked object
    std::string name;         // without the padding
    std::optional<FirmwareVersion> version; // absent in dumps of older firmware
};

struct DumpPacket {
    std::uint8_t model = kModelDesktop;
    std::uint8_t device = kDeviceAll;
    std::uint8_t number = 0; // counts modulo 128
    Bytes encoded;           // 1 to 128 bytes, still packed
};

enum class HandshakeType : std::uint8_t {
    kEndOfFile = 0x7B,
    kWait = 0x7C,
    kCancel = 0x7D,
    kNak = 0x7E,
    kAck = 0x7F,
};

struct Handshake {
    std::uint8_t device = kDeviceAll;
    HandshakeType type = HandshakeType::kAck;
    std::uint8_t packet = 0;
};

// A complete message of another kind; not an error.
struct ForeignMessage {};

enum class ParseProblem {
    kDataByteOutOfRange,
    kBadLength,
    kUnknownFileType,
    kBadChecksum,
};

struct MalformedMessage {
    ParseProblem problem = ParseProblem::kBadLength;
    std::uint8_t packet = 0; // for kBadChecksum
};

using DumpMessage = std::variant<ForeignMessage, MalformedMessage, DumpRequest, DumpHeader,
                                 DumpPacket, Handshake>;

DumpMessage ParseDumpMessage(ByteView message);

// Names are cut to 16 characters and padded with spaces. Characters that MIDI cannot
// carry become '?'.
Bytes BuildRequest(const DumpRequest& request);
Bytes BuildHeader(const DumpHeader& header);
Bytes BuildPacket(const DumpPacket& packet);
Bytes BuildHandshake(const Handshake& handshake);

// "PatchX A000" … "PatchX D127". Empty if bank or number is out of range.
std::string StoredPatchName(int bank, int number);

// True for the only messages a read-only editor needs to send: dump requests and
// packet answers. Headers and packets would write to the synth.
bool IsReadOnlyMessage(ByteView message);

} // namespace taureon::herschel
