#include "Sources.h"
#include "core/Deadline.h"
#if JUCE_WINDOWS
#include <windows.h>
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <ks.h>
#include <ksmedia.h>
#endif
namespace spectra {
using namespace juce;
Sources::Sources() : receiver(remote, true) {
    formats.registerBasicFormats();
}
Sources::~Sources() {
    stop();
}
void Sources::statusText(String s) {
    std::scoped_lock g(lock);
    status = std::move(s);
}
String Sources::label() const {
    if (active == Plugin)
        return receiver.failed()
                   ? "Link unavailable"
                   : "Plugin link " + String::charToString(juce_wchar('A' + std::max(0, slot() - 1)));
    std::scoped_lock g(lock);
    return status;
}
void Sources::stop() {
    running = false;
    if (thread.joinable())
        thread.join();
    if (active == Device) {
        manager.removeAudioCallback(this);
        manager.closeAudioDevice();
    }
    receiver.select(0);
}
void Sources::select(Kind mode, int slotNumber, File file, String device) {
    stop();
    active = mode;
    selectedDevice = mode == Device ? device : String{};
    currentFile = mode == FileInput ? file : File{};
    engine.begin(48000, 2);
    if (mode == Off) {
        statusText("Input off");
        return;
    }
    running = true;
    if (mode == Plugin) {
        receiver.select(slotNumber);
        return;
    }
    if (mode == FileInput) {
        statusText("Opening file");
        thread = std::thread([this, file] { readFile(file); });
        return;
    }
    if (mode == System) {
        statusText("System output");
        thread = std::thread([this] { captureSystem(); });
        return;
    }
    statusText("Opening input");
    // A preferred-device wildcard may silently select a different microphone.
    // Use an exact, input-only setup, including on the first open after launch.
    AudioDeviceManager::AudioDeviceSetup setup;
    if (selectedDevice.isNotEmpty()) {
        if (!hasExactInput(devices(), selectedDevice)) {
            statusText("Input missing / retry");
            return;
        }
        setup.inputDeviceName = selectedDevice;
    }
    auto error = manager.initialise(2, 0, nullptr, false, {}, &setup);
    auto* input = manager.getCurrentAudioDevice();
    if (error.isNotEmpty() || !input || !input->isOpen() || input->getActiveInputChannels().isZero() ||
        (selectedDevice.isNotEmpty() && manager.getAudioDeviceSetup().inputDeviceName != selectedDevice)) {
        manager.closeAudioDevice();
        statusText("Input unavailable");
        return;
    }
    manager.addAudioCallback(this);
}
StringArray Sources::devices() {
    manager.getAvailableDeviceTypes();
    if (auto* t = manager.getCurrentDeviceTypeObject()) {
        t->scanForDevices();
        return t->getDeviceNames(true);
    }
    return {};
}
void Sources::audioDeviceAboutToStart(AudioIODevice* device) {
    engine.begin(device->getCurrentSampleRate(), device->getActiveInputChannels().countNumberOfSetBits());
    statusText(device->getName());
}
void Sources::audioDeviceStopped() {
    statusText("Input stopped");
}
void Sources::audioDeviceIOCallbackWithContext(const float* const* in, int n, float* const* out, int outputs,
                                               int frames, const AudioIODeviceCallbackContext&) {
    for (int i = 0; i < outputs; ++i)
        if (out[i])
            std::fill_n(out[i], frames, 0.f);
    if (n && in[0])
        engine.tap(in[0], n > 1 ? in[1] : nullptr, frames);
}
void Sources::readFile(File file) {
    std::unique_ptr<AudioFormatReader> reader(formats.createReaderFor(file));
    if (!reader || reader->sampleRate < 8000 || reader->sampleRate > 384000 || !reader->numChannels ||
        reader->lengthInSamples < 1) {
        statusText("Unreadable audio file");
        return;
    }
    int chans = std::min(2, int(reader->numChannels));
    double sr = reader->sampleRate;
    engine.begin(sr, chans);
    statusText(file.getFileName());
    const int quantum = std::clamp(int(sr / 375), 32, 512);
    AudioBuffer<float> buffer(chans, quantum);
    int64 pos = 0;
    Deadline clock;
    auto next = std::chrono::steady_clock::now();
    while (running) {
        int n = int(std::min<int64>(quantum, reader->lengthInSamples - pos));
        if (!reader->read(&buffer, 0, n, pos, true, chans > 1)) {
            statusText("Audio file read error");
            return;
        }
        engine.tap(buffer.getReadPointer(0), chans > 1 ? buffer.getReadPointer(1) : nullptr, n);
        pos += n;
        if (pos == reader->lengthInSamples) {
            if (!loop) {
                statusText("File ended");
                return;
            }
            pos = 0;
        }
        next += std::chrono::nanoseconds(int64(1.e9 * n / sr));
        clock.waitUntil(next);
    }
}
#if JUCE_WINDOWS
namespace {
template <class T> struct Com {
    T* p = nullptr;
    ~Com() {
        if (p)
            p->Release();
    }
    T* operator->() const { return p; }
    T** out() { return &p; }
};
struct AllocatedFormat {
    WAVEFORMATEX* p = nullptr;
    ~AllocatedFormat() { CoTaskMemFree(p); }
};
float pcm(const BYTE* p, int bytes, bool fp) {
    if (fp && bytes == 4) {
        float f;
        std::memcpy(&f, p, 4);
        return f;
    }
    if (fp && bytes == 8) {
        double d;
        std::memcpy(&d, p, 8);
        return float(d);
    }
    if (bytes == 1)
        return (int(*p) - 128) / 128.f;
    if (bytes == 2) {
        int16_t s;
        std::memcpy(&s, p, 2);
        return s / 32768.f;
    }
    if (bytes == 3) {
        int s = p[0] | (int(p[1]) << 8) | (int(p[2]) << 16);
        if (s & 0x800000)
            s -= 0x1000000;
        return s / 8388608.f;
    }
    int32_t s;
    std::memcpy(&s, p, 4);
    return float(s / 2147483648.0);
}
String deviceId(IMMDevice* d) {
    LPWSTR id = nullptr;
    if (FAILED(d->GetId(&id)))
        return {};
    String value(id);
    CoTaskMemFree(id);
    return value;
}
} // namespace
void Sources::captureSystem() {
    HRESULT init = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    if (FAILED(init)) {
        statusText("WASAPI unavailable");
        return;
    }
    auto session = [&]() {
        Com<IMMDeviceEnumerator> enumerator;
        if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL,
                                    __uuidof(IMMDeviceEnumerator), (void**)enumerator.out())))
            return;
        Com<IMMDevice> device;
        if (FAILED(enumerator->GetDefaultAudioEndpoint(eRender, eMultimedia, device.out())))
            return;
        String endpoint = deviceId(device.p);
        Com<IAudioClient> client;
        Com<IAudioCaptureClient> capture;
        AllocatedFormat format;
        if (FAILED(device->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, (void**)client.out())) ||
            FAILED(client->GetMixFormat(&format.p)))
            return;
        auto* wf = format.p;
        int tag = wf->wFormatTag;
        if (tag == WAVE_FORMAT_EXTENSIBLE && wf->cbSize >= 22) {
            const auto& sub = reinterpret_cast<WAVEFORMATEXTENSIBLE*>(wf)->SubFormat;
            tag = IsEqualGUID(sub, KSDATAFORMAT_SUBTYPE_IEEE_FLOAT) ? WAVE_FORMAT_IEEE_FLOAT
                  : IsEqualGUID(sub, KSDATAFORMAT_SUBTYPE_PCM)      ? WAVE_FORMAT_PCM
                                                                    : 0;
        }
        int bytes = wf->wBitsPerSample / 8;
        bool fp = tag == WAVE_FORMAT_IEEE_FLOAT;
        if (!wf->nChannels || (!fp && tag != WAVE_FORMAT_PCM) ||
            (fp ? bytes != 4 && bytes != 8 : bytes < 1 || bytes > 4) || wf->nBlockAlign < wf->nChannels * bytes)
            return;
        if (FAILED(client->Initialize(AUDCLNT_SHAREMODE_SHARED, AUDCLNT_STREAMFLAGS_LOOPBACK, 200000, 0, wf,
                                      nullptr)) ||
            FAILED(client->GetService(__uuidof(IAudioCaptureClient), (void**)capture.out())) ||
            FAILED(client->Start()))
            return;
        engine.begin(wf->nSamplesPerSec, std::min(2, int(wf->nChannels)));
        statusText("System output");
        auto poll = std::chrono::steady_clock::now();
        std::array<float, 256> l{}, r{};
        while (running) {
            UINT32 pending = 0;
            if (FAILED(capture->GetNextPacketSize(&pending)))
                break;
            if (pending) {
                BYTE* data = nullptr;
                UINT32 frames = 0;
                DWORD flags = 0;
                if (FAILED(capture->GetBuffer(&data, &frames, &flags, nullptr, nullptr)))
                    break;
                if (flags & AUDCLNT_BUFFERFLAGS_DATA_DISCONTINUITY)
                    engine.restartMeasurement();
                for (UINT32 at = 0; at < frames;) {
                    const int n = int(std::min<UINT32>(frames - at, 256));
                    for (int i = 0; i < n; ++i) {
                        if (flags & AUDCLNT_BUFFERFLAGS_SILENT || !data) {
                            l[i] = r[i] = 0;
                            continue;
                        }
                        const BYTE* s = data + (at + i) * wf->nBlockAlign;
                        l[i] = pcm(s, bytes, fp);
                        r[i] = wf->nChannels > 1 ? pcm(s + bytes, bytes, fp) : l[i];
                    }
                    engine.tap(l.data(), r.data(), n);
                    at += n;
                }
                if (FAILED(capture->ReleaseBuffer(frames)))
                    break;
            } else
                std::this_thread::sleep_for(std::chrono::milliseconds(4));
            if (std::chrono::steady_clock::now() - poll > std::chrono::seconds(2)) {
                poll = std::chrono::steady_clock::now();
                Com<IMMDevice> current;
                if (FAILED(enumerator->GetDefaultAudioEndpoint(eRender, eMultimedia, current.out())) ||
                    deviceId(current.p) != endpoint)
                    break;
            }
        }
        client->Stop();
    };
    while (running) {
        session();
        if (!running)
            break;
        statusText("Reconnecting output");
        for (int i = 0; i < 15 && running; ++i)
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    CoUninitialize();
}
#elif !JUCE_MAC
void Sources::captureSystem() {
    statusText("Select an input");
}
#endif
} // namespace spectra
