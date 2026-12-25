// The window's own controls, drawn as vectors: the screen keyboard, the KEYS
// switch, the tuning lock, the model selector, the choice of the number of
// voices and, for the modulation, the small ring that is every modulation
// input and the knob that shows what its input does to it. Keyboard and
// switch follow Toy Piano Classic.
#pragma once

#include "vstgui/lib/cfont.h"
#include "vstgui/lib/controls/cknob.h"
#include "vstgui/lib/cview.h"

#include <functional>
#include <string>
#include <vector>

namespace torus_classic {

// The on-screen keyboard. A click strikes a key; dragging across the keys
// strikes each new one, like a glissando. Letting go of a key is reported
// too: the sound does not stop (a struck resonator rings until it has
// decayed), but the note the host records needs its end.
class KeyboardView : public VSTGUI::CView {
  public:
    KeyboardView(const VSTGUI::CRect& size, std::function<void(int note)> strike,
                 std::function<void(int note)> release);

    // Lets go of the key that is held, if any: before the view goes away.
    void ReleaseHeld();
    // Moves the keys by whole octaves (see ClampKeyboardTranspose). A key
    // held at that moment is let go first, at its old pitch.
    void SetTranspose(int semitones);

    void draw(VSTGUI::CDrawContext* context) override;
    void onMouseDownEvent(VSTGUI::MouseDownEvent& event) override;
    void onMouseMoveEvent(VSTGUI::MouseMoveEvent& event) override;
    void onMouseUpEvent(VSTGUI::MouseUpEvent& event) override;
    void onMouseCancelEvent(VSTGUI::MouseCancelEvent& event) override;

  private:
    int NoteAtPoint(const VSTGUI::CPoint& where) const;
    void Press(int note);
    void Release();

    std::function<void(int)> strike_, release_;
    VSTGUI::SharedPointer<VSTGUI::CFontDesc> label_font_;
    bool dragging_ = false;
    int pressed_ = -1; // the note of the held key, transposed; -1 for none
    int transpose_ = 0;
};

// A small switch drawn as a rounded label: filled when on, outlined when off.
// As an action (the octave keys) it stays outlined and only calls back; its
// text dims while it is disabled.
class ToggleButton : public VSTGUI::CView {
  public:
    enum class Style { Toggle, Action };
    ToggleButton(const VSTGUI::CRect& size, const char* title, bool on,
                 std::function<void(bool on)> toggled, Style style = Style::Toggle);

    void SetOn(bool on);
    void draw(VSTGUI::CDrawContext* context) override;
    void onMouseDownEvent(VSTGUI::MouseDownEvent& event) override;

  private:
    const char* title_;
    bool on_;
    Style style_;
    std::function<void(bool)> toggled_;
    VSTGUI::SharedPointer<VSTGUI::CFontDesc> font_;
};

// The tuning lock beside the Tune knob: a small padlock in a circle, without
// text. Closed, Tune moves in semitones; open, it is free. A click opens or
// closes it. What it means is also its tooltip.
class LockButton : public VSTGUI::CView {
  public:
    LockButton(const VSTGUI::CRect& size, bool locked, std::function<void(bool locked)> toggled);

    // Shows the lock closed or open, without calling back.
    void SetLocked(bool locked);
    bool Locked() const { return locked_; }
    void draw(VSTGUI::CDrawContext* context) override;
    void onMouseDownEvent(VSTGUI::MouseDownEvent& event) override;

  private:
    void UpdateTooltip();

    bool locked_;
    std::function<void(bool)> toggled_;
};

// A few labelled cells in a row, one of them lit: the number of voices.
class ChoiceSelector : public VSTGUI::CView {
  public:
    // `labels` must outlive the view.
    ChoiceSelector(const VSTGUI::CRect& size, const char* const* labels, int count, int choice,
                   std::function<void(int choice)> chosen);

    // Shows another choice as selected, without calling back.
    void SetChoice(int choice);
    int Choice() const { return choice_; }
    void draw(VSTGUI::CDrawContext* context) override;
    void onMouseDownEvent(VSTGUI::MouseDownEvent& event) override;

