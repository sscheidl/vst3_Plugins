#include "widgets.h"

#include "vstgui/lib/cdrawcontext.h"
#include "vstgui/lib/cframe.h"
#include "vstgui/lib/cgraphicspath.h"
#include "vstgui/lib/controls/coptionmenu.h"
#include "vstgui/lib/events.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace taureon::herschel {

using namespace VSTGUI;

namespace {

constexpr double kRow = 17.0;
constexpr double kHeading = 22.0;
constexpr double kGroupGap = 10.0;

void FillRound(CDrawContext& context, const CRect& rect, double radius, CColor fill,
               const CColor* frame = nullptr) {
    context.setFillColor(fill);
    if(frame)
        context.setFrameColor(*frame);
    context.setLineWidth(1);
    CRect inner = rect;
    inner.inset(0.5, 0.5);
    if(const auto path = owned(context.createRoundRectGraphicsPath(inner, radius))) {
        context.drawGraphicsPath(path, CDrawContext::kPathFilled);
        if(frame)
            context.drawGraphicsPath(path, CDrawContext::kPathStroked);
    }
}

CColor WithAlpha(CColor colour, std::uint8_t alpha) {
    colour.alpha = alpha;
    return colour;
}

} // namespace

Font MakeFont(double size, bool bold) {
    return makeOwned<CFontDesc>("Segoe UI", size, bold ? kBoldFace : kNormalFace);
}

void DrawText(CDrawContext& context, const std::string& text, const CRect& where, const Font& font,
              CColor colour, CHoriTxtAlign align) {
    if(text.empty() || where.getWidth() <= 0)
        return;
    context.setFont(font);
    context.setFontColor(colour);
    std::string shown = text;
    if(context.getStringWidth(shown.c_str()) > where.getWidth()) {
        while(!shown.empty()
              && context.getStringWidth((shown + "\xE2\x80\xA6").c_str()) > where.getWidth()) {
            // Whole UTF-8 characters only.
            while(!shown.empty() && (static_cast<unsigned char>(shown.back()) & 0xC0) == 0x80)
                shown.pop_back();
            if(!shown.empty())
                shown.pop_back();
        }
        shown += "\xE2\x80\xA6";
    }
    context.drawString(shown.c_str(), where, align);
}

// --- TextView ------------------------------------------------------------------

TextView::TextView(const CRect& size, Font font, CColor colour, CHoriTxtAlign align)
: CView(size), font_(std::move(font)), colour_(colour), align_(align) {
    setMouseEnabled(false);
}

void TextView::Set(const std::string& text, CColor colour) {
    if(text == text_ && colour == colour_)
        return;
    text_ = text;
    colour_ = colour;
    invalid();
}

void TextView::draw(CDrawContext* context) {
    DrawText(*context, text_, getViewSize(), font_, colour_, align_);
    setDirty(false);
}

// --- Button --------------------------------------------------------------------

Button::Button(const CRect& size, std::string title, std::function<void()> pressed)
: CView(size), title_(std::move(title)), pressed_(std::move(pressed)), font_(MakeFont(11, true)) {}

void Button::SetTitle(const std::string& title) {
    if(title == title_)
        return;
    title_ = title;
    invalid();
}

void Button::SetEnabled(bool enabled) {
    if(enabled == enabled_)
        return;
    enabled_ = enabled;
    down_ = false;
    invalid();
}

void Button::draw(CDrawContext* context) {
    context->setDrawMode(kAntiAliasing | kNonIntegralMode);
    FillRound(*context, getViewSize(), 5, down_ ? colour::kLine : colour::kControl, &colour::kLine);
    DrawText(*context, title_, getViewSize(), font_,
             enabled_ ? colour::kText : WithAlpha(colour::kSecondary, 90), kCenterText);
    setDirty(false);
}

void Button::onMouseDownEvent(MouseDownEvent& event) {
    if(!event.buttonState.isLeft())
        return;
    if(enabled_) {
        down_ = true;
        invalid();
    }
    event.consumed = true;
}

void Button::onMouseUpEvent(MouseUpEvent& event) {
    if(!std::exchange(down_, false))
        return;
    invalid();
    event.consumed = true;
    if(getViewSize().pointInside(event.mousePosition) && pressed_) {
        const auto pressed = pressed_; // the call may close the window
        pressed();
    }
}

void Button::onMouseCancelEvent(MouseCancelEvent& event) {
    down_ = false;
    invalid();
    event.consumed = true;
}

// --- ChoiceField ---------------------------------------------------------------

ChoiceField::ChoiceField(const CRect& size, std::string caption, std::function<Menu()> menu,
                         std::function<void(int)> chosen)
: CView(size), caption_(std::move(caption)), menu_(std::move(menu)), chosen_(std::move(chosen)),
  caption_font_(MakeFont(10, true)), font_(MakeFont(12)) {}

void ChoiceField::Set(const std::string& text) {
    if(text == text_)
        return;
    text_ = text;
    invalid();
}

