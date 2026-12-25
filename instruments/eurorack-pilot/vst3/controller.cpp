#include "modules.h"
#include "identity.h"
#include "profile.h"
#include "state.h"

#include "pluginterfaces/base/ustring.h"
#include "pluginterfaces/vst/ivstmidicontrollers.h"
#include "pluginterfaces/vst/ivstmessage.h"
#include "public.sdk/source/vst/vsteditcontroller.h"

#include <cstring>

#if EURORACK_PILOT_GUI
#include "widgets.h"
#include "public.sdk/source/vst/vstguieditor.h"
#include "vstgui/lib/cvstguitimer.h"
#include "vstgui/lib/controls/cknob.h"
#include "vstgui/lib/controls/ctextlabel.h"
#endif

namespace eurorack_pilot {
using namespace Steinberg;
using namespace Steinberg::Vst;

namespace {

bool Available(int index) {
    if(index == ModDepth)
        return profile::modulation;
    if(index == Generate)
        return profile::generator;
    return ParameterAt(index).name != nullptr;
}

#if EURORACK_PILOT_GUI
using namespace VSTGUI;

constexpr CColor kBackground{28, 30, 36};
constexpr CColor kText{232, 232, 236};
constexpr CColor kAccent{236, 172, 64};
constexpr CColor kDim{150, 156, 168};

CTextLabel* Label(const CRect& bounds, const char* text, CFontRef font, CHoriTxtAlign align) {
    auto* label = new CTextLabel(bounds, text);
    label->setFont(font);
    label->setFontColor(kText);
    label->setBackColor(kTransparentCColor);
    label->setStyle(CParamDisplay::kNoFrame);
    label->setHoriAlign(align);
    label->setMouseEnabled(false);
    return label;
}

class Panel final : public VSTGUIEditor, public IControlListener {
public:
    explicit Panel(EditController* controller) : VSTGUIEditor(controller) {
        for(int index = CommonCount; index < Count; ++index)
            extra_count_ += Available(index) ? 1 : 0;
        height_ = 240 + 98 * ((extra_count_ + 5) / 6);
        setRect({0, 0, 660, height_});
    }

    ~Panel() override {
        if(frame)
            close();
    }

    bool PLUGIN_API open(void* parent, const PlatformType& platform) override {
        frame = new CFrame(CRect(0, 0, 660, height_), this);
        frame->setBackgroundColor(kBackground);
        auto title_font = makeOwned<CFontDesc>("Segoe UI", 19, kBoldFace);
        auto font = makeOwned<CFontDesc>("Segoe UI", 12);
        frame->addView(Label({18, 10, 642, 38}, PILOT_PRODUCT_NAME, title_font, kLeftText));
        const auto info = std::string(profile::engine_name) + " / " + profile::effect_name + " / "
                          + std::to_string(profile::voices) + (profile::voices == 1 ? " voice" : " voices");
        frame->addView(Label({18, 39, 642, 59}, info.c_str(), font, kLeftText));
        for(int index = 0; index < Generate; ++index)
            AddKnob(index, 18.0 + index * 90.0, 65.0, font);
        int extra = 0;
        for(int index = CommonCount; index < Count; ++index) {
            if(Available(index)) {
                AddKnob(index, 18.0 + (extra % 6) * 90.0, 163.0 + (extra / 6) * 98.0, font);
                ++extra;
            }
        }
        gen_ = new elements_synth::ToggleButton({562, 95, 642, 126}, "GEN", false, [this](bool on) {
            beginEdit(Generate);
            Change(Generate, on ? 1.0 : 0.0);
            endEdit(Generate);
        });
        gen_->setMouseEnabled(profile::generator);
        frame->addView(gen_);
        keyboard_ = new elements_synth::KeyboardView(
            {18, height_ - 70.0, 642, height_ - 16.0}, [this](int pitch) { SendKey(pitch, 100); },
            [this](int pitch) { SendKey(pitch, 0); });
        frame->addView(keyboard_);
        if(!frame->open(parent, platform)) {
            close();
            return false;
        }
        Update();
        timer_ = makeOwned<CVSTGUITimer>([this](CVSTGUITimer*) { Update(); }, 40);
        return true;
    }

    void PLUGIN_API close() override {
        timer_ = nullptr;
        if(keyboard_)
            keyboard_->ReleaseHeld();
        keyboard_ = nullptr;
        gen_ = nullptr;
        knobs_ = {};
        labels_ = {};
        if(auto* closing = frame) {
            frame = nullptr;
            closing->close();
        }
    }

