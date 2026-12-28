#include "wasapi_capture.h"

#include "sample_format.h"

#include <windows.h>

// The order matters: initguid.h makes the property keys below real definitions, and
// their header needs mmdeviceapi.h.
#include <initguid.h>
#include <mmdeviceapi.h>

#include <functiondiscoverykeys_devpkey.h>

#include <audioclient.h>
#include <avrt.h>
#include <ksmedia.h>
#include <wrl/client.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <optional>

namespace taureon::herschel {

namespace {

using Microsoft::WRL::ComPtr;

std::string Utf8(const wchar_t* text) {
    if(!text || !*text)
        return {};
    const int size = WideCharToMultiByte(CP_UTF8, 0, text, -1, nullptr, 0, nullptr, nullptr);
    std::string result(static_cast<std::size_t>(std::max(size, 1)), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text, -1, result.data(), size, nullptr, nullptr);
    result.pop_back(); // the terminator
    return result;
}

std::wstring Wide(const std::string& text) {
    if(text.empty())
        return {};
    const int length = static_cast<int>(text.size());
    const int size = MultiByteToWideChar(CP_UTF8, 0, text.data(), length, nullptr, 0);
    std::wstring result(static_cast<std::size_t>(std::max(size, 0)), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.data(), length, result.data(), size);
    return result;
}

struct ComScope {
    ComScope() : initialized(SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED))) {}
    ~ComScope() {
        if(initialized)
            CoUninitialize();
    }
    const bool initialized;
};

struct MixFormat {
    WAVEFORMATEX* format = nullptr;
    ~MixFormat() { CoTaskMemFree(format); }
};

struct EventHandle {
    HANDLE handle = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    ~EventHandle() {
        if(handle)
            CloseHandle(handle);
    }
};

struct ProAudioThread {
    DWORD index = 0;
    HANDLE task = AvSetMmThreadCharacteristicsW(L"Pro Audio", &index);
    ~ProAudioThread() {
        if(task)
            AvRevertMmThreadCharacteristics(task);
    }
};

std::optional<SampleFormat> FormatOf(const WAVEFORMATEX& format) {
    bool is_float = format.wFormatTag == WAVE_FORMAT_IEEE_FLOAT;
    bool is_pcm = format.wFormatTag == WAVE_FORMAT_PCM;
    if(format.wFormatTag == WAVE_FORMAT_EXTENSIBLE) {
        const auto& extended = reinterpret_cast<const WAVEFORMATEXTENSIBLE&>(format);
        is_float = extended.SubFormat == KSDATAFORMAT_SUBTYPE_IEEE_FLOAT;
        is_pcm = extended.SubFormat == KSDATAFORMAT_SUBTYPE_PCM;
    }
    if(is_float && format.wBitsPerSample == 32)
        return SampleFormat::kFloat32;
    if(is_pcm && format.wBitsPerSample == 16)
        return SampleFormat::kInt16;
    if(is_pcm && format.wBitsPerSample == 24)
        return SampleFormat::kInt24;
    if(is_pcm && format.wBitsPerSample == 32)
        return SampleFormat::kInt32;
    return std::nullopt;
}

std::string Reason(HRESULT result) {
    switch(result) {
        case AUDCLNT_E_DEVICE_IN_USE: return "another program uses it exclusively";
        case AUDCLNT_E_DEVICE_INVALIDATED: return "the device was removed or changed";
        case E_ACCESSDENIED: return "Windows does not allow recording (privacy settings)";
        case HRESULT_FROM_WIN32(ERROR_NOT_FOUND): return "the device does not exist";
        default: break;
    }
    char text[32];
    std::snprintf(text, sizeof(text), "error %08lX", static_cast<unsigned long>(result));
    return text;
}

} // namespace

std::vector<CaptureDevice> ListCaptureDevices() {
    std::vector<CaptureDevice> devices;
    const ComScope com;
    ComPtr<IMMDeviceEnumerator> enumerator;
    ComPtr<IMMDeviceCollection> collection;
    UINT count = 0;
    if(FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL,
                               IID_PPV_ARGS(&enumerator)))
       || FAILED(enumerator->EnumAudioEndpoints(eCapture, DEVICE_STATE_ACTIVE, &collection))
       || FAILED(collection->GetCount(&count)))
        return devices;
    for(UINT i = 0; i < count; ++i) {
        ComPtr<IMMDevice> device;
        ComPtr<IPropertyStore> properties;
        LPWSTR id = nullptr;
        if(FAILED(collection->Item(i, &device)) || FAILED(device->GetId(&id)))
            continue;
        CaptureDevice entry;
        entry.id = Utf8(id);
        CoTaskMemFree(id);
        if(SUCCEEDED(device->OpenPropertyStore(STGM_READ, &properties))) {
            PROPVARIANT value;
            PropVariantInit(&value);
            if(SUCCEEDED(properties->GetValue(PKEY_Device_FriendlyName, &value))
               && value.vt == VT_LPWSTR)
                entry.name = Utf8(value.pwszVal);
            PropVariantClear(&value);
            // The format Windows is set to; read here without starting the device.
            if(SUCCEEDED(properties->GetValue(PKEY_AudioEngine_DeviceFormat, &value))
               && value.vt == VT_BLOB && value.blob.cbSize >= sizeof(WAVEFORMATEX)) {
                const auto* format = reinterpret_cast<const WAVEFORMATEX*>(value.blob.pBlobData);
                entry.channels = format->nChannels;
                entry.sample_rate = format->nSamplesPerSec;
            }
            PropVariantClear(&value);
        }
        if(entry.name.empty())
            entry.name = "Recording device " + std::to_string(i + 1);
        devices.push_back(std::move(entry));
    }
    return devices;
}