void ChoiceField::SetEnabled(bool enabled) {
    if(enabled == enabled_)
        return;
    enabled_ = enabled;
    invalid();
}

void ChoiceField::draw(CDrawContext* context) {
    context->setDrawMode(kAntiAliasing | kNonIntegralMode);
    const CRect all = getViewSize();
    FillRound(*context, all, 5, colour::kControl, &colour::kLine);
    CRect inner = all;
    inner.inset(9, 0);
    context->setFont(caption_font_);
    const double caption_width =
        caption_.empty() ? 0.0 : context->getStringWidth(caption_.c_str()) + 9.0;
    DrawText(*context, caption_, inner, caption_font_, colour::kSecondary, kLeftText);
    inner.left += caption_width;
    inner.right -= 14;
    DrawText(*context, text_, inner, font_,
             enabled_ ? colour::kText : WithAlpha(colour::kSecondary, 90), kLeftText);
    const double x = all.right - 14, y = all.getCenter().y;
    context->setFrameColor(colour::kSecondary);
    context->setLineWidth(1.5);
    context->drawLine(CPoint(x - 4, y - 2), CPoint(x, y + 2));
    context->drawLine(CPoint(x, y + 2), CPoint(x + 4, y - 2));
    setDirty(false);
}

void ChoiceField::onMouseDownEvent(MouseDownEvent& event) {
    if(!event.buttonState.isLeft())
        return;
    event.consumed = true;
    CFrame* frame = getFrame();
    if(!enabled_ || !frame)
        return;
    const Menu content = menu_();
    if(content.items.empty())
        return;
    const auto menu = makeOwned<COptionMenu>();
    menu->setStyle(COptionMenu::kPopupStyle | COptionMenu::kCheckStyle);
    for(const std::string& item : content.items)
        menu->addEntry(item.c_str());
    if(content.current >= 0 && content.current < static_cast<int>(content.items.size()))
        menu->setCurrent(content.current);
    if(content.rows > 0)
        menu->setNbItemsPerColumn(content.rows);
    CPoint where(getViewSize().left, getViewSize().bottom);
    localToFrame(where);
    const auto self = VSTGUI::shared(this); // the window may close while the menu is open
    menu->popup(frame, where, [self](COptionMenu* closed) {
        const int index = closed->getLastResult();
        if(index >= 0 && self->isAttached())
            self->chosen_(index);
    });
}

// --- BarView -------------------------------------------------------------------

BarView::BarView(const CRect& size, CColor colour) : CView(size), colour_(colour) {
    setMouseEnabled(false);
}

void BarView::Set(double value) {
    value = std::clamp(value, 0.0, 1.0);
    if(value == value_)
        return;
    value_ = value;
    invalid();
}

void BarView::draw(CDrawContext* context) {
    CRect rect = getViewSize();
    context->setFillColor(colour::kLine);
    context->drawRect(rect, kDrawFilled);
    rect.right = rect.left + rect.getWidth() * value_;
    context->setFillColor(colour_);
    if(rect.getWidth() > 0)
        context->drawRect(rect, kDrawFilled);
    setDirty(false);
}

// --- ParameterView -------------------------------------------------------------

ParameterView::ParameterView(const CRect& size)
: CView(size), heading_font_(MakeFont(10.5, true)), font_(MakeFont(11.5)) {
    setMouseEnabled(false);
}

void ParameterView::Show(std::optional<Patch> patch) {
    patch_ = std::move(patch);
    invalid();
}

std::string ParameterView::Value(const Field& field) const {
    if(!patch_ || !patch_->Has(field))
        return "\xC2\xB7"; // middle dot: not known
    return FormatValue(field, patch_->Get(field));
}

void ParameterView::DrawHeading(CDrawContext& context, const char* text, double x, double y,
                                double width) {
    DrawText(context, text, CRect(x, y, x + width, y + kHeading - 5), heading_font_,
             colour::kAccent, kLeftText);
    context.setFrameColor(colour::kLine);
    context.setLineWidth(1);
    context.drawLine(CPoint(x, y + kHeading - 4), CPoint(x + width, y + kHeading - 4));
}

double ParameterView::DrawGroup(CDrawContext& context, FieldGroup group, double x, double y,
                                double width) {
    DrawHeading(context, ToString(group), x, y, width);
    y += kHeading;
    for(const Field& field : PatchFields()) {
        if(field.group != group)
            continue;
        context.setFont(font_);
        const double label_width = context.getStringWidth(field.label);
        DrawText(context, field.label, CRect(x, y, x + width, y + kRow), font_, colour::kSecondary,
                 kLeftText);
        const std::string value = Value(field);
        const bool odd = value.ends_with(" ?");
        DrawText(context, value, CRect(x + label_width + 8, y, x + width, y + kRow), font_,
                 odd ? colour::kWarm : colour::kText, kRightText);
        // A quiet line under the continuous values shows them at a glance.
        const bool level = field.kind == FieldKind::kLevel;
        if(patch_ && patch_->Has(field) && (level || field.kind == FieldKind::kSigned)) {
            const double position = patch_->Get(field) / 65535.0;
            const double from = level ? 0.0 : 0.5;
            const CRect bar(x + width * std::min(from, position), y + kRow - 1.5,
                            x + width * std::max(from, position), y + kRow - 0.5);
            context.setFillColor(WithAlpha(colour::kAccent, 130));
            if(bar.getWidth() > 0.5)
                context.drawRect(bar, kDrawFilled);
        }
        y += kRow;
    }
    return y + kGroupGap;
}

