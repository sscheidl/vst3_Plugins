#include "file_dump.h"

#include "packing.h"

#include <algorithm>
#include <array>
#include <cstdio>

namespace taureon::herschel {

namespace {

constexpr std::array<std::uint8_t, 6> kPrefix{0xF0, 0x00, 0x20, 0x32, 0x00, 0x01};
constexpr std::array<std::uint8_t, 4> kFileType{'B', 'I', 'N', ' '};

// Positions inside a dump message.
constexpr std::size_t kModelAt = 6;
constexpr std::size_t kDeviceAt = 7;
constexpr std::size_t kTypeAt = 10;
constexpr std::size_t kBodyAt = 11;

constexpr std::uint8_t kTypeHeader = 0x01;
constexpr std::uint8_t kTypePacket = 0x02;
constexpr std::uint8_t kTypeRequest = 0x03;

void Append(Bytes& out, ByteView bytes) {
    out.insert(out.end(), bytes.begin(), bytes.end());
}

Bytes Start(std::uint8_t model, std::uint8_t device, std::uint8_t type) {
    Bytes out(kPrefix.begin(), kPrefix.end());
    for(const std::uint8_t byte : {static_cast<std::uint8_t>(model & 0x7F),
                                   static_cast<std::uint8_t>(device & 0x7F), std::uint8_t{0x74},
                                   std::uint8_t{0x07}, type})
        out.push_back(byte);
    return out;
}

void AppendName(Bytes& out, std::string_view name) {
    for(std::size_t i = 0; i < kFileNameLength; ++i) {
        const char c = i < name.size() ? name[i] : ' ';
        out.push_back(c >= 0x20 && c <= 0x7E ? static_cast<std::uint8_t>(c) : std::uint8_t{'?'});
    }
}

std::string ReadName(ByteView bytes) {
    std::string name;
    for(const std::uint8_t byte : bytes)
        name.push_back(byte >= 0x20 && byte <= 0x7E ? static_cast<char>(byte) : '?');
    name.erase(name.find_last_not_of(' ') + 1);
    return name;
}

void AppendVersion(Bytes& out, const std::optional<FirmwareVersion>& version) {
    if(!version)
        return;
    out.push_back(version->major & 0x7F);
    out.push_back(version->minor & 0x7F);
    out.push_back(version->patch & 0x7F);
}

FirmwareVersion ReadVersion(ByteView bytes) {
    return {bytes[0], bytes[1], bytes[2]};
}

bool HasFileType(ByteView message) {
    return std::equal(kFileType.begin(), kFileType.end(), message.begin() + kBodyAt + 1);
}

DumpMessage ParseRequest(ByteView message) {
    // Prefix and type (11), sender, file type (4), name (16), version (0 or 3), F7.
    constexpr std::size_t kShort = kBodyAt + 1 + 4 + kFileNameLength + 1;
    if(message.size() != kShort && message.size() != kShort + 3)
        return MalformedMessage{ParseProblem::kBadLength};
    if(!HasFileType(message))
        return MalformedMessage{ParseProblem::kUnknownFileType};
    DumpRequest request;
    request.model = message[kModelAt];
    request.device = message[kDeviceAt];
    request.name = ReadName(message.subspan(kBodyAt + 5, kFileNameLength));
    if(message.size() != kShort)
        request.version = ReadVersion(message.subspan(kShort - 1, 3));
    return request;
}

DumpMessage ParseHeader(ByteView message) {
    // As a request, with the length (4 × 7 bits, low part first) before the name.
    constexpr std::size_t kShort = kBodyAt + 1 + 4 + 4 + kFileNameLength + 1;
    if(message.size() != kShort && message.size() != kShort + 3)
        return MalformedMessage{ParseProblem::kBadLength};
    if(!HasFileType(message))
        return MalformedMessage{ParseProblem::kUnknownFileType};
    DumpHeader header;
    header.model = message[kModelAt];
    header.device = message[kDeviceAt];
    for(std::size_t i = 0; i < 4; ++i)
        header.length |= static_cast<std::uint32_t>(message[kBodyAt + 5 + i]) << (7 * i);
    header.name = ReadName(message.subspan(kBodyAt + 9, kFileNameLength));
    if(message.size() != kShort)
        header.version = ReadVersion(message.subspan(kShort - 1, 3));
    return header;
}

DumpMessage ParsePacket(ByteView message) {
    // Prefix and type (11), number, count − 1, data, checksum, F7.
    if(message.size() < kBodyAt + 5)
        return MalformedMessage{ParseProblem::kBadLength};
    const std::size_t count = message[kBodyAt + 1] + std::size_t{1};
    if(message.size() != kBodyAt + 2 + count + 2)
        return MalformedMessage{ParseProblem::kBadLength};
    if(XorChecksum(message.subspan(kBodyAt, count + 2)) != message[message.size() - 2])
        return MalformedMessage{ParseProblem::kBadChecksum, message[kBodyAt]};
    DumpPacket packet;
    packet.model = message[kModelAt];
    packet.device = message[kDeviceAt];
    packet.number = message[kBodyAt];
    const ByteView data = message.subspan(kBodyAt + 2, count);
    packet.encoded.assign(data.begin(), data.end());
    return packet;
}

} // namespace

std::string ToString(const FirmwareVersion& version) {
    char text[16];
    std::snprintf(text, sizeof(text), "%u.%u.%u", version.major, version.minor, version.patch);
    return text;
}

DumpMessage ParseDumpMessage(ByteView message) {
    if(message.size() < 2 || message.front() != 0xF0 || message.back() != 0xF7)
        return ForeignMessage{};
    const bool handshake = message.size() == 6 && message[1] == 0x7E;
    const bool dump = message.size() > kBodyAt
                      && std::equal(kPrefix.begin(), kPrefix.end(), message.begin())
                      && (message[kModelAt] == kModelDesktop || message[kModelAt] == kModelKeyboard)
                      && message[8] == 0x74 && message[9] == 0x07;
    if(!handshake && !dump)
        return ForeignMessage{};
    for(const std::uint8_t byte : message.subspan(1, message.size() - 2))
        if(byte > 0x7F)
            return MalformedMessage{ParseProblem::kDataByteOutOfRange};

    if(handshake) {
        if(message[3] < static_cast<std::uint8_t>(HandshakeType::kEndOfFile))
            return ForeignMessage{};
        return Handshake{message[2], static_cast<HandshakeType>(message[3]), message[4]};
    }
    switch(message[kTypeAt]) {
        case kTypeHeader: return ParseHeader(message);
        case kTypePacket: return ParsePacket(message);
        case kTypeRequest: return ParseRequest(message);
        default: return ForeignMessage{};
    }
}

Bytes BuildRequest(const DumpRequest& request) {
    Bytes out = Start(request.model, request.device, kTypeRequest);
    out.push_back(kDeviceAll);
    Append(out, kFileType);
    AppendName(out, request.name);
    AppendVersion(out, request.version);
    out.push_back(0xF7);
    return out;
}

Bytes BuildHeader(const DumpHeader& header) {
    Bytes out = Start(header.model, header.device, kTypeHeader);
    out.push_back(kDeviceAll);
    Append(out, kFileType);
    for(int i = 0; i < 4; ++i)
        out.push_back(static_cast<std::uint8_t>((header.length >> (7 * i)) & 0x7F));
    AppendName(out, header.name);
    AppendVersion(out, header.version);
    out.push_back(0xF7);
    return out;
}

Bytes BuildPacket(const DumpPacket& packet) {
    const std::size_t count = std::min(packet.encoded.size(), kMaxPacketData);
    if(count == 0)
        return {};
    Bytes out = Start(packet.model, packet.device, kTypePacket);
    out.push_back(packet.number & 0x7F);
    out.push_back(static_cast<std::uint8_t>(count - 1));
    for(std::size_t i = 0; i < count; ++i)
        out.push_back(packet.encoded[i] & 0x7F);
    out.push_back(XorChecksum(ByteView(out).subspan(kBodyAt)));
    out.push_back(0xF7);
    return out;
}

Bytes BuildHandshake(const Handshake& handshake) {
    return {0xF0,
            0x7E,
            static_cast<std::uint8_t>(handshake.device & 0x7F),
            static_cast<std::uint8_t>(handshake.type),
            static_cast<std::uint8_t>(handshake.packet & 0x7F),
            0xF7};
}

std::string StoredPatchName(int bank, int number) {
    if(bank < 0 || bank > 3 || number < 0 || number > 127)
        return {};
    char text[24];
    std::snprintf(text, sizeof(text), "PatchX %c%03d", 'A' + bank, number);
    return text;
}

bool IsReadOnlyMessage(ByteView message) {
    const DumpMessage parsed = ParseDumpMessage(message);
    if(std::holds_alternative<DumpRequest>(parsed))
        return true;
    if(const auto* handshake = std::get_if<Handshake>(&parsed))
        return handshake->type == HandshakeType::kAck || handshake->type == HandshakeType::kNak
               || handshake->type == HandshakeType::kCancel;
    return false;
}

} // namespace taureon::herschel
