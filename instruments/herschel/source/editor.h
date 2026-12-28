#pragma once

#include "wasapi_capture.h"

#include "pluginterfaces/gui/iplugviewcontentscalesupport.h"
#include "public.sdk/source/vst/vstguieditor.h"
#include "vstgui/lib/controls/icontrollistener.h"

#include <chrono>
#include <memory>
#include <string>
#include <vector>

namespace VSTGUI {
class CSlider;
} // namespace VSTGUI

namespace taureon::herschel {

class BarView;
class Button;
class ChoiceField;
class Controller;
class ParameterView;
class TextView;

constexpr double kEditorWidth = 1240;
constexpr double kEditorHeight = 800;
constexpr double kMinEditorZoom = 0.5;
constexpr double kMaxEditorZoom = 2.0;

inline double ClampEditorZoom(double zoom) {
    return zoom >= kMinEditorZoom ? (zoom <= kMaxEditorZoom ? zoom : kMaxEditorZoom)
                                  : kMinEditorZoom; // NaN becomes the minimum
}

// What the processor reports about the audio that passes through.
struct AudioStatus {
    std::string id; // empty: no Windows device chosen
    std::string name;
    std::string text;
    int first_channel = 0;
    bool running = false;
    bool failed = false;
    long long gaps = 0;
    long long latency = 0;
    double peak = 0.0;
};

// The plug-in window. Shows the model's state and passes clicks on to it. The layout is
// fixed and scales as a whole.
class Editor : public Steinberg::Vst::VSTGUIEditor,
               public VSTGUI::IControlListener,
               public Steinberg::IPlugViewContentScaleSupport {
  public:
    explicit Editor(Controller& controller);
    ~Editor() override;

    void Refresh(unsigned changes);
    void ShowAudio(const AudioStatus& audio);
    void ShowLevel(double normalized);
    void ApplyZoom(double zoom);

    bool PLUGIN_API open(void* parent, const VSTGUI::PlatformType& platformType) SMTG_OVERRIDE;
    void PLUGIN_API close() SMTG_OVERRIDE;
    void valueChanged(VSTGUI::CControl* control) SMTG_OVERRIDE;
    void controlBeginEdit(VSTGUI::CControl* control) SMTG_OVERRIDE;
    void controlEndEdit(VSTGUI::CControl* control) SMTG_OVERRIDE;
    VSTGUI::CMessageResult notify(VSTGUI::CBaseObject* sender, const char* message) SMTG_OVERRIDE;
    Steinberg::tresult PLUGIN_API onSize(Steinberg::ViewRect* newSize) SMTG_OVERRIDE;
    Steinberg::tresult PLUGIN_API canResize() SMTG_OVERRIDE;
    Steinberg::tresult PLUGIN_API checkSizeConstraint(Steinberg::ViewRect* size) SMTG_OVERRIDE;
    Steinberg::tresult PLUGIN_API setContentScaleFactor(ScaleFactor factor) SMTG_OVERRIDE;

    DELEGATE_REFCOUNT(VSTGUIEditor)
    Steinberg::tresult PLUGIN_API queryInterface(const Steinberg::TUID _iid,
                                                 void** obj) SMTG_OVERRIDE;

    // What the window says at the moment; for the tests.
    std::string PatchNameText() const;
    std::string StatusText() const;

  private:
    void BuildHeader();
    void BuildConnection();
    void BuildDisplay();
    void BuildAudio();
    void ShowStatus();
    void ShowPatch();
    void SetSlot(int bank, int number);
    void LoadFile();
    void SaveFile(bool all);
    void RunFileDialog(bool save, std::string title, std::string proposal,
                       std::function<void(const std::string& path)> chosen);
    Steinberg::ViewRect WantedSize() const;
    void LayOut(Steinberg::int32 width, Steinberg::int32 height);

    Controller& owner_; // the base class holds a reference to it
    double scale_ = 1.0;
    // Tells callbacks of menus and dialogs whether the window still exists.
    std::shared_ptr<bool> alive_;
    bool dialog_open_ = false;
    int bank_ = 0;
    int number_ = 0;
    std::chrono::steady_clock::time_point last_audio_query_{};
    std::vector<CaptureDevice> devices_; // as last listed in the menu

    // Owned by the frame.
    ChoiceField* input_ = nullptr;
    ChoiceField* output_ = nullptr;
    Button* connect_ = nullptr;
    TextView* status_ = nullptr;
    TextView* name_ = nullptr;
    TextView* details_ = nullptr;
    BarView* progress_ = nullptr;
    ChoiceField* entries_ = nullptr;
    ChoiceField* slot_bank_ = nullptr;
    ChoiceField* slot_number_ = nullptr;
    std::vector<Button*> read_buttons_;
    Button* save_ = nullptr;
    Button* save_all_ = nullptr;
    ParameterView* parameters_ = nullptr;
    ChoiceField* audio_device_ = nullptr;
    ChoiceField* audio_channels_ = nullptr;
    VSTGUI::CSlider* level_ = nullptr;
    TextView* level_text_ = nullptr;
    BarView* meter_ = nullptr;
    TextView* audio_text_ = nullptr;
};

} // namespace taureon::herschel
