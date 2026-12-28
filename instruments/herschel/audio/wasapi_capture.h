#pragma once

#include "return_queue.h"

#include <atomic>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace taureon::herschel {

struct CaptureDevice {
    std::string id; // Windows endpoint id, stable across restarts
    std::string name;
    std::uint32_t channels = 0;
    std::uint32_t sample_rate = 0;
};

// Lists the recording devices without opening one. Not for the audio thread.
std::vector<CaptureDevice> ListCaptureDevices();

// Records from one Windows device in shared mode and fills a ReturnQueue. Start and
// Stop belong to one control thread; everything else happens on a thread of its own.
class WasapiCapture {
  public:
    enum class State { kOff, kStarting, kRunning, kFailed };
    struct Status {
        State state = State::kOff;
        std::string message;
    };

    explicit WasapiCapture(ReturnQueue& queue) : queue_(queue) {}
    ~WasapiCapture() { Stop(); }
    WasapiCapture(const WasapiCapture&) = delete;
    WasapiCapture& operator=(const WasapiCapture&) = delete;

    // `first_channel` counts from 0. The device has to run at `sample_rate`; nothing is
    // converted, a difference is reported.
    void Start(const std::string& device_id, std::uint32_t first_channel, double sample_rate,
               std::uint32_t target_fill);
    void Stop();

    Status status() const;

  private:
    void Run(std::wstring device_id, std::uint32_t first_channel, double sample_rate);
    void SetStatus(State state, std::string message);

    ReturnQueue& queue_;
    mutable std::mutex mutex_;
    Status status_; // guarded by mutex_
    void* stop_event_ = nullptr;
    std::thread thread_;
};

} // namespace taureon::herschel
