// Tests of the protocol core with synthetic data only.
#include "check.h"
#include "nrpn.h"
#include "packing.h"
#include "patch.h"
#include "synthetic.h"
#include "syx_file.h"

#include <algorithm>
#include <set>

using namespace taureon::herschel;
using namespace taureon::herschel::synthetic;
using Event = DumpReceiver::Event;

namespace {

void Join(Bytes& out, const Bytes& more) {
    out.insert(out.end(), more.begin(), more.end());
}

void TestStream() {
    std::vector<Bytes> seen;
    const auto sink = [&](ByteView m) { seen.emplace_back(m.begin(), m.end()); };
    {   // split anywhere, with real-time bytes in between
        SysexStream stream;
        for(const std::uint8_t byte : Bytes{0x12, 0xF0, 1, 0xF8, 2, 0xFE, 3, 0xF7, 0x40, 0xF7})
            stream.Feed(ByteView(&byte, 1), sink);
        CHECK(seen.size() == 1 && (seen[0] == Bytes{0xF0, 1, 2, 3, 0xF7}));
        CHECK(stream.counters().truncated == 0);
    }
    seen.clear();
    {   // a new F0 or another status byte ends an unfinished message
        SysexStream stream;
        stream.Feed(Bytes{0xF0, 1, 0xF0, 2, 0xF7, 0xF0, 3, 0x90, 60, 100, 0xF7}, sink);
        CHECK(seen.size() == 1 && (seen[0] == Bytes{0xF0, 2, 0xF7}));
        CHECK(stream.counters().truncated == 2);
        CHECK(!stream.InMessage());
    }
    seen.clear();
    {   // exactly the limit passes, one more byte does not, and the next message is fine
        SysexStream stream;
        Bytes largest(SysexStream::kMaxMessage, 0x11);
        largest.front() = 0xF0;
        largest.back() = 0xF7;
        stream.Feed(largest, sink);
        CHECK(seen.size() == 1 && seen[0].size() == SysexStream::kMaxMessage);
        Bytes over(SysexStream::kMaxMessage + 1, 0x11);
        over.front() = 0xF0;
        over.back() = 0xF7;
        stream.Feed(over, sink);
        stream.Feed(Bytes{0xF0, 5, 0xF7}, sink);
        CHECK(seen.size() == 2 && seen[1].size() == 3);
        CHECK(stream.counters().oversized == 1);
    }
}

void TestPacking() {
    CHECK((Pack7(Bytes{0x80, 0x01}) == Bytes{0x01, 0x00, 0x01})); // bit 0: first byte
    CHECK((Pack7(Bytes{0x01, 0xFF}) == Bytes{0x02, 0x01, 0x7F}));
    for(std::size_t size = 0; size < 40; ++size) {
        const Bytes data = PatchBytes(size, static_cast<unsigned>(size) + 1);
        const Bytes packed = Pack7(data);
        CHECK(packed.size() == size + (size + 6) / 7);
        CHECK(std::ranges::all_of(packed, [](auto b) { return b < 0x80; }));
        CHECK(Unpack7(packed) == data);
    }
    CHECK(Pack7(Bytes(739)).size() == 845 && Pack7(Bytes(742)).size() == 848);
    CHECK(XorChecksum(Bytes{0x01, 0x03, 0x70}) == 0x72);
}

void TestMessages() {
    const Bytes request =
        BuildRequest({kModelDesktop, kDeviceAll, "PatchX A000", kRequestVersion});
    const Bytes expected{0xF0, 0x00, 0x20, 0x32, 0x00, 0x01, 0x3A, 0x7F, 0x74, 0x07, 0x03, 0x7F,
                         'B',  'I',  'N',  ' ',  'P',  'a',  't',  'c',  'h',  'X',  ' ',  'A',
                         '0',  '0',  '0',  ' ',  ' ',  ' ',  ' ',  ' ',  0x00, 0x03, 0x7C, 0xF7};
    CHECK(request == expected);
    const auto parsed_request = std::get<DumpRequest>(ParseDumpMessage(request));
    CHECK(parsed_request.name == "PatchX A000" && parsed_request.version == kRequestVersion);
    CHECK(BuildRequest({kModelDesktop, kDeviceAll, "Globals", {}}).size() == 33);

    for(const bool with_version : {false, true}) {
        DumpHeader header;
        header.length = 739;
        header.name = "Upper Patch";
        if(with_version)
            header.version = kRequestVersion;
        const Bytes bytes = BuildHeader(header);
        CHECK(bytes.size() == (with_version ? 40u : 37u));
        const auto parsed = std::get<DumpHeader>(ParseDumpMessage(bytes));
        CHECK(parsed.length == 739 && parsed.name == "Upper Patch");
        CHECK(parsed.version == header.version);
        CHECK(!IsReadOnlyMessage(bytes));
    }

    DumpPacket packet;
    packet.number = 5;
    packet.encoded = Bytes(128, 0x2A);
    Bytes bytes = BuildPacket(packet);
    CHECK(bytes.size() == bytes[12] + 16u);
    CHECK(std::get<DumpPacket>(ParseDumpMessage(bytes)).encoded == packet.encoded);
    CHECK(!IsReadOnlyMessage(bytes));
    bytes[40] ^= 0x04;
    const auto bad = std::get<MalformedMessage>(ParseDumpMessage(bytes));
    CHECK(bad.problem == ParseProblem::kBadChecksum && bad.packet == 5);
    bytes[40] ^= 0x04;
    bytes.erase(bytes.begin() + 40);
    CHECK(std::get<MalformedMessage>(ParseDumpMessage(bytes)).problem == ParseProblem::kBadLength);

    // The end message comes with device 0 although the dump uses 7F.
    const auto end = std::get<Handshake>(ParseDumpMessage(Bytes{0xF0, 0x7E, 0, 0x7B, 0, 0xF7}));
    CHECK(end.type == HandshakeType::kEndOfFile);
    CHECK((BuildHandshake({0x7F, HandshakeType::kAck, 3}) == Bytes{0xF0, 0x7E, 0x7F, 0x7F, 3, 0xF7}));
    // An identity reply is universal SysEx too, but no handshake.
    CHECK(std::holds_alternative<ForeignMessage>(
        ParseDumpMessage(Bytes{0xF0, 0x7E, 0x00, 0x06, 0x01, 0xF7})));
    CHECK(std::holds_alternative<ForeignMessage>(ParseDumpMessage(Bytes{0xF0, 0x43, 0x00, 0xF7})));
    CHECK(std::holds_alternative<ForeignMessage>(ParseDumpMessage(Bytes{})));

    CHECK(IsReadOnlyMessage(request));
    CHECK(IsReadOnlyMessage(BuildHandshake({0x7F, HandshakeType::kAck, 0})));
    CHECK(!IsReadOnlyMessage(BuildHandshake({0x7F, HandshakeType::kEndOfFile, 0})));
    CHECK(!IsReadOnlyMessage(Bytes{0xF0, 0x43, 0x00, 0xF7}));

    CHECK(StoredPatchName(0, 0) == "PatchX A000" && StoredPatchName(3, 127) == "PatchX D127");
    CHECK(StoredPatchName(4, 0).empty() && StoredPatchName(0, 128).empty());

    // Every truncation of every message is handled.
    for(const Bytes& whole : {request, BuildHeader({}), BuildPacket(packet)})
        for(std::size_t size = 0; size + 1 < whole.size(); ++size) {
            Bytes cut(whole.begin(), whole.begin() + static_cast<std::ptrdiff_t>(size));
            cut.push_back(0xF7);
            const auto message = ParseDumpMessage(cut);
            CHECK(!std::holds_alternative<DumpPacket>(message));
        }
}

void TestReceiver() {
    const Patch patch = MakePatch("Test Tone", 7);
    const DumpObject object = MakeObject("Upper Patch", patch.bytes());
    const Bytes dump = BuildDump(object);
    const std::vector<Bytes> messages = Split(dump);
    CHECK(messages.size() == 9); // header, 7 packets, end

    DumpReceiver receiver;
    receiver.Reset(true);
    CHECK(receiver.Feed(messages[0]).event == Event::kStarted);
    for(std::size_t i = 1; i <= 7; ++i) {
        const auto result = receiver.Feed(messages[i]);
        CHECK(result.event == Event::kProgress);
        CHECK(result.reply && result.reply->type == HandshakeType::kAck
              && result.reply->packet == i - 1);
        CHECK(receiver.Feed(messages[i]).event == Event::kDuplicate);
    }
    CHECK(receiver.Feed(messages[8]).event == Event::kComplete);
    const DumpObject received = receiver.Take();
    CHECK(received.data == object.data && received.padding == object.padding);
    CHECK(received.raw == dump && received.version == kRequestVersion);
    CHECK(BuildDump(received) == dump);

    // Damaged once, then right again.
    Bytes damaged = messages[2];
    damaged[20] ^= 1;
    receiver.Reset(true);
    receiver.Feed(messages[0]);
    receiver.Feed(messages[1]);
    const auto nak = receiver.Feed(damaged);
    CHECK(nak.event == Event::kRepeat && nak.reply->type == HandshakeType::kNak
          && nak.reply->packet == 1);
    CHECK(receiver.Feed(messages[2]).event == Event::kProgress);
    // Damaged too often.
    for(int i = 0; i < DumpReceiver::kMaxRepeats; ++i)
        CHECK(receiver.Feed(damaged).event == Event::kRepeat);
    CHECK(receiver.Feed(damaged).event == Event::kFailed);
    CHECK(receiver.error() == DumpError::kChecksum && !receiver.active());

    const auto fail = [&](const std::vector<std::size_t>& order) {
        receiver.Reset();
        for(const std::size_t i : order)
            if(receiver.Feed(messages[i]).event == Event::kFailed)
                return receiver.error();
        return DumpError::kNone;
    };
    CHECK(fail({0, 1, 3}) == DumpError::kPacketOrder);
    CHECK(fail({0, 2}) == DumpError::kPacketOrder);
    CHECK(fail({0, 1, 2, 3, 8}) == DumpError::kIncomplete);
    CHECK(fail({0, 8}) == DumpError::kIncomplete);
    CHECK(fail({1, 2, 8}) == DumpError::kNone); // no header: nothing to fail
    CHECK(receiver.Feed(messages[0]).event == Event::kStarted);
    CHECK(receiver.Feed(messages[0]).interrupted);
    CHECK(receiver.Feed(BuildHandshake({0, HandshakeType::kCancel, 0})).event == Event::kFailed);

    // More data than announced, and absurd sizes.
    DumpHeader small;
    small.length = 100;
    receiver.Reset();
    receiver.Feed(BuildHeader(small));
    CHECK(receiver.Feed(messages[1]).event == Event::kFailed
          && receiver.error() == DumpError::kTooMuchData);
    small.length = DumpReceiver::kMaxObjectSize + 1;
    CHECK(receiver.Feed(BuildHeader(small)).event == Event::kFailed
          && receiver.error() == DumpError::kTooLarge);
    small.length = 0;
    CHECK(receiver.Feed(BuildHeader(small)).event == Event::kFailed);

    // Packet numbers wrap at 128.
    const DumpObject large = MakeObject("Bank", PatchBytes(20000, 3));
    receiver.Reset();
    Event last = Event::kIgnored;
    for(const Bytes& message : Split(BuildDump(large)))
        last = receiver.Feed(message).event;
    CHECK(last == Event::kComplete && receiver.Take().data == large.data);
}

void TestSyxFile() {
    Bytes file;
    for(int i = 0; i < 3; ++i)
        Join(file, BuildDump(MakeObject(StoredPatchName(1, i),
                                        MakePatch("Sound", static_cast<unsigned>(i)).bytes())));
    Join(file, Bytes{0xF0, 0x43, 0x01, 0xF7});
    const SyxContent good = ParseSyx(file);
    CHECK(good.objects.size() == 3 && good.problems.empty() && good.foreign_messages == 1);
    CHECK(good.objects[2].name == "PatchX B002");

    Bytes damaged = file;
    damaged[100] ^= 1; // a packet of the first object
    const SyxContent partly = ParseSyx(damaged);
    CHECK(partly.objects.size() == 2 && partly.problems.size() == 1);
    CHECK(partly.problems[0].starts_with("PatchX B000"));

    file.resize(file.size() - 40); // cut inside the last object
    const SyxContent cut = ParseSyx(file);
    CHECK(cut.objects.size() == 2 && !cut.problems.empty());
    CHECK(ParseSyx(Bytes{}).objects.empty());
    CHECK(ParseSyx(PatchBytes(50000, 99)).objects.empty()); // noise
}

void TestPatch() {
    CHECK(!Patch::FromBytes(Bytes(738)) && !Patch::FromBytes(Bytes(10)));
    const Bytes original = PatchBytes(kPatchSize + 5, 42);
    Patch patch = *Patch::FromBytes(original);
    CHECK(patch.bytes() == original); // unchanged, unknown bytes and surplus included

    // Setting one field changes its own bytes only.
    for(const Field& field : PatchFields()) {
        Patch changed = patch;
        for(const std::uint32_t value : {std::uint32_t{field.minimum}, std::uint32_t{field.maximum}}) {
            CHECK(changed.Set(field, value) && changed.Get(field) == value);
            for(std::size_t i = 0; i < original.size(); ++i)
                CHECK(changed.bytes()[i] == original[i]
                      || (i >= field.offset && i < field.offset + std::size_t{field.width}));
        }
        const Bytes before = changed.bytes();
        CHECK(!changed.Set(field, field.maximum + 1u) && changed.bytes() == before);
    }

    patch.SetName("Ab");
    CHECK(patch.Name() == "Ab");
    const unsigned word = patch.bytes()[78] | (patch.bytes()[79] << 8);
    CHECK(word == ((unsigned{'A'} << 7) | 'b'));
    patch.SetName("Sixteen letters!and more");
    CHECK(patch.Name() == "Sixteen letters!");

    const Patch old = *Patch::FromBytes(Bytes(kOldPatchSize));
    CHECK(old.layout() == PatchLayout::kOld);
    CHECK(old.Has(*FindField(54)) && !old.Has(*FindField(111)));
    CHECK(old.Get(*FindField(717)) == 0 && old.VintageName().empty());

    const Bytes upper = MakePatch("Up", 1).bytes(), lower = MakePatch("Low", 2).bytes();
    Bytes program = upper;
    Join(program, lower);
    Join(program, PatchBytes(kProgramDataSize + 3, 3));
    const auto parsed = Program::FromBytes(program);
    CHECK(parsed && parsed->upper.Name() == "Up" && parsed->lower.Name() == "Low");
    CHECK(parsed->rest.size() == 3 && parsed->ToBytes() == program);
    CHECK(!Program::FromBytes(ByteView(program).first(kProgramSize - 1)));

    CHECK(Classify(MakeObject("Current Program", program)) == ObjectKind::kProgram);
    CHECK(Classify(MakeObject("Current Program", Bytes(20))) == ObjectKind::kOther);
    CHECK(Classify(MakeObject("Lower Patch", lower)) == ObjectKind::kPatch);
    CHECK(Classify(MakeObject("Globals", Bytes(65))) == ObjectKind::kOther);
}

void TestFields() {
    std::set<std::size_t> used;
    std::set<int> addresses;
    for(const Field& field : PatchFields()) {
        for(std::size_t i = 0; i < field.width; ++i)
            CHECK(used.insert(field.offset + i).second);
        CHECK(field.offset + std::size_t{field.width} <= kPatchSize);
        CHECK(field.offset + std::size_t{field.width} <= 78 || field.offset >= 94); // the name
        CHECK(addresses.insert(field.nrpn.module * 128 + field.nrpn.index).second);
        CHECK(FindField(field.offset) == &field && FindField(field.nrpn) == &field);
        if(field.kind == FieldKind::kChoice)
            CHECK(field.names.size() == field.maximum + 1u);
        for(const std::uint32_t value : {std::uint32_t{field.minimum}, std::uint32_t{field.maximum},
                                         field.maximum + 1u})
            CHECK(!FormatValue(field, value).empty());
    }
    CHECK(used.size() > 150);
    CHECK(FormatValue(*FindField(54), 65535) == "100.0 %");
    CHECK(FormatValue(*FindField(48), 32768) == "0.0 %");
    CHECK(FormatValue(*FindField(48), 0) == "-100.0 %");
    CHECK(FormatValue(*FindField(113), 2) == "Off");
    CHECK(FormatValue(*FindField(108), 3) == "Osc 2 sync, Osc 2 F-Env");
    CHECK(FormatValue(*FindField(111), 9) == "9 ?");
    CHECK(FormatValue(*FindField(717), 128) == "C" && FormatValue(*FindField(717), 100) == "L28");
}

void TestNrpn() {
    const auto send = [](NrpnDecoder& decoder, const auto& messages) {
        std::optional<NrpnChange> last;
        for(const ShortMessage& m : messages)
            last = decoder.Feed(m[0], m[1], m[2]);
        return last;
    };
    for(const std::uint16_t value : std::initializer_list<std::uint16_t>{0, 1, 127, 128, 8192, 16383}) {
        NrpnDecoder decoder;
        const auto change = send(decoder, EncodeNrpn(3, {17, 5}, value));
        CHECK((change == NrpnChange{3, {17, 5}, value, true}));
    }
    NrpnDecoder decoder;
    send(decoder, EncodeNrpn(0, {5, 0}, 300));
    const auto coarse = decoder.Feed(0xB0, 6, 10); // still selected, high part only
    CHECK((coarse == NrpnChange{0, {5, 0}, 1280, false}));
    CHECK(!decoder.Feed(0xB1, 6, 10));             // other channel, nothing selected
    decoder.Feed(0xB0, 101, 0);                    // RPN: pitch bend range
    decoder.Feed(0xB0, 100, 0);
    CHECK(!decoder.Feed(0xB0, 6, 2) && !decoder.Feed(0xB0, 38, 0));
    decoder.Feed(0xB0, 99, 127);                   // "none" selected
    decoder.Feed(0xB0, 98, 127);
    CHECK(!decoder.Feed(0xB0, 6, 2));
    CHECK(!decoder.Feed(0x90, 60, 100));
    decoder.Feed(0xB0, 99, 5);
    decoder.Feed(0xB0, 98, 1);
    CHECK(!decoder.Feed(0xB0, 38, 9)); // low part without a high part
}

} // namespace

int main() {
    TestStream();
    TestPacking();
    TestMessages();
    TestReceiver();
    TestSyxFile();
    TestPatch();
    TestFields();
    TestNrpn();
    std::printf("herschel core: all tests passed\n");
}
