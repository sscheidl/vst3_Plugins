#include "device_session.h"

#include <algorithm>
#include <utility>

namespace taureon::herschel {

DeviceSession::DeviceSession(TransportFactory factory, SessionTiming timing)
    : factory_(std::move(factory)), timing_(timing), thread_([this] { Run(); }) {}

DeviceSession::~DeviceSession() {
    {
        const std::scoped_lock lock(mutex_);
        stop_ = true;
        interrupt_ = true;
    }
    wake_.notify_all();
    thread_.join();
}

// --- Any thread --------------------------------------------------------------

void DeviceSession::Post(Order order, bool interrupts) {
    {
        const std::scoped_lock lock(mutex_);
        if(interrupts) {
            // Whatever waits in the queue is overtaken by this order.
            std::erase_if(orders_, [](const Order& o) { return o.kind == Order::Kind::kRead; });
            interrupt_ = true;
        }
        if(orders_.size() >= kMaxOrders)
            orders_.pop_front();
        orders_.push_back(std::move(order));
    }
    wake_.notify_all();
}

void DeviceSession::RefreshPorts() {
    Post({Order::Kind::kRefresh, {}, {}, {}}, false);
}

void DeviceSession::Connect(midi::MidiRouteIdentity input, midi::MidiRouteIdentity output) {
    Post({Order::Kind::kConnect, std::move(input), std::move(output), {}}, true);
}

void DeviceSession::Disconnect() {
    Post({Order::Kind::kDisconnect, {}, {}, {}}, true);
}

void DeviceSession::Read(std::string object_name) {
    Post({Order::Kind::kRead, {}, {}, std::move(object_name)}, true);
}

void DeviceSession::CancelRead() {
    {
        const std::scoped_lock lock(mutex_);
        std::erase_if(orders_, [](const Order& o) { return o.kind == Order::Kind::kRead; });
        interrupt_ = true;
    }
    wake_.notify_all();
}

SessionStatus DeviceSession::status() const {
    const std::scoped_lock lock(mutex_);
    return status_;
}

std::vector<midi::MidiEndpointDescriptor> DeviceSession::ports() const {
    const std::scoped_lock lock(mutex_);
    return ports_;
}

std::vector<ReceivedObject> DeviceSession::TakeReceived() {
    const std::scoped_lock lock(mutex_);
    return std::exchange(outbox_, {});
}

// --- The engine's thread -------------------------------------------------------

void DeviceSession::OnStreamEvent(const midi::MidiStreamEvent& event) {
    Incoming incoming;
    if(const auto* message = std::get_if<midi::NativeMidiMessage>(&event.payload)) {
        const auto* midi1 = std::get_if<midi::Midi1NativeMessage>(&message->data);
        if(!midi1 || midi1->bytes.empty() || midi1->bytes.front() >= 0xF8)
            return; // the clock runs all the time and is of no interest
        incoming.bytes = midi1->bytes;
    } else {
        incoming.loss = true;
    }
    {
        const std::scoped_lock lock(mutex_);
        if(!incoming.loss && inbox_bytes_ + incoming.bytes.size() > kMaxInboxBytes) {
            incoming.bytes.clear();
            incoming.loss = true;
        }
        if(incoming.loss) {
            ++status_.data_losses;
            if(!inbox_.empty() && inbox_.back().loss)
                return; // one mark is enough, so losses cannot fill the queue
        } else {
            ++status_.midi_messages;
        }
        inbox_bytes_ += incoming.bytes.size();
        inbox_.push_back(std::move(incoming));
    }
    wake_.notify_all();
}

// --- The session's thread ------------------------------------------------------

void DeviceSession::Changed() {
    revision_.fetch_add(1, std::memory_order_release);
}

void DeviceSession::SetStatus(LinkState state, std::string message, bool problem) {
    {
        const std::scoped_lock lock(mutex_);
        status_.state = state;
        status_.message = std::move(message);
        status_.problem = problem;
        status_.received = 0;
        status_.expected = 0;
    }
    Changed();
}

void DeviceSession::Run() {
    for(;;) {
        std::optional<Order> order;
        std::deque<Incoming> input;
        bool lost_port = false;
        {
            std::unique_lock lock(mutex_);
            wake_.wait(lock, [this] {
                return stop_ || !orders_.empty() || !inbox_.empty() || lost_port_;
            });
            if(stop_)
                break;
            interrupt_ = false;
            lost_port = std::exchange(lost_port_, false);
            input = std::exchange(inbox_, {});
            inbox_bytes_ = 0;
            if(!orders_.empty()) {
                order = std::move(orders_.front());
                orders_.pop_front();
            }
        }
        if(lost_port && transport_) {
            CloseNow();
            SetStatus(LinkState::kFailed, "The MIDI port went away. Connect again.", true);
        }
        ListenIdle(std::move(input));
        if(order)
            Execute(*order);
    }
    CloseNow();
}

void DeviceSession::Execute(const Order& order) {
    switch(order.kind) {
        case Order::Kind::kRefresh: RefreshNow(); break;
        case Order::Kind::kConnect: ConnectNow(order); break;
        case Order::Kind::kDisconnect:
            CloseNow();
            SetStatus(LinkState::kDisconnected, "Not connected.");
            break;
        case Order::Kind::kRead: ReadNow(order.name); break;
    }
}

void DeviceSession::RefreshNow() {
    // A transport of its own: listing ports must not disturb an open connection.
    const auto lister = factory_();
    auto found = lister->enumerate();
    if(!found) {
        SessionStatus now = status();
        SetStatus(now.state, "MIDI ports cannot be listed: " + found.error().message, true);
        return;
    }
    {
        const std::scoped_lock lock(mutex_);
        ports_ = std::move(found.value());
    }
    Changed();
}

void DeviceSession::ConnectNow(const Order& order) {
    CloseNow();
    SetStatus(LinkState::kConnecting, "Opening the MIDI ports …");
    transport_ = factory_();
    transport_->set_stream_event_handler(
        [this](const midi::MidiStreamEvent& event) { OnStreamEvent(event); });
    transport_->set_endpoint_change_handler([this](const midi::EndpointChange& change) {
        if(change.kind != midi::EndpointChangeKind::selected_route_unavailable)
            return;
        {
            const std::scoped_lock lock(mutex_);
            lost_port_ = true;
            interrupt_ = true;
        }
        wake_.notify_all();
    });
    midi::MidiConnectionRequest request;
    request.receive_route = order.input;
    request.transmit_route = order.output;
    const auto opened = transport_->open(request);
    if(!opened) {
        const std::string reason = opened.error().message;
        CloseNow();
        SetStatus(LinkState::kFailed,
                  "The MIDI ports cannot be opened. Another program may be using them. ("
                      + reason + ")",
                  true);
        return;
    }
    SetStatus(LinkState::kConnected, "Ports open. Now read a patch.");
}

void DeviceSession::CloseNow() {
    if(transport_) {
        (void)transport_->close();
        // Destroying it guarantees that no handler runs any more, also if close() failed.
        transport_.reset();
    }
    const std::scoped_lock lock(mutex_);
    inbox_.clear();
    inbox_bytes_ = 0;
    lost_port_ = false;
    status_.midi_messages = 0;
    status_.data_losses = 0;
    stream_.Reset();
    idle_receiver_.Reset();
    last_unsolicited_.reset();
}

std::deque<DeviceSession::Incoming> DeviceSession::WaitForInput(Clock::time_point deadline) {
    std::unique_lock lock(mutex_);
    wake_.wait_until(lock, deadline, [this] { return interrupt_ || !inbox_.empty(); });
    inbox_bytes_ = 0;
    return std::exchange(inbox_, {});
}

bool DeviceSession::Send(const Bytes& message) {
    if(!IsReadOnlyMessage(message)) {
        attempt_problem_ = "Refused to send a message that is not read-only.";
        return false;
    }
    midi::NativeMidiMessage native;
    native.backend = transport_->backend();
    native.data = midi::Midi1NativeMessage{message};
    const auto sent = transport_->send(native);
    if(!sent)
        attempt_problem_ = "Sending failed: " + sent.error().message;
    return sent.has_value();
}

bool DeviceSession::WaitForQuiet() {
    const auto limit = Clock::now() + timing_.settle;
    for(;;) {
        const auto quiet_until = std::min(Clock::now() + timing_.quiet, limit);
        const auto input = WaitForInput(quiet_until);
        {
            const std::scoped_lock lock(mutex_);
            if(interrupt_)
                return false;
        }
        const bool sysex_running = std::ranges::any_of(input, [](const Incoming& i) {
            return i.loss || (!i.bytes.empty() && (i.bytes.front() == 0xF0 || i.bytes.front() < 0x80));
        });
        if((input.empty() && Clock::now() >= quiet_until) || Clock::now() >= limit)
            return true;
        if(!input.empty() && !sysex_running)
            return true; // someone plays; that does not disturb a dump
    }
}

void DeviceSession::ReadNow(const std::string& name) {
    if(!transport_) {
        SetStatus(LinkState::kDisconnected, "Not connected. Choose the ports and connect first.",
                  true);
        return;
    }
    for(int attempt = 1; attempt <= timing_.attempts; ++attempt) {
        SetStatus(LinkState::kReading,
                  "Reading \"" + name + "\""
                      + (attempt > 1 ? ", attempt " + std::to_string(attempt) : std::string())
                      + " …");
        // The first attempt only listens: a UB-Xa was seen to send without answers. The
        // others answer every packet, in case a firmware insists on it.
        switch(Attempt(name, attempt > 1)) {
            case Outcome::kDone: return;
            case Outcome::kStopped: {
                const std::scoped_lock lock(mutex_);
                if(stop_ || lost_port_)
                    return; // Run() goes on from there
            }
                SetStatus(LinkState::kConnected, "Reading stopped.");
                return;
            case Outcome::kRetry: break;
        }
    }
    SetStatus(LinkState::kConnected, "\"" + name + "\" was not read. " + attempt_problem_, true);
}

DeviceSession::Outcome DeviceSession::Attempt(const std::string& name, bool answer) {
    if(!WaitForQuiet())
        return Outcome::kStopped;
    stream_.Reset();
    idle_receiver_.Reset();
    last_unsolicited_.reset();
    DumpReceiver receiver;
    receiver.Reset(answer);

    if(!Send(BuildRequest({kModelDesktop, kDeviceAll, name, kRequestVersion})))
        return Outcome::kRetry;

    bool heard_anything = false;
    auto deadline = Clock::now() + timing_.reply;
    for(;;) {
        auto input = WaitForInput(deadline);
        {
            const std::scoped_lock lock(mutex_);
            if(interrupt_)
                break;
        }
        std::optional<Outcome> outcome;
        for(const Incoming& incoming : input) {
            if(incoming.loss) {
                stream_.Reset();
                attempt_problem_ = "MIDI data was lost on the way.";
                if(receiver.active())
                    outcome = Outcome::kRetry;
                continue;
            }
            heard_anything = true;
            stream_.Feed(incoming.bytes, [&](ByteView message) {
                if(outcome)
                    return;
                const auto result = receiver.Feed(message);
                if(result.event == DumpReceiver::Event::kIgnored)
                    return;
                deadline = Clock::now() + timing_.reply;
                if(result.event == DumpReceiver::Event::kFailed) {
                    attempt_problem_ = std::string("The answer was damaged: ")
                                       + ToString(receiver.error()) + ".";
                    outcome = Outcome::kRetry;
                }
                if(answer && result.reply && !Send(BuildHandshake(*result.reply)))
                    outcome = Outcome::kRetry;
                if(result.event == DumpReceiver::Event::kComplete) {
                    DumpObject object = receiver.Take();
                    // An answer under another name is shown all the same, and said so:
                    // how the UB-Xa D names its answers has not been seen yet.
                    const bool as_asked = object.name == name;
                    const std::string text =
                        (as_asked ? "Read \"" + object.name + "\", "
                                  : "Asked for \"" + name + "\", the synth sent \"" + object.name
                                        + "\", ")
                        + std::to_string(object.data.size()) + " bytes.";
                    Publish(std::move(object), false);
                    SetStatus(LinkState::kConnected, text, !as_asked);
                    outcome = Outcome::kDone;
                    return;
                }
                {
                    const std::scoped_lock lock(mutex_);
                    status_.received = static_cast<std::uint32_t>(
                        std::min<std::size_t>(receiver.received_size(), receiver.expected_size()));
                    status_.expected = receiver.expected_size();
                }
                Changed();
            });
            if(outcome)
                break;
        }
        if(outcome)
            return *outcome;
        if(Clock::now() >= deadline) {
            if(receiver.active())
                attempt_problem_ = "The answer stopped in the middle.";
            else if(heard_anything)
                attempt_problem_ =
                    "MIDI arrives from the input, but no answer. Check the MIDI output.";
            else
                attempt_problem_ = "No answer. Check cable, ports and that the synth is on.";
            return Outcome::kRetry;
        }
    }
    // Stopped in the middle: tell the synth, if we were talking to it at all.
    if(receiver.active() && answer)
        (void)Send(BuildHandshake({kDeviceAll, HandshakeType::kCancel, 0}));
    return Outcome::kStopped;
}

void DeviceSession::ListenIdle(std::deque<Incoming> input) {
    if(!transport_)
        return;
    for(const Incoming& incoming : input) {
        if(incoming.loss) {
            stream_.Reset();
            continue;
        }
        stream_.Feed(incoming.bytes, [this](ByteView message) {
            const auto result = idle_receiver_.Feed(message);
            if(result.event == DumpReceiver::Event::kFailed) {
                SetStatus(LinkState::kConnected,
                          std::string("The synth sent a dump, but it was damaged: ")
                              + ToString(idle_receiver_.error()) + ".",
                          true);
            } else if(result.event == DumpReceiver::Event::kComplete) {
                DumpObject object = idle_receiver_.Take();
                const std::string text = "The synth sent \"" + object.name + "\", "
                                         + std::to_string(object.data.size()) + " bytes.";
                Publish(std::move(object), true);
                SetStatus(LinkState::kConnected, text);
            }
        });
    }
}

void DeviceSession::Publish(DumpObject object, bool unsolicited) {
    const auto now = Clock::now();
    ReceivedObject received{std::move(object), unsolicited, false};
    if(unsolicited) {
        received.continues = last_unsolicited_ && now - *last_unsolicited_ < timing_.series;
        last_unsolicited_ = now;
    }
    {
        const std::scoped_lock lock(mutex_);
        if(outbox_.size() < kMaxOutbox)
            outbox_.push_back(std::move(received));
    }
    Changed();
}

} // namespace taureon::herschel