  private:
    const char* const* labels_;
    int count_, choice_;
    std::function<void(int)> chosen_;
    VSTGUI::SharedPointer<VSTGUI::CFontDesc> font_;
};

// A modulation input: a small ring. It is the attenuverter of what it sits
// beside: the arc from the top shows the depth, to the right for positive,
// to the left for negative. A click (or a right click) opens the list of
// sources; dragging up and down or the mouse wheel sets the depth in steps
// of 1 %; Ctrl and a click sets it to none. Without a source the ring is
// dim; the depth is kept. Every modulation input in the window is this view.
class ModRing : public VSTGUI::CView {
  public:
    struct Callbacks {
        std::function<void(int source)> choose; // a source was picked from the list
        std::function<void()> begin;            // a change of the depth begins
        std::function<void(double depth)> change;
        std::function<void()> end;
    };
    // `name` is what the input acts on, for the tooltip. `offer_mix` is false
    // for the mixer's own inputs, which cannot listen to the mixer.
    ModRing(const VSTGUI::CRect& size, std::string name, bool offer_mix, Callbacks callbacks);

    // Shows another source or depth, without calling back.
    void SetSource(int source);
    void SetDepth(double depth);
    int Source() const { return source_; }
    double Depth() const { return depth_; }
    // The sources the list offers, in its order.
    const std::vector<int>& Offered() const { return offered_; }
    // Before the view goes away or is hidden: ends a drag that is under way,
    // and a list that is still open no longer chooses anything.
    void LetGo();

    void draw(VSTGUI::CDrawContext* context) override;
    void onMouseDownEvent(VSTGUI::MouseDownEvent& event) override;
    void onMouseMoveEvent(VSTGUI::MouseMoveEvent& event) override;
    void onMouseUpEvent(VSTGUI::MouseUpEvent& event) override;
    void onMouseCancelEvent(VSTGUI::MouseCancelEvent& event) override;
    void onMouseWheelEvent(VSTGUI::MouseWheelEvent& event) override;

    // A drag of this many pixels covers the whole depth, -100 to +100 %.
    static constexpr double kDragPixels = 200.0;
    // The mouse may move this far, in pixels, and a click is still a click.
    static constexpr double kClickSlack = 3.0;

  private:
    void UpdateTooltip();
    void EndDrag();
    void OpenList();
    void Edit(double depth);

    std::string name_;
    std::vector<int> offered_;
    Callbacks callbacks_;
    int source_ = 0;
    double depth_ = 0.0;
    bool pressed_ = false, dragging_ = false;
    VSTGUI::CPoint press_point_;
    double press_depth_ = 0.0;
    unsigned let_go_ = 0; // counts LetGo(): a list opened before it is void
};

// A knob that can be modulated: beside what a knob shows anyway, a thin arc
// outside its ring marks the range its input sweeps, and a dot on that arc
// the value it sounds at right now.
class ModKnob : public VSTGUI::CKnob {
  public:
    ModKnob(const VSTGUI::CRect& size, VSTGUI::IControlListener* listener, int32_t tag,
            int32_t style);

    // The range, as distances from the knob's own value in its travel (0..1):
    // `low` at or below 0, `high` at or above. Not shown: no arc, no dot.
    void SetModRange(bool shown, double low, double high);
    // Where the dot goes, 0..1. It shows once a value has arrived.
    void SetModValue(double sounding);
    bool ModShown() const { return shown_; }
    double ModLow() const { return low_; }
    double ModHigh() const { return high_; }
    // The dot's value, or -1 while there is none.
    double ModValue() const { return has_value_ ? value_ : -1.0; }

    void draw(VSTGUI::CDrawContext* context) override;

  private:
    bool shown_ = false, has_value_ = false;
    double low_ = 0.0, high_ = 0.0, value_ = 0.0;
};

// A rounded outline that groups what belongs to one source on the modulation
// page. It takes no mouse events.
class Panel : public VSTGUI::CView {
  public:
    explicit Panel(const VSTGUI::CRect& size);
    void draw(VSTGUI::CDrawContext* context) override;
};

// Six labelled buttons, one of them lit: the synthesis model.
class ModelSelector : public VSTGUI::CView {
  public:
    ModelSelector(const VSTGUI::CRect& size, int model, std::function<void(int model)> chosen);

    // Shows another model as selected, without calling back.
    void SetModel(int model);
    int Model() const { return model_; }
    void draw(VSTGUI::CDrawContext* context) override;
    void onMouseDownEvent(VSTGUI::MouseDownEvent& event) override;

  private:
    int model_;
    std::function<void(int)> chosen_;
    VSTGUI::SharedPointer<VSTGUI::CFontDesc> font_;
};

} // namespace torus_classic
