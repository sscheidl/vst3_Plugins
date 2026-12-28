// The reading session against a synth made of code. Opens no MIDI port.
#include "check.h"
#include "device_session.h"
#include "fake_transport.h"
#include "patch.h"
#include "synthetic.h"

#include <taureon/transports/winmm/WinmmTransport.hpp>

#include <functional>
#include <thread>

using namespace taureon::herschel;
using namespace taureon::herschel::synthetic;
using namespace taureon::herschel::testing;
using namespace std::chrono_literals;
namespace midi = taureon::midi;

namespace {

constexpr SessionTiming kFast{60ms, 5ms, 60ms, 100ms, 3};

void WaitFor(const std::function<bool()>& condition) {
    for(int i = 0; i < 2000; ++i) {
        if(condition())
            return;
        std::this_thread::sleep_for(1ms);
    }
    CHECK(!"timed out");
}

struct Rig {
    FakePorts ports;
    DeviceSession session{[this] { return std::make_unique<FakeTransport>(ports); }, kFast};

    void Connect() {
        session.Connect(Route(midi::MidiDirection::input), Route(midi::MidiDirection::output));
        WaitFor([&] { return session.status().state == LinkState::kConnected; });
    }
    void WaitIdle() {
        WaitFor([&] {
            const auto s = session.status();
            return s.state == LinkState::kConnected && s.message.find("open") == std::string::npos;
        });
    }
    int Requests() {
        int count = 0;
        for(const Bytes& message : ports.Sent())
            count += std::holds_alternative<DumpRequest>(ParseDumpMessage(message));
        return count;
    }
    // Nothing but requests and packet answers may ever leave.
    ~Rig() {
        for(const Bytes& message : ports.Sent())
            CHECK(IsReadOnlyMessage(message));
    }
};

DumpObject Upper(unsigned seed = 5) {
    return MakeObject("Upper Patch", MakePatch("Fake", seed).bytes());
}

bool IsRequest(const Bytes& message) {
    return std::holds_alternative<DumpRequest>(ParseDumpMessage(message));
}

void TestPlainRead() {
    Rig rig;
    rig.session.RefreshPorts();
    WaitFor([&] { return rig.session.ports().size() == 2; });
    rig.session.Read("Upper Patch"); // not connected yet
    WaitFor([&] { return rig.session.status().problem; });
    CHECK(rig.Requests() == 0);

    const DumpObject object = Upper();
    rig.ports.on_send = [&](const Bytes& message) {
        if(!IsRequest(message))
            return;
        rig.ports.Receive({0xF8});
        rig.ports.Receive({0x90, 60, 100});
        // As the engine may deliver it: cut without regard for message ends.
        const Bytes dump = BuildDump(object);
        for(std::size_t i = 0; i < dump.size(); i += 100)
            rig.ports.Receive(Bytes(dump.begin() + static_cast<std::ptrdiff_t>(i),
                                    dump.begin() + static_cast<std::ptrdiff_t>(
                                        std::min(i + 100, dump.size()))));
    };
    rig.Connect();
    const auto before = rig.session.revision();
    rig.session.Read("Upper Patch");
    rig.WaitIdle();
    CHECK(rig.session.revision() > before && !rig.session.status().problem);
    const auto received = rig.session.TakeReceived();
    CHECK(received.size() == 1 && received[0].object.data == object.data);
    CHECK(!received[0].unsolicited && rig.session.TakeReceived().empty());
    CHECK(rig.ports.Sent().size() == 1); // the first attempt sends no answers

    // An answer under another name is not lost, and the user hears of it.
    rig.session.Read("Lower Patch");
    WaitFor([&] { return rig.session.status().message.starts_with("Asked for"); });
    CHECK(rig.session.status().problem && rig.session.TakeReceived().size() == 1);
}

// A synth that sends the next packet only after an ACK: works from attempt two on.
void TestHandshakeRead() {
    Rig rig;
    const auto messages = Split(BuildDump(Upper()));
    std::size_t next = 0;
    bool damage = true;
    rig.ports.on_send = [&](const Bytes& message) {
        if(IsRequest(message)) {
            next = 0;
            rig.ports.Receive(messages[next++]);
            return;
        }
        const auto answer = std::get<Handshake>(ParseDumpMessage(message));
        if(answer.type == HandshakeType::kNak)
            rig.ports.Receive(messages[next - 1]);
        else if(answer.type == HandshakeType::kAck && next < messages.size()) {
            Bytes packet = messages[next++];
            if(next == 4 && std::exchange(damage, false))
                packet[30] ^= 1;
            rig.ports.Receive(packet);
        }
    };
    rig.Connect();
    rig.session.Read("Upper Patch");
    rig.WaitIdle();
    CHECK(!rig.session.status().problem && rig.session.TakeReceived().size() == 1);
    CHECK(rig.Requests() == 2 && !damage);
}

void TestFailures() {
    Rig rig;
    rig.ports.refuse_open = true;
    rig.session.Connect(Route(midi::MidiDirection::input), Route(midi::MidiDirection::output));
    WaitFor([&] { return rig.session.status().state == LinkState::kFailed; });
    CHECK(rig.session.status().problem);
    rig.ports.refuse_open = false;

    rig.Connect();
    rig.session.Read("Upper Patch"); // silence
    rig.WaitIdle();
    CHECK(rig.session.status().problem && rig.Requests() == 3);
    CHECK(rig.session.status().message.find("No answer") != std::string::npos);

    {   // every packet lost once: loss is reported, never a wrong patch
        const std::scoped_lock lock(rig.ports.mutex);
        rig.ports.on_send = [&](const Bytes& message) {
            if(!IsRequest(message))
                return;
            const auto messages = Split(BuildDump(Upper()));
            rig.ports.Receive(messages[0]);
            rig.ports.Receive(messages[1]);
            rig.ports.ReceiveLoss();
            rig.ports.Receive(messages[3]);
        };
    }
    rig.session.Read("Upper Patch");
    WaitFor([&] { return rig.session.status().message.find("lost") != std::string::npos; });
    CHECK(rig.session.status().data_losses == 3 && rig.session.TakeReceived().empty());

    {
        const std::scoped_lock lock(rig.ports.mutex);
        rig.ports.on_send = nullptr;
        rig.ports.refuse_send = true;
    }
    rig.session.Read("Lower Patch");
    WaitFor([&] { return rig.session.status().message.find("Sending") != std::string::npos; });

    rig.ports.RemovePort();
    WaitFor([&] { return rig.session.status().state == LinkState::kFailed; });
    CHECK(rig.ports.open_count == rig.ports.close_count);
}

void TestInterruptions() {
    {   // cancel, then another read
        Rig rig;
        rig.Connect();
        rig.session.Read("PatchX A000");
        WaitFor([&] { return rig.Requests() == 1; });
        rig.session.CancelRead();
        WaitFor([&] { return rig.session.status().message == "Reading stopped."; });
        rig.session.Read("PatchX A001");
        rig.session.Disconnect();
        WaitFor([&] { return rig.session.status().state == LinkState::kDisconnected; });
        CHECK(rig.ports.open_count == 1 && rig.ports.close_count == 1);
    }
    for(int i = 0; i < 20; ++i) { // destroyed in the middle of anything
        Rig rig;
        rig.Connect();
        std::atomic<bool> run{true};
        std::thread device([&] {
            while(run)
                rig.ports.Receive({0xF0, 0x01, 0x02});
        });
        rig.session.Read("Upper Patch");
        std::this_thread::sleep_for(std::chrono::milliseconds(i % 5));
        rig.session.Disconnect();
        rig.session.RefreshPorts();
        run = false;
        device.join();
    }
}

void TestUnsolicited() {
    Rig rig;
    rig.Connect();
    for(int i = 0; i < 3; ++i)
        rig.ports.Receive(BuildDump(
            MakeObject(StoredPatchName(2, i), MakePatch("Bank", static_cast<unsigned>(i)).bytes())));
    std::vector<ReceivedObject> all;
    WaitFor([&] {
        for(auto& object : rig.session.TakeReceived())
            all.push_back(std::move(object));
        return all.size() == 3;
    });
    CHECK(all[0].unsolicited && !all[0].continues && all[1].continues && all[2].continues);
    CHECK(all[2].object.name == "PatchX C002");
    CHECK(rig.ports.Sent().empty());
}

// The real backend is linked and can be created and destroyed. No port is listed or
// opened here.
void TestWinmmIsLinked() {
    DeviceSession session([] { return std::make_unique<midi::winmm::WinmmTransport>(); });
    CHECK(session.status().state == LinkState::kDisconnected);
    midi::winmm::WinmmTransport transport;
    CHECK(transport.state() == midi::TransportState::closed);
}

} // namespace

int main() {
    TestPlainRead();
    TestHandshakeRead();
    TestFailures();
    TestInterruptions();
    TestUnsolicited();
    TestWinmmIsLinked();
    std::printf("herschel session: all tests passed\n");
}
