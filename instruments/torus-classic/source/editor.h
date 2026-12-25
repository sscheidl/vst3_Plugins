#pragma once

#include "view_layout.h"

#include "pluginterfaces/gui/iplugviewcontentscalesupport.h"
#include "public.sdk/source/vst/vstguieditor.h"
#include "vstgui/lib/controls/icontrollistener.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <functional>
#include <vector>

namespace VSTGUI {
class CKnob;
class CTextLabel;
} // namespace VSTGUI

namespace torus_classic {

class ChoiceSelector;
class KeyboardView;
class LockButton;
class ModelSelector;
class ModKnob;
class ModRing;
class ToggleButton;

// Window size at zoom 1 on a display without scaling: title, model selector
// and knobs, and below them the keyboard when it is shown.
constexpr double kEditorWidth = 660;
constexpr double kEditorTopHeight = 250;
constexpr double kKeyboardSectionHeight = 86;
// The window shows one page at a time: the engine (the instrument's own
// controls) or the modulation (its sources). Both have the same size.
constexpr int kEditorPageEngine = 0;
constexpr int kEditorPageModulation = 1;
constexpr int kEditorPageCount = 2;
// Limits of the window zoom the user can choose by resizing.
constexpr double kMinEditorZoom = 0.5;
constexpr double kMaxEditorZoom = 2.0;

inline double ClampEditorZoom(double zoom) {
    return zoom >= kMinEditorZoom ? (zoom <= kMaxEditorZoom ? zoom : kMaxEditorZoom)
                                  : kMinEditorZoom; // NaN becomes the minimum
}

inline double EditorBaseHeight(bool keyboard) {
    return kEditorTopHeight + (keyboard ? kKeyboardSectionHeight : 0.0);
}

struct EditorSize {
    int width;
    int height;
};

// Window size in pixels. `total` is the user's zoom times the display scale.
inline EditorSize EditorSizeFor(double total, bool keyboard) {
    return {static_cast<int>(std::lround(kEditorWidth * total)),
            static_cast<int>(std::lround(EditorBaseHeight(keyboard) * total))};
}

// The zoom a window of this size stands for: the largest that fits into it.
inline double EditorZoomForSize(int width, int height, double scale, bool keyboard) {
    return ClampEditorZoom(
        std::min(width / kEditorWidth, height / EditorBaseHeight(keyboard)) / scale);
}

// The size the host may use when the user drags the window from `current`
// towards `asked`. Keeps the aspect ratio and the zoom limits.
//
// An edge drag changes one dimension; the other follows it, so the edge stays
// under the mouse. A corner drag (`corner`) takes the allowed size nearest to
// the asked one, which depends on the mouse position alone.
inline EditorSize ConstrainEditorSize(EditorSize asked, EditorSize current, double scale,
                                      bool keyboard, bool corner) {
    const double width = kEditorWidth;
    const double height = EditorBaseHeight(keyboard);
    double total = asked.width / width;
    if(corner)
        total = (asked.width * width + asked.height * height) / (width * width + height * height);
    else if(asked.width == current.width && asked.height != current.height)
        total = asked.height / height;
    return EditorSizeFor(scale * ClampEditorZoom(total / scale), keyboard);
}

// Tells edge drags from corner drags across the requests of one drag: once a
// drag has moved both dimensions, it stays a corner drag until it ends.
class DragConstraint {
  public:
    using Clock = std::chrono::steady_clock;
    // A pause this long between two requests starts a new drag.
    static constexpr auto kNewDragPause = std::chrono::milliseconds(250);

    EditorSize Apply(EditorSize asked, EditorSize current, double scale, bool keyboard,
                     Clock::time_point now) {
        if(now - last_ > kNewDragPause)
            corner_ = false;
        last_ = now;
        if(asked.width != current.width && asked.height != current.height)
            corner_ = true;
        return ConstrainEditorSize(asked, current, scale, keyboard, corner_);
    }