void WasapiCapture::Start(const std::string& device_id, std::uint32_t first_channel,
                          double sample_rate, std::uint32_t target_fill) {
    Stop();
    queue_.Restart(target_fill);
    stop_event_ = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if(!stop_event_) {
        SetStatus(State::kFailed, "Audio return: Windows gave no event.");
        return;
    }
    SetStatus(State::kStarting, "Audio return: opening the device …");
    thread_ = std::thread(&WasapiCapture::Run, this, Wide(device_id), first_channel, sample_rate);
}

void WasapiCapture::Stop() {
    if(thread_.joinable()) {
        SetEvent(stop_event_);
        thread_.join();
        queue_.Restart(0); // nothing old is played after a pause
    }
    if(stop_event_) {
        CloseHandle(stop_event_);
        stop_event_ = nullptr;
    }
    SetStatus(State::kOff, {});
}

WasapiCapture::Status WasapiCapture::status() const {
    const std::scoped_lock lock(mutex_);
    return status_;
}

void WasapiCapture::SetStatus(State state, std::string message) {
    const std::scoped_lock lock(mutex_);
    status_ = {state, std::move(message)};
}

void WasapiCapture::Run(std::wstring device_id, std::uint32_t first_channel, double sample_rate) {
    const auto fail = [this](const std::string& text) {
        SetStatus(State::kFailed, "Audio return: " + text + ".");
    };
    const ComScope com;
    ComPtr<IMMDeviceEnumerator> enumerator;
    ComPtr<IMMDevice> device;
    ComPtr<IAudioClient> client;
    ComPtr<IAudioCaptureClient> capture;
    MixFormat mix;
    const EventHandle ready;

    HRESULT result = CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL,
                                      IID_PPV_ARGS(&enumerator));
    if(SUCCEEDED(result))
        result = enumerator->GetDevice(device_id.c_str(), &device);
    if(SUCCEEDED(result))
        result = device->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, &client);
    if(SUCCEEDED(result))
        result = client->GetMixFormat(&mix.format);
    if(FAILED(result))
        return fail(Reason(result));

    const std::optional<SampleFormat> format = FormatOf(*mix.format);
    const std::uint32_t channels = mix.format->nChannels;
    if(!format || channels == 0)
        return fail("the device has an unknown sample format");
    if(std::abs(sample_rate - mix.format->nSamplesPerSec) > 0.5)
        return fail("Windows runs the device at " + std::to_string(mix.format->nSamplesPerSec)
                    + " Hz, the project at " + std::to_string(std::lround(sample_rate))
                    + " Hz; set both to the same rate");
    if(first_channel >= channels)
        return fail("the device has only " + std::to_string(channels) + " channels");

    result = client->Initialize(AUDCLNT_SHAREMODE_SHARED, AUDCLNT_STREAMFLAGS_EVENTCALLBACK, 0, 0,
                                mix.format, nullptr);
    if(SUCCEEDED(result))
        result = client->SetEventHandle(ready.handle);
    if(SUCCEEDED(result))
        result = client->GetService(IID_PPV_ARGS(&capture));
    UINT32 buffer_frames = 0;
    if(SUCCEEDED(result))
        result = client->GetBufferSize(&buffer_frames);
    if(FAILED(result))
        return fail(Reason(result));
    std::vector<float> stereo(2 * std::size_t{std::max<UINT32>(buffer_frames, 1)});

    const ProAudioThread priority;
    result = client->Start();
    if(FAILED(result))
        return fail(Reason(result));
    SetStatus(State::kRunning, "Audio return: running.");

    const HANDLE events[] = {stop_event_, ready.handle};
    while(WaitForMultipleObjects(2, events, FALSE, 1000) != WAIT_OBJECT_0) {
        for(;;) {
            BYTE* data = nullptr;
            UINT32 frames = 0;
            DWORD flags = 0;
            result = capture->GetBuffer(&data, &frames, &flags, nullptr, nullptr);
            if(result == AUDCLNT_S_BUFFER_EMPTY || FAILED(result))
                break;
            const UINT32 used = std::min<UINT32>(frames, buffer_frames);
            if(flags & AUDCLNT_BUFFERFLAGS_SILENT)
                std::fill_n(stereo.begin(), 2 * std::size_t{used}, 0.0f);
            else
                PickStereo(data, used, channels, first_channel, *format, stereo.data());
            queue_.Push(stereo.data(), used);
            result = capture->ReleaseBuffer(frames);
            if(FAILED(result))
                break;
        }
        if(FAILED(result)) {
            client->Stop();
            return fail(Reason(result));
        }
    }
    client->Stop();
}

} // namespace taureon::herschel
