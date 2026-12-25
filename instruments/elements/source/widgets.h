// The window's own controls, drawn as vectors: the screen keyboard and the
// small switches. Taken from Torus Classic 0.2.0 without its model selector.
#pragma once

#include "vstgui/lib/cfont.h"
#include "vstgui/lib/cview.h"

#include <functional>
#include <string>

namespace elements_synth {

// The on-screen keyboard. A click presses a key; dragging across the keys
// presses each new one, like a glissando. Letting go of a key is reported
// too: it closes the gate of the instrument.
class KeyboardView : public VSTGUI::CView {
  public:
    KeyboardView(const VSTGUI::CRect& size, std::function<void(int note)> strike,
                 std::function<void(int note)> release);

    // Lets go of the key that is held, if any: before the view goes away.
    void ReleaseHeld();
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
    int pressed_ = -1; // the key under the held mouse button, -1 for none
    int transpose_ = 0;
};

// A small switch drawn as a rounded label: filled when on, outlined when off.
// Disabled, it is drawn dim and ignores clicks, but still takes the mouse:
// VSTGUI shows the tooltip only of a view that does.
//
// Toggle flips on a click and reports its new state. Action and Cycle do not
// flip by themselves: Action reports a click; Cycle reports true for a left
// click, a step forward, and false for a right click, a step back, and its
// owner sets title and state.
class ToggleButton : public VSTGUI::CView {
  public:
    enum class Style { Toggle, Action, Snowflake, Cycle };
    ToggleButton(const VSTGUI::CRect& size, const char* title, bool on,
                 std::function<void(bool on)> toggled, Style style = Style::Toggle);

    void SetOn(bool on);
    void SetTitle(const char* title);
    void SetEnabled(bool enabled);
    bool Enabled() const { return enabled_; }
    bool On() const { return on_; }
    const std::string& Title() const { return title_; }
    void draw(VSTGUI::CDrawContext* context) override;
    void onMouseDownEvent(VSTGUI::MouseDownEvent& event) override;

  private:
    std::string title_;
    bool on_;
    bool enabled_ = true;
    Style style_;
    std::function<void(bool)> toggled_;
    VSTGUI::SharedPointer<VSTGUI::CFontDesc> font_;
};

// The grip in the lower right corner of the window: dragging it resizes the
// window, which is easier to catch than the window's edge. It reports where
// the mouse went down and every place it is dragged to, in the coordinates
// of its parent view; what size that means is up to the editor.
class ResizeGrip : public VSTGUI::CView {
  public:
    ResizeGrip(const VSTGUI::CRect& size, std::function<void(VSTGUI::CPoint)> grabbed,
               std::function<void(VSTGUI::CPoint)> dragged);

    void draw(VSTGUI::CDrawContext* context) override;
    void onMouseDownEvent(VSTGUI::MouseDownEvent& event) override;
    void onMouseMoveEvent(VSTGUI::MouseMoveEvent& event) override;
    void onMouseUpEvent(VSTGUI::MouseUpEvent& event) override;
    void onMouseCancelEvent(VSTGUI::MouseCancelEvent& event) override;
    void onMouseEnterEvent(VSTGUI::MouseEnterEvent& event) override;
    void onMouseExitEvent(VSTGUI::MouseExitEvent& event) override;

  private:
    void Highlight();

    std::function<void(VSTGUI::CPoint)> grabbed_, dragged_;
    bool dragging_ = false;
    bool inside_ = false;
};

} // namespace elements_synth