  private:
    bool corner_ = false;
    Clock::time_point last_{};
};

// What the window remembers between sessions; saved with the project.
struct EditorSettings {
    double zoom = 1.0;
    bool keyboard = true;
    int transpose = kKeyboardDefaultTranspose; // of the keyboard, in semitones
    int page = kEditorPageEngine;
};

// How the window talks back to the controller.
struct EditorCallbacks {
    // The settings changed. Called at once, also for every step of a drag.
    std::function<void(const EditorSettings&)> changed;
    // The user has finished changing the settings: time to tell the host the
    // project needs saving. Called once per change, not per step of a drag.
    std::function<void()> settled;
    // A key on the screen keyboard was struck, or let go.
    std::function<void(int note)> strike;
    std::function<void(int note)> release;
};

// The plug-in window. On every page: the choice of the number of voices, the
// choice of the page, and an on-screen keyboard that a button shows and
// hides, with two octave keys beside it. The engine's page (ENG): a model
// selector, eight knobs, a small lock at the lower left of the Tune knob
// (closed: semitones, open: free tuning), and at the lower right of each of
// the five knobs that can be modulated the small ring that is its modulation
// input (see ModRing in widgets.h). The modulation's page (MOD): the sources,
// each in its own box. The
// rings of the knobs have three colours, by what a knob acts on (see
// editor.cpp). The layout is fixed and drawn as vectors, so
// the window scales as a whole: by the zoom the user picks when resizing it,
// times the host's display scale factor. The aspect ratio stays the same.
//
// The window never changes its own size. It asks the host (Resize()) and
// changes in onSize(), once the host has agreed.
class Editor : public Steinberg::Vst::VSTGUIEditor,
               public VSTGUI::IControlListener,
               public Steinberg::IPlugViewContentScaleSupport {
  public:
    static constexpr std::size_t kKnobCount = 8;
    // The modulation inputs in the window: those of the five knobs, in the
    // order of ModTarget, then the rate of each LFO and the mixer's two.
    static constexpr int kRingLfo1Rate = kModTargetCount;
    static constexpr int kRingLfo2Rate = kModTargetCount + 1;
    static constexpr int kRingMixA = kModTargetCount + 2;
    static constexpr int kRingMixB = kModTargetCount + 3;
    static constexpr int kRingCount = kModTargetCount + 4;

    Editor(Steinberg::Vst::EditController* controller, const EditorSettings& settings,
           EditorCallbacks callbacks);
    ~Editor() override;

    // Shows or hides the keyboard, as the KEYS button does. If the host
    // refuses the new window size, nothing changes.
    void SetKeyboardVisible(bool show);
    bool KeyboardVisible() const { return settings_.keyboard; }
    // Moves the keyboard by octaves, as the octave keys do; saved with the
    // project like the window size.
    void SetKeyboardTranspose(int semitones);
    const EditorSettings& Settings() const { return settings_; }
    // Selects a model, as a click on the selector does: an edit the host records.
    void ChooseModel(int model);
    // Switches free tuning, as a click on the lock does: an edit the host
    // records. Free is the open lock.
    void SetTuneFree(bool free);
    // Chooses the number of voices by its place in kPolyphonyVoices, as a
    // click on the selector does: an edit for the processor and the project,
    // though not one a host can automate.
    void ChoosePolyphony(int choice);
    // Shows the engine's or the modulation's page, as the selector beside
    // the title does; saved with the project like the window size.
    void SetPage(int page);
    int Page() const { return settings_.page; }
    // Picks the source of a modulation input, as its list does, and sets its
    // depth (-1..+1), as dragging its ring does: edits the host records.
    void ChooseModSource(int ring, int source);
    void SetModDepth(int ring, double depth);
    // Sets one of the modulation's switches or two-way choices (Sync,
    // Retrigger, the mixer's mode), as a click on it does.
    void SetModSwitch(Steinberg::Vst::ParamID id, bool on);
    // What the window currently shows; -1 while it is closed. For tests.
    int ShownModel() const;
    int ShownPolyphony() const;
    int ShownModSource(int ring) const;
    // The depth a ring shows, -1..+1; 0 while the window is closed.
    double ShownModDepth(int ring) const;
    // The views of a modulation input and of a knob that can be modulated
    // while the window is open, else nullptr. For tests.
    ModRing* RingView(int ring) const;
    ModKnob* TargetKnob(int target) const;
    // Whether a view of the given page would be shown now. For tests.
    bool PageShown(int page) const;
    // 1 for the closed lock, 0 for the open one, -1 while the window is closed.
    int ShownTuneLock() const;
    float ShownKnobValue(Steinberg::Vst::ParamID id) const;
    // The knob of a parameter while the window is open, else nullptr. For tests.
    VSTGUI::CKnob* KnobOf(Steinberg::Vst::ParamID id) const;

    // Called by the controller whenever a parameter changes, whatever the
    // source: this window, host automation or a MIDI controller.
    void ParameterChanged(Steinberg::Vst::ParamID id, Steinberg::Vst::ParamValue normalized);
    // Called by the controller when a loaded project brings its own settings.
    void ApplySettings(const EditorSettings& settings);

    bool PLUGIN_API open(void* parent, const VSTGUI::PlatformType& platformType) SMTG_OVERRIDE;
    void PLUGIN_API close() SMTG_OVERRIDE;
    // A knob moved. The begin and the end of a knob edit reach the host
    // through the frame (VSTGUIEditor::beginEdit/endEdit); the listener's
    // controlBeginEdit/controlEndEdit are left alone, or the host would hear
    // of every edit twice.
    void valueChanged(VSTGUI::CControl* control) SMTG_OVERRIDE;
    VSTGUI::CMessageResult notify(VSTGUI::CBaseObject* sender, const char* message) SMTG_OVERRIDE;
    Steinberg::tresult PLUGIN_API getSize(Steinberg::ViewRect* size) SMTG_OVERRIDE;
    Steinberg::tresult PLUGIN_API onSize(Steinberg::ViewRect* newSize) SMTG_OVERRIDE;
    Steinberg::tresult PLUGIN_API canResize() SMTG_OVERRIDE;
    Steinberg::tresult PLUGIN_API checkSizeConstraint(Steinberg::ViewRect* size) SMTG_OVERRIDE;
    Steinberg::tresult PLUGIN_API setContentScaleFactor(ScaleFactor factor) SMTG_OVERRIDE;

    DELEGATE_REFCOUNT(VSTGUIEditor)
    Steinberg::tresult PLUGIN_API queryInterface(const Steinberg::TUID _iid,
                                                 void** obj) SMTG_OVERRIDE;

  private:
    struct Knob {
        Steinberg::Vst::ParamID id = 0;
        VSTGUI::CKnob* knob = nullptr; // owned by the frame
        VSTGUI::CTextLabel* value = nullptr;
    };
    struct Ring {
        Steinberg::Vst::ParamID source = 0, depth = 0;
        ModRing* view = nullptr; // owned by the frame
    };
    struct Switch {
        Steinberg::Vst::ParamID id = 0;
        ToggleButton* button = nullptr; // owned by the frame
    };
    void ShowValue(Knob& knob, Steinberg::Vst::ParamValue normalized);
    // Adds a view to the frame; `page` is the page it belongs to, or -1 for
    // every page.
    void AddView(int page, VSTGUI::CView* view);
    // Builds the modulation's page.
    void BuildModulationPage();
    ModRing* MakeRing(int ring, const VSTGUI::CRect& size, const char* name);
    // Shows the views of the current page and hides the others.
    void ShowPage();
    // Ends every edit the mouse still holds open: before views are hidden or
    // go away, for they get no mouse-up then.
    void EndGestures();
    // One step of the wheel or an arrow key on a rate: one note value while
    // it is synchronised, one hundredth of the travel otherwise.
    void SetRateStep(const Knob& knob);
    // The arc on a knob that says how far its input moves it.
    void ShowModRange(int target);
    // The text under one of the mixer's inputs: its source.
    void ShowMixSource(int ring);
    // One complete edit of a parameter: begin, value, end.
    void Edit(Steinberg::Vst::ParamID id, Steinberg::Vst::ParamValue normalized);
    Knob* FindKnob(Steinberg::Vst::ParamID id);
    const Knob* FindKnob(Steinberg::Vst::ParamID id) const;
    // Forgets the views of a closed window.
    void ForgetViews();
    // Window size in pixels for the current zoom, display scale and keyboard.
    Steinberg::ViewRect ScaledSize() const;
    // The zoom the content is drawn at in a window of this size.
    double DisplayZoom(Steinberg::int32 width, Steinberg::int32 height) const;
    // Fills a frame of the given size with the content.
    void LayOut(Steinberg::int32 width, Steinberg::int32 height);
    // Asks the host for the size ScaledSize() says. True if the window has it
    // or the host agreed; then onSize() does the rest.
    bool Resize();
    // Records a change by the user; `settled` follows once it has stopped.
    void UserChanged();

    std::array<Knob, kKnobCount> knobs_{};
    std::vector<Knob> mod_knobs_; // the knobs of the modulation's page
    std::array<Ring, kRingCount> rings_{};
    std::array<ModKnob*, kModTargetCount> target_knobs_{}; // owned by the frame
    std::array<VSTGUI::CTextLabel*, 2> mix_labels_{};
    std::vector<Switch> switches_;
    ChoiceSelector* page_selector_ = nullptr;
    ChoiceSelector* mix_mode_ = nullptr;
    std::vector<VSTGUI::CView*> page_views_[kEditorPageCount];
    KeyboardView* keyboard_view_ = nullptr; // owned by the frame, like the next two
    ToggleButton* keyboard_button_ = nullptr;
    ToggleButton* octave_down_ = nullptr;
    ToggleButton* octave_up_ = nullptr;
    LockButton* tune_lock_ = nullptr;
    ModelSelector* model_selector_ = nullptr;
    ChoiceSelector* voice_selector_ = nullptr;
    double scale_ = 1.0; // the host's display scale factor
    EditorSettings settings_;
    EditorCallbacks callbacks_;
    double applied_zoom_ = 0.0; // the total zoom the frame was last set to
    DragConstraint drag_;
    bool settle_pending_ = false;
    std::chrono::steady_clock::time_point last_change_{};
};

} // namespace torus_classic
