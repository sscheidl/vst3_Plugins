#include "dump_receiver.h"

#include "packing.h"

#include <algorithm>
#include <utility>

namespace taureon::herschel {

namespace {

void Append(Bytes& out, ByteView bytes) {
    out.insert(out.end(), bytes.begin(), bytes.end());
}

std::size_t PackedSize(std::size_t data_size) {
    return data_size + (data_size + 6) / 7;
}

} // namespace

Bytes BuildDump(const DumpObject& object) {
    DumpHeader header;
    header.model = object.model;
    header.length = static_cast<std::uint32_t>(object.data.size());
    header.name = object.name;
    header.version = object.version;
    Bytes out = BuildHeader(header);

    Bytes content = object.data;
    Append(content, object.padding);
    const Bytes encoded = Pack7(content);
    std::uint32_t number = 0;
    for(std::size_t start = 0; start < encoded.size(); start += kMaxPacketData, ++number) {
        DumpPacket packet;
        packet.model = object.model;
        packet.number = static_cast<std::uint8_t>(number & 0x7F);
        const std::size_t end = std::min(start + kMaxPacketData, encoded.size());
        packet.encoded.assign(encoded.begin() + static_cast<std::ptrdiff_t>(start),
                              encoded.begin() + static_cast<std::ptrdiff_t>(end));
        Append(out, BuildPacket(packet));
    }
    // The synth ends its own dumps with device 0 and packet 0.
    Append(out, BuildHandshake({0x00, HandshakeType::kEndOfFile, 0x00}));
    return out;
}

const char* ToString(DumpError error) {
    switch(error) {
        case DumpError::kNone: return "no error";
        case DumpError::kMalformed: return "malformed message";
        case DumpError::kFileType: return "unknown file type";
        case DumpError::kTooLarge: return "object too large";
        case DumpError::kChecksum: return "wrong checksum";
        case DumpError::kPacketOrder: return "packet missing or out of order";
        case DumpError::kTooMuchData: return "more data than announced";
        case DumpError::kIncomplete: return "ended before all data arrived";
        case DumpError::kInterrupted: return "interrupted by another dump";
        case DumpError::kCancelled: return "cancelled by the synth";
    }
    return "unknown error";
}

void DumpReceiver::Reset(bool can_repeat) {
    *this = DumpReceiver{};
    can_repeat_ = can_repeat;
}

DumpObject DumpReceiver::Take() {
    return std::exchange(object_, {});
}

DumpReceiver::Result DumpReceiver::Fail(DumpError error) {
    active_ = false;
    error_ = error;
    return {Event::kFailed, Handshake{header_.device, HandshakeType::kCancel,
                                      static_cast<std::uint8_t>(packets_ & 0x7F)}};
}

DumpReceiver::Result DumpReceiver::Feed(ByteView message) {
    const DumpMessage parsed = ParseDumpMessage(message);
    if(const auto* header = std::get_if<DumpHeader>(&parsed))
        return OnHeader(*header, message);
    if(const auto* packet = std::get_if<DumpPacket>(&parsed))
        return OnPacket(*packet, message);
    if(const auto* handshake = std::get_if<Handshake>(&parsed))
        return OnHandshake(*handshake, message);
    const auto* malformed = std::get_if<MalformedMessage>(&parsed);
    if(!malformed || !active_)
        return {};
    switch(malformed->problem) {
        case ParseProblem::kUnknownFileType: return Fail(DumpError::kFileType);
        case ParseProblem::kBadChecksum: break;
        default: return Fail(DumpError::kMalformed);
    }
    if(!can_repeat_ || ++repeats_ > kMaxRepeats)
        return Fail(DumpError::kChecksum);
    return {Event::kRepeat,
            Handshake{header_.device, HandshakeType::kNak,
                      static_cast<std::uint8_t>(packets_ & 0x7F)}};
}

DumpReceiver::Result DumpReceiver::OnHeader(const DumpHeader& header, ByteView message) {
    const bool interrupted = active_;
    header_ = header;
    active_ = true;
    error_ = DumpError::kNone;
    packets_ = 0;
    repeats_ = 0;
    last_packet_.clear();
    encoded_.clear();
    raw_.assign(message.begin(), message.end());
    Result result;
    if(header.length == 0 || header.length > kMaxObjectSize)
        result = Fail(header.length == 0 ? DumpError::kMalformed : DumpError::kTooLarge);
    else
        result = {Event::kStarted, Handshake{header.device, HandshakeType::kAck, 0}};
    result.interrupted = interrupted;
    return result;
}

DumpReceiver::Result DumpReceiver::OnPacket(const DumpPacket& packet, ByteView message) {
    if(!active_ || packet.model != header_.model)
        return {};
    const Handshake ack{header_.device, HandshakeType::kAck, packet.number};
    if(packet.number != (packets_ & 0x7F)) {
        const bool same_as_last = packets_ > 0 && packet.number == ((packets_ - 1) & 0x7F)
                                  && std::ranges::equal(message, last_packet_);
        if(same_as_last)
            return {Event::kDuplicate, ack};
        return Fail(DumpError::kPacketOrder);
    }
    if(encoded_.size() + packet.encoded.size() > PackedSize(header_.length + std::size_t{6}))
        return Fail(DumpError::kTooMuchData);
    Append(encoded_, packet.encoded);
    Append(raw_, message);
    last_packet_.assign(message.begin(), message.end());
    ++packets_;
    repeats_ = 0;
    return {Event::kProgress, ack};
}

DumpReceiver::Result DumpReceiver::OnHandshake(const Handshake& handshake, ByteView message) {
    if(!active_)
        return {};
    if(handshake.type == HandshakeType::kCancel) {
        Result result = Fail(DumpError::kCancelled);
        result.reply.reset();
        return result;
    }
    if(handshake.type != HandshakeType::kEndOfFile)
        return {};
    Bytes content = Unpack7(encoded_);
    if(content.size() < header_.length)
        return Fail(DumpError::kIncomplete);
    Append(raw_, message);
    active_ = false;
    object_.model = header_.model;
    object_.name = header_.name;
    object_.version = header_.version;
    const auto end = content.begin() + header_.length;
    object_.data.assign(content.begin(), end);
    object_.padding.assign(end, content.end());
    object_.raw = std::move(raw_);
    return {Event::kComplete, Handshake{header_.device, HandshakeType::kAck, handshake.packet}};
}

} // namespace taureon::herschel
