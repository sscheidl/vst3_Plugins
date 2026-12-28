#pragma once

#include "parameters.h"
#include "return_queue.h"
#include "wasapi_capture.h"

#include "public.sdk/source/vst/vstaudioeffect.h"

#include <atomic>
#include <string>

namespace taureon::herschel {

// The audio side. It plays what arrives at its host input and, if a Windows recording
// device is chosen, what that device records. It has nothing to do with the MIDI
// connection, which belongs to the controller.
class Processor : public Steinberg::Vst::AudioEffect {
  public:
    Processor();

    static Steinberg::FUnknown* createInstance(void*) {
        return static_cast<Steinberg::Vst::IAudioProcessor*>(new Processor());
    }

    Steinberg::tresult PLUGIN_API initialize(Steinberg::FUnknown* context) SMTG_OVERRIDE;
    Steinberg::tresult PLUGIN_API terminate() SMTG_OVERRIDE;
    Steinberg::tresult PLUGIN_API setBusArrangements(Steinberg::Vst::SpeakerArrangement* inputs,
                                                     Steinberg::int32 numIns,
                                                     Steinberg::Vst::SpeakerArrangement* outputs,
                                                     Steinberg::int32 numOuts) SMTG_OVERRIDE;
    Steinberg::tresult PLUGIN_API setActive(Steinberg::TBool state) SMTG_OVERRIDE;
    Steinberg::uint32 PLUGIN_API getLatencySamples() SMTG_OVERRIDE;
    Steinberg::tresult PLUGIN_API process(Steinberg::Vst::ProcessData& data) SMTG_OVERRIDE;
    Steinberg::tresult PLUGIN_API setState(Steinberg::IBStream* state) SMTG_OVERRIDE;
    Steinberg::tresult PLUGIN_API getState(Steinberg::IBStream* state) SMTG_OVERRIDE;
    Steinberg::tresult PLUGIN_API notify(Steinberg::Vst::IMessage* message) SMTG_OVERRIDE;

    ReturnQueue& QueueForTests() { return queue_; }

  private:
    struct Source {
        std::string id; // empty: no Windows device
        std::string name;
        Steinberg::int32 first_channel = 0;
    };

    void RestartCapture();
    void SendStatus();

    ReturnQueue queue_;
    WasapiCapture capture_{queue_};
    Source source_;       // UI thread
    bool active_ = false; // UI thread
    std::atomic<double> level_{kDefaultLevel};

    float gain_ = 1.0f; // audio thread
};

} // namespace taureon::herschel
