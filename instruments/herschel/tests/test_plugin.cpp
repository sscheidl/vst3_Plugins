// The plug-in in-process, the way a host drives it, with a synth made of code. Opens no
// MIDI port and no audio device.
#include "check.h"
#include "controller.h"
#include "fake_transport.h"
#include "processor.h"
#include "synthetic.h"

#include "public.sdk/source/common/memorystream.h"
#include "public.sdk/source/vst/hosting/hostclasses.h"
#include "public.sdk/source/vst/hosting/parameterchanges.h"
#include "public.sdk/source/vst/hosting/processdata.h"
#include "pluginterfaces/gui/iplugview.h"
#include "vstgui/lib/cframe.h"

#include <windows.h>

#include <chrono>
#include <cmath>
#include <filesystem>
#include <functional>
#include <vector>

using namespace Steinberg;
using namespace Steinberg::Vst;
using namespace taureon::herschel;
using namespace taureon::herschel::synthetic;
using namespace taureon::herschel::testing;

// In a plug-in the SDK's DLL entry point defines this handle and calls InitModule().
void* moduleHandle = nullptr;
bool InitModule();
bool DeinitModule();

namespace {

// A Windows endpoint id that no device has.
const std::string kNoDevice = "{0.0.1.00000000}.{00000000-0000-0000-0000-000000000000}";

void Pump(const std::function<bool()>& done) {
    const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(20);
    while(!done()) {
        MSG message;
        while(PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
        CHECK(std::chrono::steady_clock::now() < end);
        Sleep(2);
    }
}

struct Plugin {
    FakePorts ports;
    IPtr<HostApplication> host = owned(new HostApplication());
    IPtr<Processor> processor = owned(new Processor());
    IPtr<Controller> controller =
        owned(new Controller([this] { return std::make_unique<FakeTransport>(ports); }));

    Plugin() {
        CHECK(processor->initialize(host) == kResultOk);
        CHECK(controller->initialize(host) == kResultOk);
        CHECK(processor->connect(controller) == kResultOk);
        CHECK(controller->connect(processor) == kResultOk);
        ProcessSetup setup{kRealtime, kSample32, 512, 48000.0};
        CHECK(processor->setupProcessing(setup) == kResultOk);
    }
    ~Plugin() {
        processor->disconnect(controller);
        controller->disconnect(processor);
        CHECK(processor->terminate() == kResultOk);
        CHECK(controller->terminate() == kResultOk);
        CHECK(ports.open_count == ports.close_count);
        for(const Bytes& message : ports.sent)
            CHECK(IsReadOnlyMessage(message));
    }
};

void TestAudio() {
    Plugin plugin;
    CHECK(plugin.processor->getLatencySamples() == 0);
    plugin.processor->activateBus(kAudio, kInput, 0, true);
    plugin.processor->activateBus(kAudio, kOutput, 0, true);
    CHECK(plugin.processor->setActive(true) == kResultOk);

    HostProcessData data;
    CHECK(data.prepare(*plugin.processor, 512, kSample32));
    data.numSamples = 512;
    const auto fill = [&] {
        for(int i = 0; i < 512; ++i) {
            data.inputs[0].channelBuffers32[0][i] = 0.001f * static_cast<float>(i);
            data.inputs[0].channelBuffers32[1][i] = -0.25f;
        }
    };
    fill();
    CHECK(plugin.processor->process(data) == kResultOk);
    for(int i = 0; i < 512; ++i) { // bit-exact at 0 dB
        CHECK(data.outputs[0].channelBuffers32[0][i] == data.inputs[0].channelBuffers32[0][i]);
        CHECK(data.outputs[0].channelBuffers32[1][i] == -0.25f);
    }
    CHECK(data.outputs[0].silenceFlags == 0);

    ParameterChanges changes(1);
    int32 index = 0;
    const ParamID level = kParamAudioLevel;
    changes.addParameterData(level, index)->addPoint(0, 0.0, index);
    data.inputParameterChanges = &changes;
    plugin.processor->process(data);
    data.inputParameterChanges = nullptr;
    plugin.processor->process(data);
    CHECK(data.outputs[0].channelBuffers32[1][100] == 0.0f && data.outputs[0].silenceFlags == 3);

    // Without the optional input, and with the parameter back at 0 dB.
    ParameterChanges back(1);
    back.addParameterData(level, index)->addPoint(0, kDefaultLevel, index);
    data.inputParameterChanges = &back;
    data.numInputs = 0;
    plugin.processor->process(data);
    CHECK(data.outputs[0].silenceFlags == 3);
    data.inputParameterChanges = nullptr;

    // The audio return's queue reaches the output, and not in an offline bounce.
    ReturnQueue& queue = plugin.processor->QueueForTests();
    const std::vector<float> tone(2 * 8192, 0.5f);
    queue.Restart(1024);
    plugin.processor->process(data);
    queue.Push(tone.data(), 2000);
    plugin.processor->process(data);
    CHECK(std::abs(data.outputs[0].channelBuffers32[0][511] - 0.5f) < 1e-5f);
    data.processMode = kOffline;
    plugin.processor->process(data);
    CHECK(data.outputs[0].silenceFlags == 3);
    CHECK(plugin.processor->setActive(false) == kResultOk);
}

void TestAudioDeviceMissing() {
    Plugin plugin;
    plugin.processor->setActive(true);
    plugin.controller->SelectAudio(kNoDevice, "Gone", 2);
    CHECK(plugin.controller->audio().latency == 2 * 480 + 512);
    CHECK(plugin.processor->getLatencySamples() == 2 * 480 + 512);
    Pump([&] {
        plugin.controller->QueryAudio();
        return plugin.controller->audio().failed;
    });
    CHECK(!plugin.controller->audio().text.empty() && plugin.controller->audio().first_channel == 2);

    MemoryStream state;
    CHECK(plugin.processor->getState(&state) == kResultOk);
    plugin.controller->SelectAudio({}, {}, 0);
    CHECK(plugin.processor->getLatencySamples() == 0);
    state.seek(0, IBStream::kIBSeekSet, nullptr);
    CHECK(plugin.processor->setState(&state) == kResultOk);
    CHECK(plugin.processor->getLatencySamples() > 0);
    state.seek(0, IBStream::kIBSeekSet, nullptr);
    CHECK(plugin.controller->setComponentState(&state) == kResultOk);
    plugin.processor->setActive(false);
}

void TestWindow() {
    HWND parent = CreateWindowExW(0, L"STATIC", L"", WS_POPUP, 0, 0, 1300, 900, nullptr, nullptr,
                                  GetModuleHandleW(nullptr), nullptr);
    CHECK(parent);
    MemoryStream state;
    const DumpObject object = MakeObject("Upper Patch", MakePatch("Window Test", 11).bytes());
    {
        Plugin plugin;
        plugin.ports.on_send = [&](const Bytes& message) {
            if(std::holds_alternative<DumpRequest>(ParseDumpMessage(message)))
                plugin.ports.Receive(BuildDump(object));
        };
        IPtr<IPlugView> view = owned(plugin.controller->createView(ViewType::kEditor));
        CHECK(view && view->attached(parent, kPlatformTypeHWND) == kResultTrue);
        auto* editor = dynamic_cast<Editor*>(view.get());
        CHECK(editor && editor->PatchNameText() == "No patch yet");
        Model& model = *plugin.controller->model();

        Pump([&] { return model.inputs().size() == 1 && model.outputs().size() == 1; });
        model.ToggleConnection(); // nothing chosen yet
        CHECK(!model.Connected() && model.status().problem);
        model.ChooseInput(0);
        model.ChooseOutput(0);
        model.ToggleConnection();
        Pump([&] { return model.Connected(); });
        model.Read("Upper Patch");
        Pump([&] { return editor->PatchNameText() == "Window Test"; });
        Pump([&] { return editor->StatusText().find("Read \"Upper Patch\"") != std::string::npos; });
        RedrawWindow(parent, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW | RDW_ALLCHILDREN);

        // Files, with a name outside ASCII.
        const auto folder = std::filesystem::temp_directory_path()
                            / ("herschel-test-" + std::to_string(GetCurrentProcessId()));
        std::filesystem::create_directory(folder);
        const std::u8string path8 = (folder / u8"Größe.syx").u8string();
        const std::string path(path8.begin(), path8.end());
        CHECK(model.SaveFile(path, false));
        CHECK(std::filesystem::file_size(folder / u8"Größe.syx") == BuildDump(object).size());
        CHECK(model.LoadFile(path) && model.document().CurrentPatch()->Name() == "Window Test");
        CHECK(!model.LoadFile(path + ".missing") && model.status().problem);
        CHECK(!model.document().empty()); // a failed load keeps what is there
        std::filesystem::remove_all(folder);

        plugin.controller->SetZoom(0.75);
        CHECK(plugin.controller->getState(&state) == kResultOk);
        CHECK(view->removed() == kResultTrue);

        // Open again, and leave it to the destructor.
        IPtr<IPlugView> second = owned(plugin.controller->createView(ViewType::kEditor));
        CHECK(second->attached(parent, kPlatformTypeHWND) == kResultTrue);
        CHECK(dynamic_cast<Editor*>(second.get())->PatchNameText() == "Window Test");
    }
    {   // a new instance gets the patch back from the project, without a connection
        Plugin plugin;
        state.seek(0, IBStream::kIBSeekSet, nullptr);
        CHECK(plugin.controller->setState(&state) == kResultOk);
        const Document& document = plugin.controller->model()->document();
        CHECK(document.CurrentPatch() && document.CurrentPatch()->Name() == "Window Test");
        CHECK(document.CurrentObject()->data == object.data);
        CHECK(plugin.controller->zoom() == 0.75 && !plugin.controller->model()->InputName().empty());
        CHECK(plugin.ports.open_count == 0);
        // Damaged states are refused.
        for(int size : {0, 3, 20}) {
            MemoryStream cut(state.getData(), size);
            CHECK(plugin.controller->setState(&cut) != kResultOk);
            CHECK(plugin.processor->setState(&cut) != kResultOk);
        }
    }
    {   // a program shows both layers
        Plugin plugin;
        Bytes program = MakePatch("Top", 1).bytes();
        const Bytes lower = MakePatch("Bottom", 2).bytes();
        program.insert(program.end(), lower.begin(), lower.end());
        program.resize(kProgramSize);
        Model::Saved saved;
        saved.dump = BuildDump(MakeObject("Current Program", program));
        saved.lower = true;
        Model& model = *plugin.controller->model();
        model.Restore(saved);
        CHECK(model.document().entries().size() == 2);
        CHECK(model.document().CurrentPatch()->Name() == "Bottom" && model.Save().lower);
        CHECK(model.Select(0) && model.document().CurrentPatch()->Name() == "Top");
    }
    DestroyWindow(parent);
}

} // namespace

int main() {
    moduleHandle = GetModuleHandleW(nullptr);
    CHECK(InitModule());
    TestAudio();
    TestAudioDeviceMissing();
    TestWindow();
    CHECK(DeinitModule());
    std::printf("herschel plug-in: all tests passed\n");
}
