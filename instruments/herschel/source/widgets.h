#pragma once

#include "patch.h"

#include "vstgui/lib/ccolor.h"
#include "vstgui/lib/cfont.h"
#include "vstgui/lib/cdrawcontext.h"
#include "vstgui/lib/cview.h"

#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace taureon::herschel {

// The colours of docs/GUI_STANDARD_TEMPLATE.md.
namespace colour {
constexpr VSTGUI::CColor kBackground(0x15, 0x17, 0x1C);
constexpr VSTGUI::CColor kControl(0x22, 0x26, 0x2D);
constexpr VSTGUI::CColor kGlass(0x0D, 0x11, 0x20);
constexpr VSTGUI::CColor kLine(0x33, 0x39, 0x44);
constexpr VSTGUI::CColor kText(0xF2, 0xF1, 0xEF);
constexpr VSTGUI::CColor kSecondary(0xB4, 0xBE, 0xD0);
constexpr VSTGUI::CColor kAccent(0xAF, 0xAC, 0xF5);
constexpr VSTGUI::CColor kWarm(0xFF, 0xAA, 0x58);
} // namespace colour

using Font = VSTGUI::SharedPointer<VSTGUI::CFontDesc>;
Font MakeFont(double size, bool bold = false);

// Text in one line, cut with an ellipsis where it does not fit.
void DrawText(VSTGUI::CDrawContext& context, const std::string& text, const VSTGUI::CRect& where,
              const Font& font, VSTGUI::CColor colour, VSTGUI::CHoriTxtAlign align);

class TextView : public VSTGUI::CView {
  public:
    TextView(const VSTGUI::CRect& size, Font font, VSTGUI::CColor colour,
             VSTGUI::CHoriTxtAlign align = VSTGUI::kLeftText);
    void Set(const std::string& text, VSTGUI::CColor colour);
    void Set(const std::string& text) { Set(text, colour_); }
    const std::string& text() const { return text_; }
    void draw(VSTGUI::CDrawContext* context) override;

  private:
    Font font_;
    VSTGUI::CColor colour_;
    VSTGUI::CHoriTxtAlign align_;
    std::string text_;
};

// A push button.
class Button : public VSTGUI::CView {
  public:
    Button(const VSTGUI::CRect& size, std::string title, std::function<void()> pressed);
    void SetTitle(const std::string& title);
    void SetEnabled(bool enabled);
    void draw(VSTGUI::CDrawContext* context) override;
    void onMouseDownEvent(VSTGUI::MouseDownEvent& event) override;
    void onMouseUpEvent(VSTGUI::MouseUpEvent& event) override;
    void onMouseCancelEvent(VSTGUI::MouseCancelEvent& event) override;

  private:
    std::string title_;
    std::function<void()> pressed_;
    Font font_;
    bool enabled_ = true;
    bool down_ = false;
};

// Shows the current choice; a click opens a menu with the others.
class ChoiceField : public VSTGUI::CView {
  public:
    struct Menu {
        std::vector<std::string> items;
        int current = -1;
        int rows = 0; // items per column, 0 for one column
    };
    ChoiceField(const VSTGUI::CRect& size, std::string caption, std::function<Menu()> menu,
                std::function<void(int)> chosen);
    void Set(const std::string& text);
    void SetEnabled(bool enabled);
    void draw(VSTGUI::CDrawContext* context) override;
    void onMouseDownEvent(VSTGUI::MouseDownEvent& event) override;

  private:
    std::string caption_, text_;
    std::function<Menu()> menu_;
    std::function<void(int)> chosen_;
    Font caption_font_, font_;
    bool enabled_ = true;
};

// A thin bar from 0 to 1.
class BarView : public VSTGUI::CView {
  public:
    BarView(const VSTGUI::CRect& size, VSTGUI::CColor colour);
    void Set(double value);
    void draw(VSTGUI::CDrawContext* context) override;

  private:
    VSTGUI::CColor colour_;
    double value_ = 0.0;
};

// Every known parameter of the patch, grouped. Display only.
class ParameterView : public VSTGUI::CView {
  public:
    explicit ParameterView(const VSTGUI::CRect& size);
    void Show(std::optional<Patch> patch);
    void draw(VSTGUI::CDrawContext* context) override;

  private:
    double DrawGroup(VSTGUI::CDrawContext& context, FieldGroup group, double x, double y,
                     double width);
    double DrawMatrix(VSTGUI::CDrawContext& context, double x, double y, double width);
    double DrawVintage(VSTGUI::CDrawContext& context, double x, double y, double width);
    void DrawHeading(VSTGUI::CDrawContext& context, const char* text, double x, double y,
                     double width);
    std::string Value(const Field& field) const;

    std::optional<Patch> patch_;
    Font heading_font_, font_;
};

} // namespace taureon::herschel