double ParameterView::DrawMatrix(CDrawContext& context, double x, double y, double width) {
    DrawHeading(context, ToString(FieldGroup::kMatrix), x, y, width);
    y += kHeading;
    std::vector<const Field*> fields;
    for(const Field& field : PatchFields())
        if(field.group == FieldGroup::kMatrix)
            fields.push_back(&field);
    for(std::size_t bus = 0; bus < kMatrixBuses; ++bus) {
        const Field &source = *fields[3 * bus], &destination = *fields[3 * bus + 1],
                    &amount = *fields[3 * bus + 2];
        const bool used = patch_ && patch_->Has(source) && patch_->Get(source) != 0
                          && patch_->Get(destination) != 0;
        const CColor text = used ? colour::kText : colour::kSecondary;
        DrawText(context, std::to_string(bus + 1), CRect(x, y, x + 12, y + kRow), font_,
                 colour::kSecondary, kLeftText);
        const double middle = x + 16 + (width - 16 - 58) / 2;
        DrawText(context, Value(source), CRect(x + 16, y, middle - 14, y + kRow), font_, text,
                 kLeftText);
        DrawText(context, "\xE2\x86\x92", CRect(middle - 14, y, middle, y + kRow), font_,
                 colour::kSecondary, kLeftText);
        DrawText(context, Value(destination), CRect(middle + 2, y, x + width - 58, y + kRow), font_,
                 text, kLeftText);
        DrawText(context, Value(amount), CRect(x + width - 56, y, x + width, y + kRow), font_, text,
                 kRightText);
        y += kRow;
    }
    return y + kGroupGap;
}

double ParameterView::DrawVintage(CDrawContext& context, double x, double y, double width) {
    DrawHeading(context, ToString(FieldGroup::kVintage), x, y, width);
    y += kHeading;
    const auto row = [&](const char* label, const std::string& value) {
        DrawText(context, label, CRect(x, y, x + width, y + kRow), font_, colour::kSecondary,
                 kLeftText);
        DrawText(context, value, CRect(x, y, x + width, y + kRow), font_, colour::kText,
                 kRightText);
        y += kRow;
    };
    const std::string name = patch_ ? patch_->VintageName() : std::string();
    row("Profile", name.empty() ? "\xC2\xB7" : name);
    int voice = 0;
    for(const Field& field : PatchFields()) {
        if(field.group != FieldGroup::kVintage)
            continue;
        if(field.kind != FieldKind::kPan) {
            row(field.label, Value(field));
            continue;
        }
        if(voice == 0) {
            row("Pan position of voices 1 to 16", {});
        }
        const double cell = width / 8;
        const double left = x + cell * (voice % 8);
        DrawText(context, Value(field), CRect(left, y, left + cell - 2, y + kRow), font_,
                 colour::kText, kRightText);
        if(++voice % 8 == 0)
            y += kRow;
    }
    return y + kGroupGap;
}

void ParameterView::draw(CDrawContext* context) {
    context->setDrawMode(kAntiAliasing | kNonIntegralMode);
    const CRect all = getViewSize();
    constexpr double kGap = 20.0, kWide = 330.0;
    const double column = (all.getWidth() - kWide - 4 * kGap) / 4;
    double x = all.left;
    double y = DrawGroup(*context, FieldGroup::kOscillators, x, all.top, column);
    DrawGroup(*context, FieldGroup::kLfo, x, y, column);
    x += column + kGap;
    y = DrawGroup(*context, FieldGroup::kFilter, x, all.top, column);
    y = DrawGroup(*context, FieldGroup::kFilterEnvelope, x, y, column);
    DrawGroup(*context, FieldGroup::kLoudnessEnvelope, x, y, column);
    x += column + kGap;
    y = DrawGroup(*context, FieldGroup::kChannel1, x, all.top, column);
    y = DrawGroup(*context, FieldGroup::kChannel2, x, y, column);
    DrawGroup(*context, FieldGroup::kArpeggiator, x, y, column);
    x += column + kGap;
    y = DrawGroup(*context, FieldGroup::kVoices, x, all.top, column);
    DrawGroup(*context, FieldGroup::kSequencer, x, y, column);
    x += column + kGap;
    y = DrawMatrix(*context, x, all.top, kWide);
    DrawVintage(*context, x, y, kWide);
    setDirty(false);
}

} // namespace taureon::herschel
