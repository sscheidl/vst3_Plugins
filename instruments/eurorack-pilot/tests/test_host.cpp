#include "profile.h"

#include "pluginterfaces/gui/iplugview.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"
#include "public.sdk/source/vst/hosting/module.h"

#include <windows.h>

#include <cstdlib>
#include <iostream>

namespace {

void Check(bool ok, const char* message) {
    if(!ok) {
        std::cerr << message << '\n';
        std::exit(1);
    }
}

} // namespace

int main(int argc, char** argv) {
    using namespace Steinberg;
    using namespace Steinberg::Vst;

    Check(argc == 2, "Expected the path to the VST3 bundle");
    std::string error;
    const auto module = VST3::Hosting::Module::create(argv[1], error);
    Check(module != nullptr, error.c_str());
    const auto& factory = module->getFactory();
    IPtr<IEditController> controller;
    for(const auto& info : factory.classInfos()) {
        if(info.category() == kVstComponentControllerClass)
            controller = factory.createInstance<IEditController>(info.ID());
    }
    Check(controller && controller->initialize(nullptr) == kResultOk, "Controller could not start");
    Check(controller->getParameterCount() > 7, "The module's parameters did not reach the host");
    auto view = owned(controller->createView(ViewType::kEditor));
#if EURORACK_PILOT_GUI
    Check(view != nullptr, "The developer panel was not created");
    ViewRect size{};
    Check(view->getSize(&size) == kResultOk && size.getWidth() > 0 && size.getHeight() > 0,
          "The panel reported an invalid size");
    const HWND parent = CreateWindowExW(0, L"STATIC", L"", WS_POPUP, 0, 0, size.getWidth(),
                                        size.getHeight(), nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    Check(parent != nullptr, "A hidden parent window could not be created");
    Check(view->attached(parent, kPlatformTypeHWND) == kResultOk, "The panel failed to open");
    Check(view->removed() == kResultOk, "The panel failed to close");
    DestroyWindow(parent);
#else
    Check(view == nullptr, "The build with GUI off exposed an editor");
#endif
    view = nullptr;
    Check(controller->terminate() == kResultOk, "Controller did not terminate");
}
