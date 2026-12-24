#include <pluginterfaces/vst/ivstaudioprocessor.h>
#include <pluginterfaces/vst/ivstcomponent.h>
#include <pluginterfaces/vst/vstspeaker.h>
#include <public.sdk/source/common/memorystream.h>
#include <array>
#include <chrono>
#include <cmath>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <string_view>
#include <thread>
#include <vector>
#ifdef _WIN32
#include <pluginterfaces/gui/iplugview.h>
#include <pluginterfaces/vst/ivsteditcontroller.h>
#include <pluginterfaces/vst/ivstmessage.h>
#include <windows.h>
#elif defined(__APPLE__)
#include <CoreFoundation/CoreFoundation.h>
#include <filesystem>
#include <memory>
#else
#include <dlfcn.h>
#endif
using namespace Steinberg;
using namespace Steinberg::Vst;
namespace {
void check(bool ok, const char* message) {
    if (!ok)
        throw std::runtime_error(message);
}
#ifdef __APPLE__
template <class T> auto ownCF(T* ref) {
    return std::unique_ptr<T, decltype(&CFRelease)>(ref, &CFRelease);
}
auto loadBundle(const char* argument) {
    // CTest passes the Mach-O target file. Package checks can pass the bundle itself.
    auto path = std::filesystem::absolute(argument);
    if (path.parent_path().filename() == "MacOS" && path.parent_path().parent_path().filename() == "Contents")
        path = path.parent_path().parent_path().parent_path();
    check(path.extension() == ".vst3", "expected a macOS .vst3 bundle or its executable");
    auto url = ownCF(CFURLCreateFromFileSystemRepresentation(
        nullptr, reinterpret_cast<const UInt8*>(path.c_str()),
        static_cast<CFIndex>(path.native().size()), true));
    check(url != nullptr, "create VST3 bundle URL");
    auto bundle = ownCF(CFBundleCreate(nullptr, url.get()));
    check(bundle != nullptr, "create VST3 bundle");
    CFErrorRef error = nullptr;
    if (!CFBundleLoadExecutableAndReturnError(bundle.get(), &error)) {
        if (error) {
            CFShow(error);
            CFRelease(error);
        }
        throw std::runtime_error("load macOS VST3 executable");
    }
    return bundle;
}
#endif
// Recall a linked project state, then process a phase-inverted bass tone with
// the editor closed. A separate receiver checks the audio-derived measurements.
void sendLinkedTone(IComponent* c, IAudioProcessor* p) {
    MemoryStream state;
    check(c->getState(&state) == kResultOk && state.getSize() > 0, "get project state");
    auto bytes = std::string_view(state.getData(), static_cast<size_t>(state.getSize()));
    auto slot = bytes.find("send=\"0\"");
    check(slot != std::string_view::npos, "saved link slot");
    state.getData()[slot + 6] = '4';
    state.seek(0, IBStream::kIBSeekSet, nullptr);
    check(c->setState(&state) == kResultOk, "recall linked project state");
    SpeakerArrangement stereo = SpeakerArr::kStereo;
    check(p->setBusArrangements(&stereo, 1, &stereo, 1) == kResultOk, "stereo bus");
    ProcessSetup setup{kRealtime, kSample32, 480, 48000.0};
    check(p->setupProcessing(setup) == kResultOk, "48 kHz setup");
    c->activateBus(kAudio, kInput, 0, true);
    c->activateBus(kAudio, kOutput, 0, true);
    check(c->setActive(true) == kResultOk, "activate linked processor");
    p->setProcessing(true);
    std::array<float, 480> left, right;
    float* channels[] = {left.data(), right.data()};
    AudioBusBuffers bus{};
    bus.numChannels = 2;
    bus.channelBuffers32 = channels;
    ProcessData data;
    data.processMode = kRealtime;
    data.symbolicSampleSize = kSample32;
    data.numInputs = data.numOutputs = 1;
    data.numSamples = static_cast<int32>(left.size());
    data.inputs = data.outputs = &bus;
    for (int block = 0; block < 170; ++block) {
        for (int i = 0; i < int(left.size()); ++i) {
            left[i] = float(.25 * std::sin((block * left.size() + i) * (6.283185307179586 * 60 / 48000)));
            right[i] = -left[i];
        }
        check(p->process(data) == kResultOk, "stream audio into loaded VST3");
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    p->setProcessing(false);
    c->setActive(false);
}
#ifdef _WIN32
void checkEditor(IPluginFactory* factory, IComponent* component) {
    TUID controllerId{};
    check(component->getControllerClassId(controllerId) == kResultOk, "controller ID");
    IEditController* controller = nullptr;
    check(factory->createInstance(controllerId, IEditController_iid, (void**)&controller) == kResultOk,
          "create edit controller");
    check(controller->initialize(nullptr) == kResultOk, "initialise edit controller");
    IConnectionPoint *audioPoint = nullptr, *editPoint = nullptr;
    component->queryInterface(IConnectionPoint_iid, (void**)&audioPoint);
    controller->queryInterface(IConnectionPoint_iid, (void**)&editPoint);
    check(audioPoint && editPoint, "connection points");
    check(audioPoint->connect(editPoint) == kResultOk && editPoint->connect(audioPoint) == kResultOk,
          "connect controller to processor");

    HWND parent = CreateWindowExW(0, L"STATIC", L"SPECTRA host validation", WS_OVERLAPPEDWINDOW | WS_VISIBLE,
                                  CW_USEDEFAULT, CW_USEDEFAULT, 1200, 555, nullptr, nullptr,
                                  GetModuleHandleW(nullptr), nullptr);
    check(parent != nullptr, "create editor parent");
    auto* view = controller->createView(ViewType::kEditor);
    check(view && view->isPlatformTypeSupported(kPlatformTypeHWND) == kResultOk, "HWND view");
    check(view->attached(parent, kPlatformTypeHWND) == kResultOk, "attach editor");
    ViewRect bounds{};
    check(view->getSize(&bounds) == kResultOk && bounds.getWidth() >= 400 && bounds.getHeight() >= 132,
          "editor dimensions");
    std::cout << "Windows VST3 editor attached at " << bounds.getWidth() << 'x' << bounds.getHeight()
              << std::endl;
    const auto end = GetTickCount64() + 4000;
    do {
        MSG msg{};
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        Sleep(5);
    } while (GetTickCount64() < end);
    check(GetWindow(parent, GW_CHILD) != nullptr, "embedded editor child window");
    check(view->removed() == kResultOk, "detach editor");
    view->release();
    DestroyWindow(parent);
    audioPoint->disconnect(editPoint);
    editPoint->disconnect(audioPoint);
    editPoint->release();
    audioPoint->release();
    controller->terminate();
    controller->release();
    std::cout << "PASS Windows VST3 editor attach, message dispatch and detach" << std::endl;
}
#endif
template <class T> void verify(IAudioProcessor* p, IComponent* c, double rate, int channels) {
    int precision = sizeof(T) == 4 ? kSample32 : kSample64;
    SpeakerArrangement layout = channels == 1 ? SpeakerArr::kMono : SpeakerArr::kStereo;
    check(p->setBusArrangements(&layout, 1, &layout, 1) == kResultOk, "unsupported bus layout");
    ProcessSetup setup{kRealtime, precision, 2048, rate};
    check(p->setupProcessing(setup) == kResultOk, "setup");
    c->activateBus(kAudio, kInput, 0, true);
    c->activateBus(kAudio, kOutput, 0, true);
    check(c->setActive(true) == kResultOk, "activation");
    p->setProcessing(true);
    check(p->getLatencySamples() == 0, "nonzero reported latency");
    for (int n : {1, 17, 64, 511, 1024, 2048}) {
        std::array<std::vector<T>, 2> input, output;
        T *in[2], *out[2];
        for (int ch = 0; ch < channels; ++ch) {
            input[ch].resize(n);
            output[ch].assign(n, T(-3));
            for (int i = 0; i < n; ++i)
                input[ch][i] = T(.74 * std::sin(i * .119 + ch * .71) + .19 * std::cos(i * .317));
            in[ch] = input[ch].data();
            out[ch] = output[ch].data();
        }
        auto reference = input;
        for (bool inplace : {false, true}) {
            AudioBusBuffers ins{}, outs{};
            ins.numChannels = outs.numChannels = channels;
            if constexpr (sizeof(T) == 4) {
                ins.channelBuffers32 = in;
                outs.channelBuffers32 = inplace ? in : out;
            } else {
                ins.channelBuffers64 = in;
                outs.channelBuffers64 = inplace ? in : out;
            }
            ProcessData data;
            data.processMode = kRealtime;
            data.symbolicSampleSize = precision;
            data.numSamples = n;
            data.numInputs = data.numOutputs = 1;
            data.inputs = &ins;
            data.outputs = &outs;
            check(p->process(data) == kResultOk, "process");
            for (int ch = 0; ch < channels; ++ch)
                check(std::memcmp(inplace ? in[ch] : out[ch], reference[ch].data(), n * sizeof(T)) == 0,
                      "nonidentical output");
        }
    }
    p->setProcessing(false);
    c->setActive(false);
}
} // namespace
int main(int argc, char** argv) {
    const auto mode = argc == 3 ? std::string_view(argv[2]) : std::string_view{};
    if (argc < 2 || argc > 3 || (argc == 3 && mode != "--editor" && mode != "--linked-tone"))
        return 2;
    try {
#ifdef _WIN32
        auto module = LoadLibraryA(argv[1]);
        auto symbol = [&](const char* s) { return GetProcAddress(module, s); };
        check(module, "load Windows module");
        check(reinterpret_cast<bool (*)()>(symbol("InitDll"))(), "InitDll");
#elif defined(__APPLE__)
        auto module = loadBundle(argv[1]);
        auto symbol = [&](const char* s) {
            auto name = ownCF(CFStringCreateWithCString(nullptr, s, kCFStringEncodingASCII));
            check(name != nullptr, "create VST3 symbol name");
            return CFBundleGetFunctionPointerForName(module.get(), name.get());
        };
        auto enter = reinterpret_cast<bool (*)(CFBundleRef)>(symbol("bundleEntry"));
        auto leave = reinterpret_cast<bool (*)()>(symbol("bundleExit"));
        check(enter && leave, "missing VST3 bundle entry or exit");
        check(enter(module.get()), "bundleEntry");
#else
        auto module = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
        if (!module)
            std::cerr << dlerror() << '\n';
        check(module, "load Linux module");
        auto symbol = [&](const char* s) { return dlsym(module, s); };
        check(reinterpret_cast<bool (*)(void*)>(symbol("ModuleEntry"))(module), "ModuleEntry");
#endif
        auto query = reinterpret_cast<IPluginFactory*(PLUGIN_API*)()>(symbol("GetPluginFactory"));
        check(query, "factory entry");
        auto* factory = query();
        check(factory, "factory");
        IComponent* component = nullptr;
        for (int i = 0; i < factory->countClasses(); ++i) {
            PClassInfo info{};
            if (factory->getClassInfo(i, &info) == kResultOk &&
                std::strcmp(info.category, kVstAudioEffectClass) == 0)
                factory->createInstance(info.cid, IComponent_iid, (void**)&component);
        }
        check(component, "create component");
        check(component->initialize(nullptr) == kResultOk, "initialize");
        IAudioProcessor* processor = nullptr;
        component->queryInterface(IAudioProcessor_iid, (void**)&processor);
        check(processor, "processor interface");
#ifdef _WIN32
        if (mode == "--editor")
            checkEditor(factory, component);
#else
        check(mode != "--editor", "HWND editor test requires Windows");
#endif
        if (mode == "--linked-tone")
            sendLinkedTone(component, processor);
        for (double rate : {44100., 48000., 96000., 192000.})
            for (int ch : {1, 2}) {
                verify<float>(processor, component, rate, ch);
                verify<double>(processor, component, rate, ch);
            }
        processor->release();
        component->terminate();
        component->release();
        factory->release();
#ifdef _WIN32
        reinterpret_cast<bool (*)()>(symbol("ExitDll"))();
        FreeLibrary(module);
#elif defined(__APPLE__)
        check(leave(), "bundleExit");
#else
        reinterpret_cast<bool (*)()>(symbol("ModuleExit"))();
        dlclose(module);
#endif
        std::cout << "PASS VST3 factory, mono/stereo, float/double, 4 rates, 6 blocks, in-place/separate "
                     "buffers; 192 processing calls, latency 0\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
