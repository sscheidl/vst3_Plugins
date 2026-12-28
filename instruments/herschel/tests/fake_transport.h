#pragma once

#include "sysex_stream.h"

#include <taureon/transports/IMidiTransport.hpp>

#include <functional>
#include <mutex>
#include <vector>

namespace taureon::herschel::testing {

// What the test and all transports of one session share. No MIDI port is ever touched.
struct FakePorts {
    std::mutex mutex;
    std::vector<Bytes> sent;
    midi::MidiStreamEventHandler stream;
    midi::EndpointChangeHandler endpoint;
    // Called for every sent message, outside the lock, on the session's thread.
    std::function<void(const Bytes&)> on_send;
    bool refuse_open = false;
    bool refuse_send = false;
    int open_count = 0;
    int close_count = 0;

    void Receive(Bytes bytes) {
        midi::NativeMidiMessage message;
        message.backend = midi::MidiBackend::external;
        message.data = midi::Midi1NativeMessage{std::move(bytes)};
        Deliver({0, message});
    }
    void ReceiveLoss() { Deliver({0, midi::MidiDataLossEvent{}}); }
    void RemovePort() {
        midi::EndpointChangeHandler handler;
        {
            const std::scoped_lock lock(mutex);
            handler = endpoint;
        }
        if(handler)
            handler({midi::EndpointChangeKind::selected_route_unavailable, {}, {}});
    }
    std::vector<Bytes> Sent() {
        const std::scoped_lock lock(mutex);
        return sent;
    }

  private:
    void Deliver(const midi::MidiStreamEvent& event) {
        // Held during the call, so that clearing the handler waits for it, which is
        // what the WinMM transport guarantees for close().
        const std::scoped_lock lock(mutex);
        if(stream)
            stream(event);
    }
};

inline midi::MidiRouteIdentity Route(midi::MidiDirection direction) {
    return {midi::MidiBackend::external, direction,
            midi::ExternalRouteIdentity{"fake", "synth"}};
}

class FakeTransport final : public midi::IMidiTransport {
  public:
    explicit FakeTransport(FakePorts& ports) : ports_(ports) {}
    ~FakeTransport() override { (void)close(); }

    midi::MidiBackend backend() const noexcept override { return midi::MidiBackend::external; }
    midi::MidiTransportCapabilities capabilities() const noexcept override { return {}; }
    midi::MidiTransportDiagnostics diagnostics() const noexcept override { return {}; }
    midi::TransportState state() const noexcept override {
        return open_ ? midi::TransportState::open : midi::TransportState::closed;
    }
    midi::Result<std::vector<midi::MidiEndpointDescriptor>> enumerate() override {
        std::vector<midi::MidiEndpointDescriptor> found(2);
        found[0].identity = Route(midi::MidiDirection::input);
        found[0].display_name = "Synth in";
        found[1].identity = Route(midi::MidiDirection::output);
        found[1].display_name = "Synth out";
        return midi::Result<std::vector<midi::MidiEndpointDescriptor>>::success(found);
    }
    midi::Result<void> open(const midi::MidiConnectionRequest&) override {
        const std::scoped_lock lock(ports_.mutex);
        if(ports_.refuse_open)
            return Failure("in use");
        ports_.stream = stream_;
        ports_.endpoint = endpoint_;
        ++ports_.open_count;
        open_ = true;
        return midi::Result<void>::success();
    }
    midi::Result<void> close() override {
        const std::scoped_lock lock(ports_.mutex);
        if(open_) {
            ports_.stream = nullptr;
            ports_.endpoint = nullptr;
            ++ports_.close_count;
        }
        open_ = false;
        return midi::Result<void>::success();
    }
    midi::Result<void> send(const midi::NativeMidiMessage& message) override {
        const Bytes bytes = std::get<midi::Midi1NativeMessage>(message.data).bytes;
        std::function<void(const Bytes&)> action;
        {
            const std::scoped_lock lock(ports_.mutex);
            if(!open_ || ports_.refuse_send)
                return Failure("not possible");
            ports_.sent.push_back(bytes);
            action = ports_.on_send;
        }
        if(action)
            action(bytes);
        return midi::Result<void>::success();
    }
    void set_message_handler(midi::MidiMessageHandler) override {}
    void set_stream_event_handler(midi::MidiStreamEventHandler handler) override {
        stream_ = std::move(handler);
    }
    void set_endpoint_change_handler(midi::EndpointChangeHandler handler) override {
        endpoint_ = std::move(handler);
    }

  private:
    static midi::Result<void> Failure(const char* text) {
        return midi::Result<void>::failure({midi::MidiErrorCode::open_failure, text, {}, {}});
    }

    FakePorts& ports_;
    bool open_ = false;
    midi::MidiStreamEventHandler stream_;
    midi::EndpointChangeHandler endpoint_;
};

} // namespace taureon::herschel::testing
