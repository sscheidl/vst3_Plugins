#pragma once

#include "dump_receiver.h"

#include <taureon/transports/IMidiTransport.hpp>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

namespace taureon::herschel {

enum class LinkState {
    kDisconnected,
    kConnecting,
    kConnected, // ports open; says nothing about whether the synth answers
    kReading,
    kFailed,    // a port could not be opened or went away
};

struct SessionStatus {
    LinkState state = LinkState::kDisconnected;
    std::string message;
    bool problem = false; // the message reports a failure
    std::uint32_t received = 0; // bytes of the object being read
    std::uint32_t expected = 0;
    std::uint64_t midi_messages = 0; // any reception since connecting
    std::uint64_t data_losses = 0;   // reported by the MIDI engine
};

struct ReceivedObject {
    DumpObject object;
    // Sent by the synth on its own, for example from its data dump menu.
    bool unsolicited = false;
    // Belongs to the same series as the object before (a bank dump).
    bool continues = false;
};

struct SessionTiming {
    std::chrono::milliseconds reply{2000};   // without any accepted packet
    std::chrono::milliseconds quiet{200};    // silence before a request
    std::chrono::milliseconds settle{3000};  // longest wait for that silence
    std::chrono::milliseconds series{2000};  // longest gap inside a bank dump
    int attempts = 3;
};

// The connection to the synth. All MIDI work happens on the session's own thread on top
// of the TAUREON MIDI Engine; the methods here only hand over orders and copy results.
//
// It only ever sends dump requests and packet answers. Send() refuses anything else, so
// this version cannot change what the synth has stored.
class DeviceSession {
  public:
    using TransportFactory = std::function<std::unique_ptr<midi::IMidiTransport>()>;

    explicit DeviceSession(TransportFactory factory, SessionTiming timing = {});
    ~DeviceSession(); // stops reading, closes the ports and joins the thread
    DeviceSession(const DeviceSession&) = delete;
    DeviceSession& operator=(const DeviceSession&) = delete;

    void RefreshPorts();
    void Connect(midi::MidiRouteIdentity input, midi::MidiRouteIdentity output);
    void Disconnect();
    // Reads one object by its name, for example "Upper Patch" or "PatchX A000".
    void Read(std::string object_name);
    void CancelRead();

    // Grows with every change of the status, the ports or the received objects.
    std::uint64_t revision() const { return revision_.load(std::memory_order_acquire); }
    SessionStatus status() const;
    std::vector<midi::MidiEndpointDescriptor> ports() const;
    std::vector<ReceivedObject> TakeReceived();

    static constexpr std::size_t kMaxInboxBytes = 1024 * 1024;
    static constexpr std::size_t kMaxOrders = 16;
    static constexpr std::size_t kMaxOutbox = 1024;

  private:
    using Clock = std::chrono::steady_clock;

    struct Order {
        enum class Kind { kRefresh, kConnect, kDisconnect, kRead } kind;
        midi::MidiRouteIdentity input;
        midi::MidiRouteIdentity output;
        std::string name;
    };
    struct Incoming {
        Bytes bytes;
        bool loss = false;
    };
    enum class Outcome { kDone, kRetry, kStopped };

    void Post(Order order, bool interrupts);
    void OnStreamEvent(const midi::MidiStreamEvent& event); // on the engine's thread

    void Run();
    void Execute(const Order& order);
    void RefreshNow();
    void ConnectNow(const Order& order);
    void CloseNow();
    void ReadNow(const std::string& name);
    Outcome Attempt(const std::string& name, bool answer);
    bool WaitForQuiet();
    bool Send(const Bytes& message);
    std::deque<Incoming> WaitForInput(Clock::time_point deadline);
    void ListenIdle(std::deque<Incoming> input);
    void Publish(DumpObject object, bool unsolicited);
    void SetStatus(LinkState state, std::string message, bool problem = false);
    void Changed();

    const TransportFactory factory_;
    const SessionTiming timing_;

    mutable std::mutex mutex_;
    std::condition_variable wake_;
    // Guarded by mutex_.
    std::deque<Order> orders_;
    std::deque<Incoming> inbox_;
    std::size_t inbox_bytes_ = 0;
    bool stop_ = false;
    bool interrupt_ = false;
    bool lost_port_ = false;
    SessionStatus status_;
    std::vector<midi::MidiEndpointDescriptor> ports_;
    std::vector<ReceivedObject> outbox_;

    std::atomic<std::uint64_t> revision_{1};

    // Used by the session's thread only.
    std::unique_ptr<midi::IMidiTransport> transport_;
    SysexStream stream_;
    DumpReceiver idle_receiver_;
    std::optional<Clock::time_point> last_unsolicited_;
    std::string attempt_problem_;

    std::thread thread_; // last: starts when everything above exists
};

} // namespace taureon::herschel
