#pragma once

#include "editor.h"
#include "model.h"

#include "public.sdk/source/vst/vsteditcontroller.h"

#include <memory>
#include <vector>

namespace taureon::herschel {

// Owns the connection to the synth and the shown patch, and creates the window.
class Controller : public Steinberg::Vst::EditController {
  public:
    // The tests pass a transport that touches no MIDI port.
    explicit Controller(DeviceSession::TransportFactory factory = {});

    static Steinberg::FUnknown* createInstance(void*) {
        return static_cast<Steinberg::Vst::IEditController*>(new Controller());
    }

    Steinberg::tresult PLUGIN_API initialize(Steinberg::FUnknown* context) SMTG_OVERRIDE;
    Steinberg::tresult PLUGIN_API terminate() SMTG_OVERRIDE;
    Steinberg::tresult PLUGIN_API setComponentState(Steinberg::IBStream* state) SMTG_OVERRIDE;
    Steinberg::tresult PLUGIN_API setState(Steinberg::IBStream* state) SMTG_OVERRIDE;
    Steinberg::tresult PLUGIN_API getState(Steinberg::IBStream* state) SMTG_OVERRIDE;
    Steinberg::tresult PLUGIN_API setParamNormalized(Steinberg::Vst::ParamID tag,
                                                     Steinberg::Vst::ParamValue value) SMTG_OVERRIDE;
    Steinberg::tresult PLUGIN_API notify(Steinberg::Vst::IMessage* message) SMTG_OVERRIDE;
    Steinberg::IPlugView* PLUGIN_API createView(Steinberg::FIDString name) SMTG_OVERRIDE;
    void editorAttached(Steinberg::Vst::EditorView* editor) SMTG_OVERRIDE;
    void editorRemoved(Steinberg::Vst::EditorView* editor) SMTG_OVERRIDE;
    void editorDestroyed(Steinberg::Vst::EditorView* editor) SMTG_OVERRIDE;

    Model* model() { return model_.get(); }
    const AudioStatus& audio() const { return audio_; }
    // Called by the windows' timers.
    void Tick();
    void QueryAudio();
    void SelectAudio(const std::string& id, const std::string& name, int first_channel);
    void PatchChanged();
    double zoom() const { return zoom_; }
    void SetZoom(double zoom) { zoom_ = zoom; }

  private:
    struct OpenEditor {
        Steinberg::Vst::EditorView* view;
        Editor* editor;
    };
    void Refresh(unsigned changes);

    const DeviceSession::TransportFactory factory_;
    std::unique_ptr<Model> model_;
    AudioStatus audio_;
    double zoom_ = 1.0;
    std::vector<OpenEditor> editors_; // not owned
};

} // namespace taureon::herschel
