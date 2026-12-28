#include "editor.h"

#include "controller.h"
#include "parameters.h"
#include "version.h"
#include "widgets.h"

#include "vstgui/lib/cdrawcontext.h"
#include "vstgui/lib/cfileselector.h"
#include "vstgui/lib/cframe.h"
#include "vstgui/lib/cgraphicspath.h"
#include "vstgui/lib/controls/cslider.h"
#include "vstgui/lib/cvstguitimer.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>
#include <utility>

namespace taureon::herschel {

using namespace Steinberg;
using namespace Steinberg::Vst;
using namespace VSTGUI;

namespace {

constexpr double kMargin = 20;
constexpr double kRight = kEditorWidth - kMargin;
constexpr double kLineTop = 60, kLineBottom = 90;       // connection
constexpr double kGlassTop = 102, kGlassBottom = 206;   // patch display
constexpr double kPatchTop = 218, kPatchBottom = 738;   // parameters
constexpr double kAudioTop = 752, kAudioBottom = 782;   // audio
constexpr auto kAudioQueryPeriod = std::chrono::milliseconds(150);

std::string Slot(int number) {
    char text[8];
    std::snprintf(text, sizeof(text), "%03d", number);
    return text;
}

// The display's dark background.
class GlassView : public CView {
  public:
    explicit GlassView(const CRect& size) : CView(size) { setMouseEnabled(false); }
    void draw(CDrawContext* context) override {
        context->setDrawMode(kAntiAliasing | kNonIntegralMode);
        context->setFillColor(colour::kGlass);
        context->setFrameColor(colour::kLine);
        context->setLineWidth(1);
        CRect inner = getViewSize();
        inner.inset(0.5, 0.5);
        const SharedPointer<CGraphicsPath> path(context->createRoundRectGraphicsPath(inner, 8),
                                                false); // owned
        if(path) {
            context->drawGraphicsPath(path, CDrawContext::kPathFilled);
            context->drawGraphicsPath(path, CDrawContext::kPathStroked);
        }
        setDirty(false);
    }
};

} // namespace

Editor::Editor(Controller& controller) : VSTGUIEditor(&controller), owner_(controller) {
    setRect(WantedSize());
    setIdleRate(30);
}

Editor::~Editor() {
    if(frame)
        close();
}

tresult PLUGIN_API Editor::queryInterface(const TUID _iid, void** obj) {
    QUERY_INTERFACE(_iid, obj, IPlugViewContentScaleSupport::iid, IPlugViewContentScaleSupport)
    return VSTGUIEditor::queryInterface(_iid, obj);
}

// --- Building the window -------------------------------------------------------

void Editor::BuildHeader() {
    auto* title = new TextView(CRect(kMargin, 14, kMargin + 130, 46), MakeFont(22, true),
                               colour::kText);
    title->Set(stringPluginName);
    frame->addView(title);
    auto* subtitle = new TextView(CRect(kMargin + 134, 20, 560, 46), MakeFont(13),
                                  colour::kSecondary);
    subtitle->Set(stringPluginSubtitle);
    frame->addView(subtitle);
    auto* version = new TextView(CRect(590, 20, 850, 46), MakeFont(11), colour::kSecondary,
                                 kRightText);
    version->Set("Read only  \xC2\xB7  " stringCompanyName "  " FULL_VERSION_STR);
    frame->addView(version);
    frame->addView(new Button(CRect(870, 16, 970, 46), "LOAD FILE\xE2\x80\xA6", [this] { LoadFile(); }));
    save_ = new Button(CRect(980, 16, 1095, 46), "SAVE PATCH\xE2\x80\xA6", [this] { SaveFile(false); });
    frame->addView(save_);
    save_all_ = new Button(CRect(1105, 16, kRight, 46), "SAVE ALL\xE2\x80\xA6", [this] { SaveFile(true); });
    frame->addView(save_all_);
}

void Editor::BuildConnection() {
    const auto menu = [this](bool input) {
        const Model& model = *owner_.model();
        const auto& ports = input ? model.inputs() : model.outputs();
        const std::string current = input ? model.InputName() : model.OutputName();
        ChoiceField::Menu content;
        for(const Model::Port& port : ports) {
            if(port.name == current)
                content.current = static_cast<int>(content.items.size());
            content.items.push_back(port.name);
        }
        content.items.push_back("Search again");
        return content;
    };
    const auto choose = [this](bool input, int index) {
        Model& model = *owner_.model();
        const std::size_t count = (input ? model.inputs() : model.outputs()).size();
        if(static_cast<std::size_t>(index) >= count)
            model.RefreshPorts();
        else if(input)
            model.ChooseInput(static_cast<std::size_t>(index));
        else
            model.ChooseOutput(static_cast<std::size_t>(index));
        ShowStatus();
    };
    input_ = new ChoiceField(CRect(kMargin, kLineTop, 300, kLineBottom), "MIDI IN",
                             [menu] { return menu(true); }, [choose](int i) { choose(true, i); });
    output_ = new ChoiceField(CRect(310, kLineTop, 590, kLineBottom), "MIDI OUT",
                              [menu] { return menu(false); }, [choose](int i) { choose(false, i); });
    connect_ = new Button(CRect(600, kLineTop, 710, kLineBottom), "CONNECT", [this] {
        owner_.model()->ToggleConnection();
        ShowStatus();
    });
    status_ = new TextView(CRect(726, kLineTop, kRight, kLineBottom), MakeFont(12),
                           colour::kSecondary);
    frame->addView(input_);
    frame->addView(output_);
    frame->addView(connect_);
    frame->addView(status_);
}

void Editor::BuildDisplay() {
    frame->addView(new GlassView(CRect(kMargin, kGlassTop, kRight, kGlassBottom)));
    const double left = kMargin + 18;
    name_ = new TextView(CRect(left, kGlassTop + 12, 690, kGlassTop + 58), MakeFont(32, true),
                         colour::kText);
    details_ = new TextView(CRect(left, kGlassTop + 58, 690, kGlassTop + 78), MakeFont(12),
                            colour::kSecondary);
    progress_ = new BarView(CRect(left, kGlassBottom - 14, 690, kGlassBottom - 11), colour::kAccent);
    frame->addView(name_);
    frame->addView(details_);
    frame->addView(progress_);

    const double top = kGlassTop + 14, middle = top + 42;
    const auto read = [this](const CRect& where, const char* title,
                             std::function<std::string()> name) {
        auto* button = new Button(where, title, [this, name] {
            owner_.model()->Read(name());
            ShowStatus();
        });
        frame->addView(button);
        read_buttons_.push_back(button);
    };
    read(CRect(710, top, 830, top + 32), "READ UPPER", [] { return std::string("Upper Patch"); });
    read(CRect(838, top, 958, top + 32), "READ LOWER", [] { return std::string("Lower Patch"); });
    read(CRect(966, top, 1096, top + 32), "READ PROGRAM",
         [] { return std::string("Current Program"); });

    slot_bank_ = new ChoiceField(
        CRect(710, middle, 798, middle + 32), "BANK",
        [this] { return ChoiceField::Menu{{"A", "B", "C", "D"}, bank_, 0}; },
        [this](int index) { SetSlot(index, number_); });
    slot_number_ = new ChoiceField(
        CRect(806, middle, 890, middle + 32), "NO.",
        [this] {
            ChoiceField::Menu content;
            for(int i = 0; i < 128; ++i)
                content.items.push_back(Slot(i));
            content.current = number_;
            content.rows = 16;
            return content;
        },
        [this](int index) { SetSlot(bank_, index); });
    frame->addView(slot_bank_);
    frame->addView(slot_number_);
    frame->addView(new Button(CRect(896, middle, 924, middle + 32), "\xE2\x80\x93",
                              [this] { SetSlot(bank_, number_ - 1); }));
    frame->addView(new Button(CRect(930, middle, 958, middle + 32), "+",
                              [this] { SetSlot(bank_, number_ + 1); }));
    read(CRect(966, middle, 1096, middle + 32), "READ STORED",
         [this] { return StoredPatchName(bank_, number_); });

    entries_ = new ChoiceField(
        CRect(1104, middle, kRight - 14, middle + 32), "",
        [this] {
            ChoiceField::Menu content;
            const Document& document = owner_.model()->document();
            for(const Document::Entry& entry : document.entries())
                content.items.push_back(entry.label);
            content.current = static_cast<int>(document.selected());
            content.rows = 32;
            return content;
        },
        [this](int index) {
            if(owner_.model()->Select(static_cast<std::size_t>(index)))
                owner_.PatchChanged();
        });
    frame->addView(entries_);
}

void Editor::BuildAudio() {
    audio_device_ = new ChoiceField(
        CRect(kMargin, kAudioTop, 420, kAudioBottom), "AUDIO IN",
        [this] {
            devices_ = ListCaptureDevices();
            ChoiceField::Menu content;
            content.items.push_back("Off");
            content.current = 0;
            for(const CaptureDevice& device : devices_) {
                if(device.id == owner_.audio().id)
                    content.current = static_cast<int>(content.items.size());
                content.items.push_back(device.name);
            }
            return content;
        },
        [this](int index) {
            const auto device = static_cast<std::size_t>(index) - 1;
            if(index <= 0)
                owner_.SelectAudio({}, {}, 0);
            else if(device < devices_.size())
                owner_.SelectAudio(devices_[device].id, devices_[device].name, 0);
        });
    audio_channels_ = new ChoiceField(
        CRect(430, kAudioTop, 540, kAudioBottom), "CH",
        [this] {
            const AudioStatus& audio = owner_.audio();
            std::uint32_t channels = 2;
            for(const CaptureDevice& device : ListCaptureDevices())
                if(device.id == audio.id)
                    channels = std::clamp<std::uint32_t>(device.channels, 1, 64);
            ChoiceField::Menu content;
            for(std::uint32_t first = 0; first < channels; first += 2) {
                std::string text = std::to_string(first + 1);
                if(first + 1 < channels)
                    text += "/" + std::to_string(first + 2);
                content.items.push_back(text);
            }
            content.current = audio.first_channel / 2;
            return content;
        },
        [this](int index) {
            const AudioStatus audio = owner_.audio();
            owner_.SelectAudio(audio.id, audio.name, 2 * index);
        });
    frame->addView(audio_device_);
    frame->addView(audio_channels_);

    auto* caption = new TextView(CRect(560, kAudioTop, 600, kAudioBottom), MakeFont(10, true),
                                 colour::kSecondary);
    caption->Set("LEVEL");
    frame->addView(caption);
    level_ = new CSlider(CRect(604, kAudioTop + 6, 744, kAudioBottom - 6), this,
                         static_cast<int32_t>(kParamAudioLevel), 0, 140, nullptr, nullptr);
    level_->setDrawStyle(CSlider::kDrawFrame | CSlider::kDrawBack | CSlider::kDrawValue);
    level_->setFrameColor(colour::kLine);
    level_->setBackColor(colour::kControl);
    level_->setValueColor(colour::kAccent);
    level_->setDefaultValue(static_cast<float>(kDefaultLevel));
    frame->addView(level_);
    level_text_ = new TextView(CRect(752, kAudioTop, 816, kAudioBottom), MakeFont(12),
                               colour::kText, kRightText);
    frame->addView(level_text_);
    meter_ = new BarView(CRect(832, kAudioTop + 12, 932, kAudioBottom - 12), colour::kAccent);
    frame->addView(meter_);
    audio_text_ = new TextView(CRect(944, kAudioTop, kRight, kAudioBottom), MakeFont(11),
                               colour::kSecondary);
    frame->addView(audio_text_);
}

bool PLUGIN_API Editor::open(void* parent, const PlatformType& platformType) {
    if(!owner_.model())
        return false;
    frame = new CFrame(CRect(0, 0, kEditorWidth, kEditorHeight), this);
    frame->setBackgroundColor(colour::kBackground);
    alive_ = std::make_shared<bool>(true);
    dialog_open_ = false;
    BuildHeader();
    BuildConnection();
    BuildDisplay();
    parameters_ = new ParameterView(CRect(kMargin, kPatchTop, kRight, kPatchBottom));
    frame->addView(parameters_);
    BuildAudio();

    SetSlot(bank_, number_);
    ShowLevel(owner_.getParamNormalized(kParamAudioLevel));
    ShowAudio(owner_.audio());
    owner_.model()->Start();
    Refresh(Model::kStatus | Model::kPatch);

    if(!frame->open(parent, platformType)) {
        close();
        return false;
    }
    LayOut(rect.getWidth(), rect.getHeight());
    ViewRect wanted = WantedSize();
    if(plugFrame
       && (wanted.getWidth() != rect.getWidth() || wanted.getHeight() != rect.getHeight()))
        plugFrame->resizeView(this, &wanted);
    return true;
}

void PLUGIN_API Editor::close() {
    if(alive_)
        *alive_ = false;
    input_ = output_ = entries_ = slot_bank_ = slot_number_ = audio_device_ = audio_channels_ =
        nullptr;
    connect_ = save_ = save_all_ = nullptr;
    status_ = name_ = details_ = level_text_ = audio_text_ = nullptr;
    progress_ = meter_ = nullptr;
    parameters_ = nullptr;
    level_ = nullptr;
    read_buttons_.clear();
    if(frame) {
        frame->removeAll(true);
        if(frame->getNbReference() == 1)
            frame->close(); // also releases the frame
        else
            frame->forget();
        frame = nullptr;
    }
}

// --- Showing -------------------------------------------------------------------

std::string Editor::PatchNameText() const {
    return name_ ? name_->text() : std::string();
}

std::string Editor::StatusText() const {
    return status_ ? status_->text() : std::string();
}

void Editor::Refresh(unsigned changes) {
    if(!frame)
        return;
    if(changes & Model::kStatus)
        ShowStatus();
    if(changes & Model::kPatch)
        ShowPatch();
}

void Editor::ShowStatus() {
    if(!frame || !owner_.model())
        return;
    const Model& model = *owner_.model();
    const SessionStatus status = model.status();
    const bool connected = model.Connected();
    const std::string input = model.InputName(), output = model.OutputName();
    input_->Set(input.empty() ? "Choose" : input);
    output_->Set(output.empty() ? "Choose" : output);
    connect_->SetTitle(connected ? "DISCONNECT" : "CONNECT");
    std::string text = "\xE2\x97\x8F  " + status.message; // a dot in the state's colour
    if(status.data_losses > 0)
        text += "  (MIDI losses: " + std::to_string(status.data_losses) + ")";
    status_->Set(text, status.problem ? colour::kWarm
                                      : (connected ? colour::kAccent : colour::kSecondary));
    progress_->Set(status.expected ? static_cast<double>(status.received) / status.expected : 0.0);
    for(Button* button : read_buttons_)
        button->SetEnabled(connected);
}

void Editor::ShowPatch() {
    if(!frame || !owner_.model())
        return;
    const Document& document = owner_.model()->document();
    const DumpObject* object = document.CurrentObject();
    const std::optional<Patch> patch = document.CurrentPatch();
    save_->SetEnabled(object != nullptr);
    save_all_->SetEnabled(document.objects().size() > 1);
    entries_->SetEnabled(document.entries().size() > 1);
    if(!object) {
        name_->Set("No patch yet");
        details_->Set("Connect and read a patch, or load a .syx file.");
        entries_->Set("");
    } else {
        std::string name = patch ? patch->Name() : object->name;
        if(name.empty())
            name = "(no name)";
        name_->Set(name);
        std::string details = object->name + "  \xC2\xB7  " + std::to_string(object->data.size())
                              + " bytes  \xC2\xB7  " + document.origin();
        if(object->version)
            details += "  \xC2\xB7  dump version " + ToString(*object->version);
        if(!patch)
            details += "  \xC2\xB7  no patch, contents not shown";
        else if(patch->layout() == PatchLayout::kOld)
            details += "  \xC2\xB7  old format, only the first part is known";
        details_->Set(details);
        entries_->Set(std::to_string(document.selected() + 1) + " of "
                      + std::to_string(document.entries().size()));
    }
    parameters_->Show(patch);
}

void Editor::ShowAudio(const AudioStatus& audio) {
    if(!frame || !audio_device_)
        return;
    const bool chosen = !audio.id.empty();
    audio_device_->Set(chosen ? audio.name : "Off");
    audio_channels_->SetEnabled(chosen);
    audio_channels_->Set(chosen ? std::to_string(audio.first_channel + 1) + "/"
                                      + std::to_string(audio.first_channel + 2)
                                : "");
    std::string text = audio.text;
    if(chosen && text.empty())
        text = "Audio return: waiting for the host.";
    if(audio.running)
        text = "Running, " + std::to_string(audio.latency) + " samples delay, "
               + std::to_string(audio.gaps) + " gaps";
    audio_text_->Set(text, audio.failed ? colour::kWarm : colour::kSecondary);
    // 60 dB range.
    meter_->Set(audio.peak > 0.0 ? 1.0 + 20.0 * std::log10(audio.peak) / 60.0 : 0.0);
}

void Editor::ShowLevel(double normalized) {
    if(!level_)
        return;
    level_->setValueNormalized(static_cast<float>(normalized));
    level_->invalid();
    char text[24];
    if(normalized > 0.0)
        std::snprintf(text, sizeof(text), "%+.1f dB", LevelDb(normalized));
    else
        std::snprintf(text, sizeof(text), "Off");
    level_text_->Set(text);
}

void Editor::SetSlot(int bank, int number) {
    bank_ = std::clamp(bank, 0, 3);
    number_ = std::clamp(number, 0, 127);
    if(slot_bank_)
        slot_bank_->Set(std::string(1, static_cast<char>('A' + bank_)));
    if(slot_number_)
        slot_number_->Set(Slot(number_));
}

CMessageResult Editor::notify(CBaseObject* sender, const char* message) {
    const CMessageResult result = VSTGUIEditor::notify(sender, message);
    if(message == CVSTGUITimer::kMsgTimer && frame) {
        owner_.Tick();
        const auto now = std::chrono::steady_clock::now();
        if(now - last_audio_query_ >= kAudioQueryPeriod) {
            last_audio_query_ = now;
            owner_.QueryAudio();
        }
    }
    return result;
}

// --- Level ---------------------------------------------------------------------

void Editor::controlBeginEdit(CControl* control) {
    if(control == level_)
        owner_.beginEdit(kParamAudioLevel);
}

void Editor::controlEndEdit(CControl* control) {
    if(control == level_)
        owner_.endEdit(kParamAudioLevel);
}

void Editor::valueChanged(CControl* control) {
    if(control != level_)
        return;
    const ParamValue value = control->getValueNormalized();
    owner_.setParamNormalized(kParamAudioLevel, value);
    owner_.performEdit(kParamAudioLevel, value);
}

// --- Files ---------------------------------------------------------------------

void Editor::RunFileDialog(bool save, std::string title, std::string proposal,
                           std::function<void(const std::string&)> chosen) {
    if(!frame || dialog_open_)
        return;
    const SharedPointer<CNewFileSelector> selector(
        CNewFileSelector::create(frame, save ? CNewFileSelector::kSelectSaveFile
                                             : CNewFileSelector::kSelectFile),
        false);
    if(!selector)
        return;
    selector->setTitle(title.c_str());
    selector->addFileExtension(CFileExtension("SysEx", "syx"));
    selector->setDefaultExtension(CFileExtension("SysEx", "syx"));
    if(save)
        selector->setDefaultSaveName(proposal.c_str());
    dialog_open_ = true;
    // The window may be gone when the dialog answers.
    const std::shared_ptr<bool> alive = alive_;
    const bool started = selector->run([this, alive, chosen](CNewFileSelector* answer) {
        if(!*alive)
            return;
        dialog_open_ = false;
        if(answer && answer->getNumSelectedFiles() > 0)
            if(const char* path = answer->getSelectedFile(0))
                chosen(path);
    });
    if(!started && *alive)
        dialog_open_ = false;
}

void Editor::LoadFile() {
    RunFileDialog(false, "Load a .syx file", {}, [this](const std::string& path) {
        if(owner_.model()->LoadFile(path))
            owner_.PatchChanged();
        else
            ShowStatus();
    });
}

void Editor::SaveFile(bool all) {
    const std::optional<Patch> patch = owner_.model()->document().CurrentPatch();
    std::string proposal = all ? std::string("Dump") : patch ? patch->Name() : std::string("Patch");
    for(char& c : proposal)
        if(std::string_view("<>:\"/\\|?*").find(c) != std::string_view::npos)
            c = '_';
    if(proposal.empty())
        proposal = "Patch";
    RunFileDialog(true, all ? "Save all objects" : "Save this patch", proposal + ".syx",
                  [this, all](const std::string& path) {
                      owner_.model()->SaveFile(path, all);
                      ShowStatus();
                  });
}

// --- Size ----------------------------------------------------------------------

ViewRect Editor::WantedSize() const {
    const double total = scale_ * owner_.zoom();
    return ViewRect(0, 0, static_cast<int32>(std::lround(kEditorWidth * total)),
                    static_cast<int32>(std::lround(kEditorHeight * total)));
}

void Editor::LayOut(int32 width, int32 height) {
    if(!frame)
        return;
    frame->setZoom(std::min(width / kEditorWidth, height / kEditorHeight));
    frame->setSize(width, height);
}

tresult PLUGIN_API Editor::canResize() {
    return kResultTrue;
}

tresult PLUGIN_API Editor::checkSizeConstraint(ViewRect* size) {
    if(!size)
        return kInvalidArgument;
    // Nearest size with the right shape to what the mouse asks for.
    const double total = (size->getWidth() * kEditorWidth + size->getHeight() * kEditorHeight)
                         / (kEditorWidth * kEditorWidth + kEditorHeight * kEditorHeight);
    const double allowed = scale_ * ClampEditorZoom(total / scale_);
    size->right = size->left + static_cast<int32>(std::lround(kEditorWidth * allowed));
    size->bottom = size->top + static_cast<int32>(std::lround(kEditorHeight * allowed));
    return kResultTrue;
}

tresult PLUGIN_API Editor::onSize(ViewRect* newSize) {
    if(!newSize)
        return kInvalidArgument;
    const int32 width = newSize->getWidth(), height = newSize->getHeight();
    if(width <= 0 || height <= 0)
        return kResultFalse;
    const ViewRect wanted = WantedSize();
    if(width != wanted.getWidth() || height != wanted.getHeight())
        owner_.SetZoom(ClampEditorZoom(std::min(width / kEditorWidth, height / kEditorHeight)
                                       / scale_));
    LayOut(width, height);
    setRect(*newSize);
    return kResultOk;
}

void Editor::ApplyZoom(double) {
    ViewRect wanted = WantedSize();
    if(frame && plugFrame
       && (wanted.getWidth() != rect.getWidth() || wanted.getHeight() != rect.getHeight()))
        plugFrame->resizeView(this, &wanted);
}

tresult PLUGIN_API Editor::setContentScaleFactor(ScaleFactor factor) {
    if(!(factor > 0.0f))
        return kInvalidArgument;
    scale_ = factor;
    if(!frame)
        setRect(WantedSize());
    else
        ApplyZoom(owner_.zoom());
    return kResultOk;
}

} // namespace taureon::herschel
