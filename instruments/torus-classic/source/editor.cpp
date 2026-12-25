#include "editor.h"

#include "parameters.h"
#include "version.h"
#include "widgets.h"

#include "public.sdk/source/vst/utility/stringconvert.h"
#include "public.sdk/source/vst/vsteditcontroller.h"
#include "vstgui/lib/cfont.h"
#include "vstgui/lib/cframe.h"
#include "vstgui/lib/cvstguitimer.h"
#include "vstgui/lib/controls/cknob.h"
#include "vstgui/lib/controls/ctextlabel.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <string>
#include <utility>

namespace torus_classic {

using namespace Steinberg;
using namespace Steinberg::Vst;
using namespace VSTGUI;

namespace {

// Layout in unscaled pixels.
constexpr CCoord kWidth = kEditorWidth;
constexpr CCoord kMargin = 20;
constexpr CCoord kColumnWidth = (kWidth - 2 * kMargin) / Editor::kKnobCount;
constexpr CCoord kSelectorTop = 54;
constexpr CCoord kSelectorBottom = 110;
constexpr CCoord kKnobSize = 54; // 60 up to 0.3.x: room for the rings beside it
constexpr CCoord kNameTop = 124;
constexpr CCoord kKnobTop = 148;
constexpr CCoord kValueTop = 212;
constexpr CCoord kKeyboardTop = kEditorTopHeight - 4;
constexpr CCoord kKeyboardBottom = kEditorTopHeight + kKeyboardSectionHeight - 18;
constexpr CCoord kButtonWidth = 52;
// A modulation input and the tuning lock sit in the corners below a knob,
// clear of its circle: the input at the lower right, the lock at the lower left.
constexpr CCoord kRingSize = 18;
constexpr CCoord kCornerTop = kKnobTop + kKnobSize - 8;

// The modulation's page: five boxes side by side, one per source, each with
// two columns and two rows of cells. A cell is a name, a small knob and its value.
constexpr CCoord kBoxTop = 50;
constexpr CCoord kBoxBottom = 236;
constexpr CCoord kBoxWidth = (kWidth - 2 * kMargin) / 5;
constexpr CCoord kCellWidth = 56;
constexpr CCoord kCellPad = (kBoxWidth - 2 * kCellWidth) / 2;
constexpr CCoord kBoxTitleTop = 54;
constexpr CCoord kRowTop[2] = {74, 154};
constexpr CCoord kSmallKnob = 40;
constexpr CCoord kSmallRing = 16;
constexpr CCoord kMixRing = 30;

// After the last step of a drag, wait this long before telling the host the
// project changed. Hosts may do real work for that message.
constexpr auto kSettleDelay = std::chrono::milliseconds(400);

constexpr CColor kBackground(28, 30, 36);
constexpr CColor kTrack(64, 68, 80);
constexpr CColor kText(232, 232, 236);
constexpr CColor kDimText(150, 156, 168);

// The rings of the knobs: three colours, by what a knob acts on. All three
// stand out clearly from the dark background (contrast above 4.5 to 1).
constexpr CColor kKnobWhite(226, 228, 234);     // the frame: pitch at one end, output at the other
constexpr CColor kKnobMagenta(222, 78, 162);    // the resonator: what rings, how bright, how long
constexpr CColor kKnobTurquoise(52, 196, 196);  // the strike: where and how hard

struct KnobSpec {
    ParamID id;
    const char* name;
    double default_value;
    bool bipolar;
    CColor ring;
};

constexpr KnobSpec kKnobs[Editor::kKnobCount] = {
    {kParamTune, "TUNE", kDefaultTune, true, kKnobWhite},
    {kParamStructure, "STRUCTURE", kDefaultStructure, false, kKnobMagenta},
    {kParamBrightness, "BRIGHTNESS", kDefaultBrightness, false, kKnobMagenta},
    {kParamDamping, "DAMPING", kDefaultDamping, false, kKnobMagenta},
    {kParamPosition, "POSITION", kDefaultPosition, false, kKnobTurquoise},
    {kParamExcitation, "EXCITATION", kDefaultExcitation, false, kKnobTurquoise},
    {kParamFilter, "FILTER", kDefaultFilter, false, kKnobWhite},
    {kParamVolume, "VOLUME", kDefaultVolume, false, kKnobWhite},
};

// The choices of the voice selector, in the order of kPolyphonyVoices.
constexpr const char* kVoiceLabels[kPolyphonyChoices] = {"4", "8", "16"};
constexpr const char* kPageLabels[kEditorPageCount] = {"ENG", "MOD"};
constexpr const char* kMixModeLabels[2] = {"A + B", "A x B"};
constexpr CCoord kLockSize = 18;

// The parameters behind a modulation input: its source and its depth.
constexpr unsigned RingSourceSetting(int ring) {
    switch(ring) {
        case Editor::kRingLfo1Rate: return kModLfo1RateSource;
        case Editor::kRingLfo2Rate: return kModLfo2RateSource;
        case Editor::kRingMixA: return kModMixASource;
        case Editor::kRingMixB: return kModMixBSource;
        default: return ModTargetSource(ring);
    }
}

// The switch that gives a rate its second reading (a note value), or
// kModFixedSettings for a setting that is no rate.
constexpr unsigned SyncOfRate(unsigned setting) {
    switch(setting) {
        case kModLfo1Rate: return kModLfo1Sync;
        case kModLfo2Rate: return kModLfo2Sync;
        case kModSampleHoldRate: return kModSampleHoldSync;
        default: return kModFixedSettings;
    }
}

// Which of the knobs that can be modulated a parameter is; -1 for none.
constexpr int TargetOf(ParamID id) {
    for(int target = 0; target < kModTargetCount; ++target)
        if(kModTargetParam[target] == id)
            return target;
    return -1;
}

bool IsBipolar(int source) {
    return source == static_cast<int>(ModSource::Lfo1) || source == static_cast<int>(ModSource::Lfo2)
           || source == static_cast<int>(ModSource::SampleHold)
           || source == static_cast<int>(ModSource::Mix);
}

CTextLabel* MakeLabel(const CRect& size, const char* text, CFontRef font, CColor color,
                      CHoriTxtAlign align) {
    auto* label = new CTextLabel(size, text);
    label->setFont(font);
    label->setFontColor(color);
    label->setBackColor(kTransparentCColor);
    label->setFrameColor(kTransparentCColor);
    label->setStyle(CParamDisplay::kNoFrame);
    label->setHoriAlign(align);
    label->setMouseEnabled(false);
    return label;
}

} // namespace

Editor::Editor(EditController* controller, const EditorSettings& settings,
               EditorCallbacks callbacks)
: VSTGUIEditor(controller), callbacks_(std::move(callbacks)) {
    settings_.zoom = ClampEditorZoom(settings.zoom);
    settings_.keyboard = settings.keyboard;
    settings_.transpose = ClampKeyboardTranspose(settings.transpose);
    settings_.page = settings.page == kEditorPageModulation ? kEditorPageModulation
                                                            : kEditorPageEngine;
    for(int ring = 0; ring < kRingCount; ++ring) {
        const unsigned source = RingSourceSetting(ring);
        rings_[static_cast<std::size_t>(ring)] = {ModParam(source), ModParam(source + 1), nullptr};
    }
    setRect(ScaledSize());
}

Editor::~Editor() {
    // A host should call removed() first, which closes the window. If it does
    // not, close it here, while this object still exists.
    if(frame)
        close();
}

tresult PLUGIN_API Editor::queryInterface(const TUID _iid, void** obj) {
    QUERY_INTERFACE(_iid, obj, IPlugViewContentScaleSupport::iid, IPlugViewContentScaleSupport)
    return VSTGUIEditor::queryInterface(_iid, obj);
}

void Editor::ForgetViews() {
    knobs_ = {};
    mod_knobs_.clear();
    for(Ring& ring : rings_)
        ring.view = nullptr;
    target_knobs_ = {};
    mix_labels_ = {};
    switches_.clear();
    page_selector_ = nullptr;
    mix_mode_ = nullptr;
    for(auto& views : page_views_)
        views.clear();
    keyboard_view_ = nullptr;
    keyboard_button_ = nullptr;
    octave_down_ = nullptr;
    octave_up_ = nullptr;
    tune_lock_ = nullptr;
    model_selector_ = nullptr;
    voice_selector_ = nullptr;
}

bool PLUGIN_API Editor::open(void* parent, const PlatformType& platformType) {
    frame = new CFrame(CRect(0, 0, kWidth, EditorBaseHeight(settings_.keyboard)), this);
    frame->setBackgroundColor(kBackground);
    frame->enableTooltips(true);
    applied_zoom_ = 1.0;
    drag_ = DragConstraint{};

    const auto title_font = makeOwned<CFontDesc>("Segoe UI", 20, kBoldFace);
    const auto name_font = makeOwned<CFontDesc>("Segoe UI", 10, kBoldFace);
    const auto value_font = makeOwned<CFontDesc>("Segoe UI", 13);

    frame->addView(MakeLabel(CRect(kMargin, 14, 140, 42), stringPluginNameUtf8, title_font,
                             kText, kLeftText));
    // The number of voices, beside the title.
    frame->addView(MakeLabel(CRect(140, 18, 196, 40), "VOICES", name_font, kDimText, kRightText));
    const ParamValue polyphony =
        controller ? controller->getParamNormalized(kParamPolyphony) : kDefaultPolyphony;
    voice_selector_ = new ChoiceSelector(CRect(204, 19, 300, 39), kVoiceLabels, kPolyphonyChoices,
                                         PolyphonyIndex(polyphony),
                                         [this](int choice) { ChoosePolyphony(choice); });
    voice_selector_->setTooltipText("Number of voices. More voices let more notes ring at once.");
    frame->addView(voice_selector_);
    // The page: the instrument itself, or its modulation.
    page_selector_ = new ChoiceSelector(CRect(312, 19, 392, 39), kPageLabels, kEditorPageCount,
                                        settings_.page, [this](int page) { SetPage(page); });
    page_selector_->setTooltipText(
        "ENG: the instrument. MOD: the modulation sources that the small rings pick from.");
    frame->addView(page_selector_);
    const CCoord button_left = kWidth - kMargin - kButtonWidth;
    frame->addView(MakeLabel(CRect(400, 18, button_left - 12, 40),
                             stringCompanyName "  " FULL_VERSION_STR, name_font, kDimText,
                             kRightText));
    keyboard_button_ = new ToggleButton(CRect(button_left, 18, kWidth - kMargin, 40), "KEYS",
                                        settings_.keyboard,
                                        [this](bool on) { SetKeyboardVisible(on); });
    frame->addView(keyboard_button_);

    const ParamValue model = controller ? controller->getParamNormalized(kParamModel) : 0.0;
    model_selector_ = new ModelSelector(
        CRect(kMargin, kSelectorTop, kWidth - kMargin, kSelectorBottom), ModelIndex(model),
        [this](int chosen) { ChooseModel(chosen); });
    AddView(kEditorPageEngine, model_selector_);

    keyboard_view_ = new KeyboardView(CRect(kMargin + 40, kKeyboardTop, kWidth - kMargin - 40,
                                            kKeyboardBottom),
                                      [this](int note) {
                                          if(callbacks_.strike)
                                              callbacks_.strike(note);
                                      },
                                      [this](int note) {
                                          if(callbacks_.release)
                                              callbacks_.release(note);
                                      });
    keyboard_view_->SetTranspose(settings_.transpose);
    keyboard_view_->setVisible(settings_.keyboard);
    frame->addView(keyboard_view_);
    // The octave keys, as in Mendelejew.
    octave_down_ = new ToggleButton(CRect(kMargin, kKeyboardTop + 22, kMargin + 32,
                                          kKeyboardTop + 46),
                                    "<<", false,
                                    [this](bool) { SetKeyboardTranspose(settings_.transpose - 12); },
                                    ToggleButton::Style::Action);
    octave_up_ = new ToggleButton(CRect(kWidth - kMargin - 32, kKeyboardTop + 22, kWidth - kMargin,
                                        kKeyboardTop + 46),
                                  ">>", false,
                                  [this](bool) { SetKeyboardTranspose(settings_.transpose + 12); },
                                  ToggleButton::Style::Action);
    octave_down_->setTooltipText("Keyboard down one octave (lowest: C2 to C4)");
    octave_up_->setTooltipText("Keyboard up one octave (highest: C6 to C8)");
    frame->addView(octave_down_);
    frame->addView(octave_up_);

    for(std::size_t i = 0; i < knobs_.size(); ++i) {
        const KnobSpec& spec = kKnobs[i];
        const CCoord left = kMargin + static_cast<CCoord>(i) * kColumnWidth;
        const CCoord knob_left = left + (kColumnWidth - kKnobSize) / 2;

        AddView(kEditorPageEngine,
                MakeLabel(CRect(left, kNameTop, left + kColumnWidth, kNameTop + 16), spec.name,
                          name_font, kDimText, kCenterText));

        int32_t style = CKnob::kCoronaOutline | CKnob::kCoronaDrawing;
        if(spec.bipolar)
            style |= CKnob::kCoronaFromCenter;
        const CRect knob_size(knob_left, kKnobTop, knob_left + kKnobSize, kKnobTop + kKnobSize);
        const int target = TargetOf(spec.id);
        CKnob* knob;
        if(target >= 0) {
            auto* own = new ModKnob(knob_size, this, static_cast<int32_t>(spec.id), style);
            target_knobs_[static_cast<std::size_t>(target)] = own;
            knob = own;
        } else {
            knob = new CKnob(knob_size, this, static_cast<int32_t>(spec.id), nullptr, nullptr,
                             CPoint(0, 0), style);
        }
        knob->setCoronaColor(spec.ring);
        knob->setColorShadowHandle(kTrack);
        knob->setColorHandle(kText);
        knob->setHandleLineWidth(4);
        knob->setCoronaInset(5);
        knob->setInsetValue(15);
        knob->setDefaultValue(static_cast<float>(spec.default_value));
        // One semitone per wheel step for Tune, one hundredth for the others.
        knob->setWheelInc(spec.id == kParamTune ? static_cast<float>(0.5 / kTuneRange) : 0.01f);
        AddView(kEditorPageEngine, knob);
        if(spec.id == kParamTune) {
            // A small lock at the knob's lower left: closed, Tune moves in
            // semitones; open, it is free. The parameter behind it is Tune
            // Free, so the lock shows its opposite. (At the lower right up to
            // 0.3.x; that corner is the modulation input's on every knob.)
            const bool free = controller && IsOn(controller->getParamNormalized(kParamTuneFree));
            const CCoord lock_left = left + 1;
            tune_lock_ = new LockButton(
                CRect(lock_left, kCornerTop, lock_left + kLockSize, kCornerTop + kLockSize), !free,
                [this](bool locked) { SetTuneFree(!locked); });
            AddView(kEditorPageEngine, tune_lock_);
        }
        if(target >= 0) {
            // The knob's modulation input, at its lower right.
            const CCoord ring_left = left + kColumnWidth - kRingSize - 1;
            AddView(kEditorPageEngine,
                    MakeRing(target,
                             CRect(ring_left, kCornerTop, ring_left + kRingSize,
                                   kCornerTop + kRingSize),
                             kModTargetNames[target]));
        }

        auto* value = MakeLabel(CRect(left, kValueTop, left + kColumnWidth, kValueTop + 20), "",
                                value_font, kText, kCenterText);
        AddView(kEditorPageEngine, value);

        knobs_[i] = {spec.id, knob, value};
        const ParamValue normalized = controller ? controller->getParamNormalized(spec.id) : 0.0;
        knob->setValue(static_cast<float>(normalized));
        ShowValue(knobs_[i], normalized);
    }
    for(int target = 0; target < kModTargetCount; ++target) {
        ShowModRange(target);
        // A window opened on a knob that is being modulated shows the value
        // the processor reported last: one that stands still is not
        // reported again.
        ModKnob* knob = target_knobs_[static_cast<std::size_t>(target)];
        if(knob && knob->ModShown() && controller)
            knob->SetModValue(controller->getParamNormalized(MeterParam(target)));
    }
    BuildModulationPage();
    ShowPage();

    if(!frame->open(parent, platformType)) {
        frame->forget();
        frame = nullptr;
        ForgetViews();
        return false;
    }
    // `rect` is the size the host gave the window. Fill it, then ask for the
    // size the settings want: a host that asked for the size before it told us
    // the scale factor made the window too small.
    LayOut(rect.getWidth(), rect.getHeight());
    Resize();
    return true;
}

void Editor::AddView(int page, CView* view) {
    frame->addView(view);
    if(page >= 0 && page < kEditorPageCount)
        page_views_[page].push_back(view);
}

ModRing* Editor::MakeRing(int ring, const CRect& size, const char* name) {
    Ring& entry = rings_[static_cast<std::size_t>(ring)];
    ModRing::Callbacks callbacks;
    callbacks.choose = [this, ring](int source) { ChooseModSource(ring, source); };
    callbacks.begin = [this, ring] {
        if(controller)
            controller->beginEdit(rings_[static_cast<std::size_t>(ring)].depth);
    };
    callbacks.change = [this, ring](double depth) {
        if(!controller)
            return;
        const ParamID id = rings_[static_cast<std::size_t>(ring)].depth;
        const ParamValue normalized = ModDepthNormalized(depth);
        controller->setParamNormalized(id, normalized);
        controller->performEdit(id, normalized);
    };
    callbacks.end = [this, ring] {
        if(controller)
            controller->endEdit(rings_[static_cast<std::size_t>(ring)].depth);
    };
    // The mixer cannot listen to itself.
    const bool offer_mix = ring != kRingMixA && ring != kRingMixB;
    auto* view = new ModRing(size, name, offer_mix, std::move(callbacks));
    if(controller) {
        view->SetSource(ModStepIndex(controller->getParamNormalized(entry.source),
                                     kModSourceCount - 1));
        view->SetDepth(ModDepth(controller->getParamNormalized(entry.depth)));
    }
    entry.view = view;
    return view;
}

void Editor::BuildModulationPage() {
    const auto name_font = makeOwned<CFontDesc>("Segoe UI", 10, kBoldFace);
    const auto value_font = makeOwned<CFontDesc>("Segoe UI", 11);
    const int page = kEditorPageModulation;

    const auto box_left = [](int box) { return kMargin + box * kBoxWidth; };
    const auto cell_left = [&](int box, int column) {
        return box_left(box) + kCellPad + column * kCellWidth;
    };
    // A box with its title.
    const auto box = [&](int index, const char* title) {
        AddView(page, new Panel(CRect(box_left(index) + 2, kBoxTop, box_left(index) + kBoxWidth - 2,
                                      kBoxBottom)));
        AddView(page, MakeLabel(CRect(box_left(index) + 12, kBoxTitleTop,
                                      box_left(index) + kBoxWidth - 12, kBoxTitleTop + 14),
                                title, name_font, kText, kLeftText));
    };
    // A cell with a small knob for a setting; returns the knob's rectangle.
    const auto knob_cell = [&](int index, int column, int row, unsigned setting,
                               const char* name) {
        const ParamID id = ModParam(setting);
        const CCoord left = cell_left(index, column);
        const CCoord top = kRowTop[row];
        AddView(page, MakeLabel(CRect(left - 4, top, left + kCellWidth + 4, top + 12), name,
                                name_font, kDimText, kCenterText));
        const CCoord knob_left = left + (kCellWidth - kSmallKnob) / 2;
        const CRect size(knob_left, top + 14, knob_left + kSmallKnob, top + 14 + kSmallKnob);
        auto* knob = new CKnob(size, this, static_cast<int32_t>(id), nullptr, nullptr, CPoint(0, 0),
                               CKnob::kCoronaOutline | CKnob::kCoronaDrawing);
        knob->setCoronaColor(kKnobWhite);
        knob->setColorShadowHandle(kTrack);
        knob->setColorHandle(kText);
        knob->setHandleLineWidth(3);
        knob->setCoronaInset(4);
        knob->setInsetValue(11);
        knob->setDefaultValue(static_cast<float>(ModSettingDefault(setting)));
        // One step per wheel click for a list, one hundredth otherwise.
        const int steps = ModSettingSteps(setting);
        knob->setWheelInc(steps > 0 ? 1.0f / static_cast<float>(steps) : 0.01f);
        AddView(page, knob);
        auto* value = MakeLabel(CRect(left - 4, top + 56, left + kCellWidth + 4, top + 72), "",
                                value_font, kText, kCenterText);
        AddView(page, value);
        mod_knobs_.push_back({id, knob, value});
        SetRateStep(mod_knobs_.back());
        const ParamValue normalized = controller ? controller->getParamNormalized(id) : 0.0;
        knob->setValue(static_cast<float>(normalized));
        ShowValue(mod_knobs_.back(), normalized);
        return size;
    };
    // A cell with a switch.
    const auto switch_cell = [&](int index, int column, unsigned setting, const char* title,
                                 const char* tooltip) {
        const ParamID id = ModParam(setting);
        const CCoord left = cell_left(index, column) + 2;
        const CCoord top = kRowTop[1] + 24;
        auto* button = new ToggleButton(
            CRect(left, top, left + kCellWidth - 4, top + 20), title,
            controller && IsOn(controller->getParamNormalized(id)),
            [this, id](bool on) { SetModSwitch(id, on); });
        button->setTooltipText(tooltip);
        AddView(page, button);
        switches_.push_back({id, button});
    };
    constexpr const char* kSyncTip =
        "Follow the song's tempo: the rate becomes a note value.";
    constexpr const char* kRetriggerTip = "Start the wave again with every note.";

    // The two LFOs: rate (with its own modulation input) and shape; below,
    // the switches.
    for(int lfo = 0; lfo < kLfoCount; ++lfo) {
        const unsigned first = static_cast<unsigned>(lfo * kModSettingsPerLfo);
        box(lfo, lfo == 0 ? "LFO 1" : "LFO 2");
        const CRect rate = knob_cell(lfo, 0, 0, first + kModLfo1Rate, "RATE");
        const CCoord ring_left = rate.right - 6;
        const CCoord ring_top = rate.bottom - 10;
        AddView(page, MakeRing(lfo == 0 ? kRingLfo1Rate : kRingLfo2Rate,
                               CRect(ring_left, ring_top, ring_left + kSmallRing,
                                     ring_top + kSmallRing),
                               lfo == 0 ? "LFO 1 rate" : "LFO 2 rate"));
        knob_cell(lfo, 1, 0, first + kModLfo1Shape, "SHAPE");
        switch_cell(lfo, 0, first + kModLfo1Sync, "SYNC", kSyncTip);
        switch_cell(lfo, 1, first + kModLfo1Retrigger, "RETRIG", kRetriggerTip);
    }
    // The envelope: a note starts it, the held keys are its gate.
    box(2, "ENV");
    knob_cell(2, 0, 0, kModEnvAttack, "ATTACK");
    knob_cell(2, 1, 0, kModEnvDecay, "DECAY");
    knob_cell(2, 0, 1, kModEnvSustain, "SUSTAIN");
    knob_cell(2, 1, 1, kModEnvRelease, "RELEASE");
    // Sample & hold: a new random value at every step.
    box(3, "S&H");
    knob_cell(3, 0, 0, kModSampleHoldRate, "RATE");
    knob_cell(3, 1, 0, kModSampleHoldSmooth, "SMOOTH");
    switch_cell(3, 0, kModSampleHoldSync, "SYNC", kSyncTip);
    // The mixer: two inputs, added or multiplied, as a source of its own.
    box(4, "MIX");
    for(int input = 0; input < 2; ++input) {
        const int ring = input == 0 ? kRingMixA : kRingMixB;
        const CCoord left = cell_left(4, input);
        const CCoord top = kRowTop[0];
        AddView(page, MakeLabel(CRect(left, top, left + kCellWidth, top + 12),
                                input == 0 ? "A" : "B", name_font, kDimText, kCenterText));
        const CCoord ring_left = left + (kCellWidth - kMixRing) / 2;
        AddView(page, MakeRing(ring,
                               CRect(ring_left, top + 19, ring_left + kMixRing, top + 19 + kMixRing),
                               input == 0 ? "Mix input A" : "Mix input B"));
        mix_labels_[static_cast<std::size_t>(input)] =
            MakeLabel(CRect(left - 4, top + 56, left + kCellWidth + 4, top + 72), "", value_font,
                      kText, kCenterText);
        AddView(page, mix_labels_[static_cast<std::size_t>(input)]);
        ShowMixSource(ring);
    }
    const ParamID mode = ModParam(kModMixMode);
    mix_mode_ = new ChoiceSelector(
        CRect(box_left(4) + 14, kRowTop[1] + 24, box_left(4) + kBoxWidth - 14, kRowTop[1] + 44),
        kMixModeLabels, 2, controller && IsOn(controller->getParamNormalized(mode)) ? 1 : 0,
        [this, mode](int choice) { SetModSwitch(mode, choice == 1); });
    mix_mode_->setTooltipText(
        "A + B adds the two inputs. A x B multiplies them: one input scales the other.");
    AddView(page, mix_mode_);
}

void Editor::ShowPage() {
    for(int page = 0; page < kEditorPageCount; ++page)
        for(CView* view : page_views_[page])
            view->setVisible(page == settings_.page);
    if(page_selector_)
        page_selector_->SetChoice(settings_.page);
    if(frame)
        frame->invalid();
}

bool Editor::PageShown(int page) const {
    if(page < 0 || page >= kEditorPageCount || page_views_[page].empty())
        return false;
    for(const CView* view : page_views_[page])
        if(!view->isVisible())
            return false;
    return true;
}

void Editor::EndGestures() {
    for(const Knob& knob : knobs_)
        while(knob.knob && knob.knob->isEditing())
            knob.knob->endEdit();
    for(const Knob& knob : mod_knobs_)
        while(knob.knob && knob.knob->isEditing())
            knob.knob->endEdit();
    for(const Ring& ring : rings_)
        if(ring.view)
            ring.view->LetGo();
}

void Editor::SetRateStep(const Knob& knob) {
    if(!knob.knob || !controller || !IsModParam(knob.id) || !ModIsRate(ModSettingOf(knob.id)))
        return;
    const ParamID sync = ModParam(SyncOfRate(ModSettingOf(knob.id)));
    knob.knob->setWheelInc(IsOn(controller->getParamNormalized(sync))
                               ? 1.0f / static_cast<float>(kModDivisionCount)
                               : 0.01f);
}

void Editor::SetPage(int page) {
    if(page < 0 || page >= kEditorPageCount || page == settings_.page)
        return;
    EndGestures();
    settings_.page = page;
    ShowPage();
    UserChanged();
}

void Editor::ShowModRange(int target) {
    if(target < 0 || target >= kModTargetCount)
        return;
    ModKnob* knob = target_knobs_[static_cast<std::size_t>(target)];
    const ModRing* ring = rings_[static_cast<std::size_t>(target)].view;
    if(!knob || !ring)
        return;
    // How far the input reaches in the knob's travel: all of it at 100 %,
    // for Tune kModTuneRange semitones of its 2 * kTuneRange. A source that
    // swings both ways reaches both ways, the others only the depth's way.
    const double reach =
        ring->Depth() * (target == kModTargetTune ? kModTuneRange / (2.0 * kTuneRange) : 1.0);
    const bool shown = ring->Source() != 0 && reach != 0.0;
    if(IsBipolar(ring->Source()))
        knob->SetModRange(shown, -std::fabs(reach), std::fabs(reach));
    else
        knob->SetModRange(shown, std::min(reach, 0.0), std::max(reach, 0.0));
}

void Editor::ShowMixSource(int ring) {
    const std::size_t input = ring == kRingMixB ? 1 : 0;
    const ModRing* view = rings_[static_cast<std::size_t>(ring)].view;
    if(!mix_labels_[input] || !view)
        return;
    mix_labels_[input]->setText(kModSourceNames[view->Source()]);
}

void Editor::Edit(ParamID id, ParamValue normalized) {
    if(!controller)
        return;
    controller->beginEdit(id);
    controller->setParamNormalized(id, normalized);
    controller->performEdit(id, normalized);
    controller->endEdit(id);
}

void Editor::ChooseModSource(int ring, int source) {
    if(ring < 0 || ring >= kRingCount || source < 0 || source >= kModSourceCount)
        return;
    Edit(rings_[static_cast<std::size_t>(ring)].source,
         ModStepNormalized(source, kModSourceCount - 1));
}

void Editor::SetModDepth(int ring, double depth) {
    if(ring < 0 || ring >= kRingCount)
        return;
    Edit(rings_[static_cast<std::size_t>(ring)].depth, ModDepthNormalized(depth));
}

void Editor::SetModSwitch(ParamID id, bool on) {
    if(!IsModParam(id) || ModSettingSteps(ModSettingOf(id)) != 1)
        return;
    Edit(id, on ? 1.0 : 0.0);
}

int Editor::ShownModSource(int ring) const {
    const ModRing* view = RingView(ring);
    return view ? view->Source() : -1;
}

double Editor::ShownModDepth(int ring) const {
    const ModRing* view = RingView(ring);
    return view ? view->Depth() : 0.0;
}

ModRing* Editor::RingView(int ring) const {
    return ring >= 0 && ring < kRingCount ? rings_[static_cast<std::size_t>(ring)].view : nullptr;
}

ModKnob* Editor::TargetKnob(int target) const {
    return target >= 0 && target < kModTargetCount ? target_knobs_[static_cast<std::size_t>(target)]
                                                   : nullptr;
}

ViewRect Editor::ScaledSize() const {
    const EditorSize size = EditorSizeFor(scale_ * settings_.zoom, settings_.keyboard);
    return ViewRect(0, 0, size.width, size.height);
}

double Editor::DisplayZoom(int32 width, int32 height) const {
    const ViewRect wanted = ScaledSize();
    if(width == wanted.getWidth() && height == wanted.getHeight())
        return scale_ * settings_.zoom;
    // A window the settings did not ask for: as large as fits into it, also
    // below the 50 % a user can choose, so nothing is cut off. Above 200 %
    // the content stops growing and background fills the rest.
    const double fitting =
        std::min(width / kEditorWidth, height / EditorBaseHeight(settings_.keyboard));
    return std::min(fitting, scale_ * kMaxEditorZoom);
}

void Editor::LayOut(int32 width, int32 height) {
    if(!frame)
        return;
    if(keyboard_view_)
        keyboard_view_->setVisible(settings_.keyboard);
    if(keyboard_button_)
        keyboard_button_->SetOn(settings_.keyboard);
    for(ToggleButton* octave : {octave_down_, octave_up_}) {
        if(!octave)
            continue;
        const int limit = octave == octave_down_ ? -kKeyboardTransposeLimit : kKeyboardTransposeLimit;
        octave->setVisible(settings_.keyboard);
        octave->setMouseEnabled(settings_.transpose != limit);
        octave->invalid();
    }
    // Zooming invalidates and repaints the whole window, so only when needed.
    const double total = DisplayZoom(width, height);
    if(total != applied_zoom_) {
        frame->setZoom(total);
        applied_zoom_ = total;
    }
    frame->setSize(width, height);
}

bool Editor::Resize() {
    if(!frame)
        return false;
    ViewRect wanted = ScaledSize();
    if(rect.getWidth() == wanted.getWidth() && rect.getHeight() == wanted.getHeight()) {
        LayOut(rect.getWidth(), rect.getHeight());
        return true;
    }
    // Only ask. The window itself changes in onSize(), once the host agrees,
    // as the VST3 interface requires. `rect` still holds the old size here:
    // hosts compare the two.
    return plugFrame && plugFrame->resizeView(this, &wanted) == kResultTrue;
}

void Editor::SetKeyboardVisible(bool show) {
    if(show == settings_.keyboard)
        return;
    const EditorSettings before = settings_;
    settings_.keyboard = show;
    if(frame && !Resize()) {
        // The host keeps the window as it is, so the keyboard stays as it was.
        settings_ = before;
        if(keyboard_button_)
            keyboard_button_->SetOn(before.keyboard);
        return;
    }
    UserChanged();
}

void Editor::SetKeyboardTranspose(int semitones) {
    const int transpose = ClampKeyboardTranspose(semitones);
    if(transpose == settings_.transpose)
        return;
    if(keyboard_view_)
        keyboard_view_->SetTranspose(transpose);
    settings_.transpose = transpose;
    if(frame)
        LayOut(rect.getWidth(), rect.getHeight());
    UserChanged();
}

void Editor::UserChanged() {
    if(callbacks_.changed)
        callbacks_.changed(settings_);
    settle_pending_ = true;
    last_change_ = std::chrono::steady_clock::now();
}

CMessageResult Editor::notify(CBaseObject* sender, const char* message) {
    const CMessageResult result = VSTGUIEditor::notify(sender, message);
    if(message == CVSTGUITimer::kMsgTimer && settle_pending_
       && std::chrono::steady_clock::now() - last_change_ >= kSettleDelay) {
        settle_pending_ = false;
        if(callbacks_.settled)
            callbacks_.settled();
    }
    return result;
}

tresult PLUGIN_API Editor::canResize() {
    return kResultTrue;
}

tresult PLUGIN_API Editor::checkSizeConstraint(ViewRect* size) {
    if(!size)
        return kInvalidArgument;
    const EditorSize allowed =
        drag_.Apply({size->getWidth(), size->getHeight()}, {rect.getWidth(), rect.getHeight()},
                    scale_, settings_.keyboard, DragConstraint::Clock::now());
    size->right = size->left + allowed.width;
    size->bottom = size->top + allowed.height;
    return kResultTrue;
}

tresult PLUGIN_API Editor::onSize(ViewRect* newSize) {
    if(!newSize)
        return kInvalidArgument;
    const int32 width = newSize->getWidth();
    const int32 height = newSize->getHeight();
    if(width <= 0 || height <= 0)
        return kResultFalse;
    const ViewRect current = ScaledSize();
    if(width != current.getWidth() || height != current.getHeight()) {
        // The user resized the window, or the host chose a size. The zoom to
        // remember stays within the limits; the display may go below them.
        const double zoom = EditorZoomForSize(width, height, scale_, settings_.keyboard);
        if(zoom != settings_.zoom) {
            settings_.zoom = zoom;
            UserChanged();
        }
    }
    LayOut(width, height);
    setRect(*newSize);
    return kResultOk;
}

void Editor::ApplySettings(const EditorSettings& settings) {
    const double zoom = ClampEditorZoom(settings.zoom);
    const int transpose = ClampKeyboardTranspose(settings.transpose);
    const int page = settings.page == kEditorPageModulation ? kEditorPageModulation
                                                            : kEditorPageEngine;
    if(zoom == settings_.zoom && settings.keyboard == settings_.keyboard
       && transpose == settings_.transpose && page == settings_.page)
        return;
    if(page != settings_.page)
        EndGestures();
    settings_.zoom = zoom;
    settings_.keyboard = settings.keyboard;
    settings_.transpose = transpose;
    settings_.page = page;
    if(keyboard_view_)
        keyboard_view_->SetTranspose(transpose);
    ShowPage();
    // A loaded project decides. If the host keeps the window size, the
    // content fits into it as it is.
    if(frame && !Resize())
        LayOut(rect.getWidth(), rect.getHeight());
}

tresult PLUGIN_API Editor::getSize(ViewRect* size) {
    // Before the window exists, answer with the size it will have.
    if(!frame)
        setRect(ScaledSize());
    return VSTGUIEditor::getSize(size);
}

void PLUGIN_API Editor::close() {
    if(settle_pending_) { // a change made just before closing still counts
        settle_pending_ = false;
        if(callbacks_.settled)
            callbacks_.settled();
    }
    // A knob still held by the mouse, or within the pause that follows a turn
    // of the wheel, has told the host that an edit began. Its view is about
    // to go without a mouse-up; finish the edit here, once, while the frame
    // can still pass it on. The same for a screen key still held: the host
    // gets its note-off.
    if(frame)
        EndGestures();
    if(keyboard_view_)
        keyboard_view_->ReleaseHeld();
    ForgetViews();
    if(frame) {
        frame->removeAll(true);
        if(frame->getNbReference() == 1)
            frame->close(); // also releases the frame
        else
            frame->forget();
        frame = nullptr;
    }
}

void Editor::valueChanged(CControl* control) {
    if(!controller || !control)
        return;
    const auto id = static_cast<ParamID>(control->getTag());
    ParamValue normalized = control->getValueNormalized();
    // Tune moves in whole semitones unless free tuning is on.
    if(id == kParamTune)
        normalized = TuneSounding(normalized, IsOn(controller->getParamNormalized(kParamTuneFree)));
    // A list of the modulation moves from step to step, and so does a rate
    // while it is a note value.
    if(IsModParam(id)) {
        const unsigned setting = ModSettingOf(id);
        const int steps = ModSettingSteps(setting);
        const unsigned sync = SyncOfRate(setting);
        if(steps > 0)
            normalized = ModStepNormalized(ModStepIndex(normalized, steps), steps);
        else if(sync != kModFixedSettings && IsOn(controller->getParamNormalized(ModParam(sync))))
            normalized = ModDivisionNormalized(ModDivisionIndex(normalized));
    }
    // The controller reports back through ParameterChanged(), which also puts
    // the knob on the semitone it landed on.
    controller->setParamNormalized(id, normalized);
    controller->performEdit(id, normalized);
}

void Editor::ChooseModel(int model) {
    if(!controller || model < 0 || model >= kModelCount)
        return;
    const ParamValue normalized = ModelNormalized(model);
    controller->beginEdit(kParamModel);
    controller->setParamNormalized(kParamModel, normalized);
    controller->performEdit(kParamModel, normalized);
    controller->endEdit(kParamModel);
}

void Editor::SetTuneFree(bool free) {
    if(!controller)
        return;
    const ParamValue normalized = free ? 1.0 : 0.0;
    controller->beginEdit(kParamTuneFree);
    controller->setParamNormalized(kParamTuneFree, normalized);
    controller->performEdit(kParamTuneFree, normalized);
    controller->endEdit(kParamTuneFree);
}

void Editor::ChoosePolyphony(int choice) {
    if(!controller || choice < 0 || choice >= kPolyphonyChoices)
        return;
    const ParamValue normalized = PolyphonyNormalized(choice);
    controller->beginEdit(kParamPolyphony);
    controller->setParamNormalized(kParamPolyphony, normalized);
    controller->performEdit(kParamPolyphony, normalized);
    controller->endEdit(kParamPolyphony);
}

int Editor::ShownModel() const {
    return model_selector_ ? model_selector_->Model() : -1;
}

int Editor::ShownPolyphony() const {
    return voice_selector_ ? voice_selector_->Choice() : -1;
}

int Editor::ShownTuneLock() const {
    return tune_lock_ ? (tune_lock_->Locked() ? 1 : 0) : -1;
}

Editor::Knob* Editor::FindKnob(ParamID id) {
    for(Knob& knob : knobs_)
        if(knob.id == id && knob.knob)
            return &knob;
    for(Knob& knob : mod_knobs_)
        if(knob.id == id && knob.knob)
            return &knob;
    return nullptr;
}

const Editor::Knob* Editor::FindKnob(ParamID id) const {
    return const_cast<Editor*>(this)->FindKnob(id);
}

CKnob* Editor::KnobOf(ParamID id) const {
    const Knob* knob = FindKnob(id);
    return knob ? knob->knob : nullptr;
}

float Editor::ShownKnobValue(ParamID id) const {
    const Knob* knob = FindKnob(id);
    return knob ? knob->knob->getValue() : -1.0f;
}

void Editor::ParameterChanged(ParamID id, ParamValue normalized) {
    if(id == kParamModel) {
        if(model_selector_)
            model_selector_->SetModel(ModelIndex(normalized));
        return;
    }
    if(id == kParamPolyphony) {
        if(voice_selector_)
            voice_selector_->SetChoice(PolyphonyIndex(normalized));
        return;
    }
    if(id == kParamTuneFree) {
        if(tune_lock_)
            tune_lock_->SetLocked(!IsOn(normalized));
        // Tune reads in whole semitones or with decimals accordingly.
        for(Knob& knob : knobs_)
            if(knob.id == kParamTune && knob.knob && controller)
                ShowValue(knob, controller->getParamNormalized(kParamTune));
        return;
    }
    // What a modulated knob sounds like right now: the dot on its arc.
    if(id >= kParamMeterFirst && id < kParamMeterFirst + kMeterCount) {
        if(ModKnob* knob = target_knobs_[id - kParamMeterFirst])
            knob->SetModValue(normalized);
        return;
    }
    // A modulation input's source or depth.
    for(int ring = 0; ring < kRingCount; ++ring) {
        const Ring& entry = rings_[static_cast<std::size_t>(ring)];
        if(id != entry.source && id != entry.depth)
            continue;
        if(entry.view) {
            if(id == entry.source)
                entry.view->SetSource(ModStepIndex(normalized, kModSourceCount - 1));
            else
                entry.view->SetDepth(ModDepth(normalized));
            if(ring < kModTargetCount)
                ShowModRange(ring);
            else if(ring == kRingMixA || ring == kRingMixB)
                ShowMixSource(ring);
        }
        return;
    }
    if(id == ModParam(kModMixMode)) {
        if(mix_mode_)
            mix_mode_->SetChoice(IsOn(normalized) ? 1 : 0);
        return;
    }
    for(const Switch& entry : switches_) {
        if(entry.id != id)
            continue;
        if(entry.button)
            entry.button->SetOn(IsOn(normalized));
        // A rate reads as a frequency or as a note value accordingly.
        for(Knob& knob : mod_knobs_)
            if(IsModParam(knob.id) && ModParam(SyncOfRate(ModSettingOf(knob.id))) == id
               && knob.knob && controller) {
                ShowValue(knob, controller->getParamNormalized(knob.id));
                SetRateStep(knob);
            }
        return;
    }
    if(Knob* knob = FindKnob(id)) {
        const auto value = static_cast<float>(normalized);
        if(knob->knob->getValue() != value) {
            knob->knob->setValue(value);
            knob->knob->invalid();
        }
        ShowValue(*knob, normalized);
        // The arc of its modulation's reach moves with the knob.
        const int target = TargetOf(id);
        if(target >= 0)
            ShowModRange(target);
    }
}

void Editor::ShowValue(Knob& knob, ParamValue normalized) {
    if(!controller || !knob.value)
        return;
    String128 text{};
    controller->getParamStringByValue(knob.id, normalized, text);
    std::string display = StringConvert::convert(text);
    ParameterInfo info{};
    const int32 count = controller->getParameterCount();
    for(int32 i = 0; i < count; ++i) {
        if(controller->getParameterInfo(i, info) == kResultOk && info.id == knob.id) {
            const std::string units = StringConvert::convert(info.units);
            if(!units.empty())
                display += " " + units;
            break;
        }
    }
    knob.value->setText(display.c_str());
}

tresult PLUGIN_API Editor::setContentScaleFactor(ScaleFactor factor) {
    if(!(factor > 0.0f) || !std::isfinite(factor))
        return kInvalidArgument;
    scale_ = factor;
    if(frame && !Resize())
        LayOut(rect.getWidth(), rect.getHeight());
    return kResultOk;
}

} // namespace torus_classic