    void valueChanged(CControl* control) override {
        Change(control->getTag(), control->getValueNormalized());
        Update();
    }
    void controlBeginEdit(CControl* control) override { beginEdit(control->getTag()); }
    void controlEndEdit(CControl* control) override { endEdit(control->getTag()); }

private:
    void AddKnob(int index, double x, double y, CFontRef font) {
        const auto spec = ParameterAt(index);
        auto* name = Label({x, y, x + 84, y + 18}, spec.name, font, kCenterText);
        name->setFontColor(Available(index) ? kText : kDim);
        frame->addView(name);
        auto* knob = new CKnob({x + 15, y + 21, x + 69, y + 75}, this, index, nullptr, nullptr,
                               CPoint(0, 0), CKnob::kCoronaOutline | CKnob::kCoronaDrawing);
        knob->setCoronaColor(Available(index) ? kAccent : kDim);
        knob->setColorShadowHandle({64, 68, 80});
        knob->setColorHandle(kText);
        knob->setHandleLineWidth(4);
        knob->setCoronaInset(5);
        knob->setInsetValue(14);
        knob->setDefaultValue(spec.initial);
        knob->setWheelInc(0.01f);
        knob->setMouseEnabled(Available(index));
        frame->addView(knob);
        knobs_[index] = knob;
        labels_[index] = Label({x, y + 76, x + 84, y + 94}, "", font, kCenterText);
        frame->addView(labels_[index]);
    }

    void Change(ParamID id, ParamValue value) {
        getController()->setParamNormalized(id, value);
        getController()->performEdit(id, value);
    }

    void SendKey(int pitch, int velocity) {
        auto* owner = getController();
        IPtr<IMessage> message = Steinberg::owned(owner->allocateMessage());
        if(message && message->getAttributes()) {
            message->setMessageID("PilotKey");
            message->getAttributes()->setInt("pitch", pitch);
            message->getAttributes()->setInt("velocity", velocity);
            owner->sendMessage(message);
        }
    }

    void Update() {
        for(int index = 0; index < Count; ++index) {
            auto* knob = knobs_[index];
            if(!knob)
                continue;
            const auto value = static_cast<float>(getController()->getParamNormalized(index));
            if(!knob->isEditing() && knob->getValueNormalized() != value) {
                knob->setValueNormalized(value);
                knob->invalid();
            }
            const auto display = index == Tune
                                     ? std::to_string(std::lround((value - 0.5f) * 24)) + " st"
                                     : std::to_string(std::lround(value * 100)) + " %";
            labels_[index]->setText(Available(index) ? display.c_str() : "Off");
        }
        gen_->SetOn(profile::generator && getController()->getParamNormalized(Generate) >= 0.5);
    }

    int extra_count_ = 0;
    int height_ = 240;
    std::array<CKnob*, Count> knobs_{};
    std::array<CTextLabel*, Count> labels_{};
    elements_synth::ToggleButton* gen_ = nullptr;
    elements_synth::KeyboardView* keyboard_ = nullptr;
    SharedPointer<CVSTGUITimer> timer_;
};
#endif

class Controller final : public EditController, public IMidiMapping {
public:
    tresult PLUGIN_API initialize(FUnknown* context) override {
        const auto result = EditController::initialize(context);
        if(result != kResultOk)
            return result;
        for(int index = 0; index < Count; ++index) {
            const auto spec = ParameterAt(index);
            if(!spec.name)
                continue;
            String128 title{};
            UString(title, 128).fromAscii(spec.name);
            const int32 flags = Available(index) ? ParameterInfo::kCanAutomate : ParameterInfo::kIsReadOnly;
            parameters.addParameter(title, nullptr, index == Generate ? 1 : 0, spec.initial,
                                    flags, index);
        }
        parameters.addParameter(STR16("Pitch Bend"), nullptr, 0, 0.5, ParameterInfo::kIsHidden, Count);
        return kResultOk;
    }

    tresult PLUGIN_API setComponentState(IBStream* input) override {
        Values values;
        if(!ReadValues(input, values))
            return kResultFalse;
        for(int index = 0; index < Count; ++index)
            if(ParameterAt(index).name)
                setParamNormalized(index, values[index]);
        setParamNormalized(Count, 0.5);
        return kResultOk;
    }

    IPlugView* PLUGIN_API createView(FIDString name) override {
#if EURORACK_PILOT_GUI
        if(name && std::strcmp(name, ViewType::kEditor) == 0)
            return new Panel(this);
#else
        (void)name;
#endif
        return nullptr;
    }

    tresult PLUGIN_API getMidiControllerAssignment(int32 bus, int16 channel, CtrlNumber cc,
                                                   ParamID& parameter) override {
        if(bus != 0 || channel < 0 || channel > 15 || cc != kPitchBend)
            return kResultFalse;
        parameter = Count;
        return kResultTrue;
    }

    tresult PLUGIN_API queryInterface(const TUID interface_id, void** object) override {
        QUERY_INTERFACE(interface_id, object, IMidiMapping::iid, IMidiMapping)
        return EditController::queryInterface(interface_id, object);
    }

    REFCOUNT_METHODS(EditController)
};

} // namespace

FUnknown* CreateController(void*) { return static_cast<IEditController*>(new Controller); }

} // namespace eurorack_pilot
