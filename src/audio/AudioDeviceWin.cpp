#include "audio/AudioDevice.hpp"
#include <audioclient.h>
#include <atomic>
#include <mmdeviceapi.h>
#include <thread>
#include <vector>
#include <windows.h>
namespace starta {
struct AudioDevice::Impl {
    std::atomic<bool> running{false};
    std::thread worker;
    AudioMixer *mixer = nullptr;

    ~Impl() {
        running.store(false, std::memory_order_release);
        if (worker.joinable())
            worker.join();
    }
};

AudioDevice::AudioDevice(bool openOutput, std::uint32_t sampleRate) : mixer_(sampleRate) {
    if (!openOutput)
        return;
    auto impl = std::make_unique<Impl>();
    impl->mixer = &mixer_;
    impl->running.store(true, std::memory_order_release);

    std::atomic<int> ready{0}; // 0 = pending, 1 = ok, -1 = failed
    impl->worker = std::thread([inst = impl.get(), &ready]() {
        HRESULT hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        const bool comInit = SUCCEEDED(hr);
        IMMDeviceEnumerator *enumerator = nullptr;
        IMMDevice *device = nullptr;
        IAudioClient *client = nullptr;
        IAudioRenderClient *render = nullptr;
        WAVEFORMATEX *mixFmt = nullptr;
        HANDLE event = nullptr;
        bool started = false;

        auto cleanup = [&]() {
            if (started && client)
                client->Stop();
            if (event)
                CloseHandle(event);
            if (mixFmt)
                CoTaskMemFree(mixFmt);
            if (render)
                render->Release();
            if (client)
                client->Release();
            if (device)
                device->Release();
            if (enumerator)
                enumerator->Release();
            if (comInit)
                CoUninitialize();
        };

        if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL,
                                    __uuidof(IMMDeviceEnumerator),
                                    reinterpret_cast<void **>(&enumerator))) ||
            FAILED(enumerator->GetDefaultAudioEndpoint(eRender, eConsole, &device)) ||
            FAILED(device->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr,
                                    reinterpret_cast<void **>(&client))) ||
            FAILED(client->GetMixFormat(&mixFmt))) {
            ready.store(-1, std::memory_order_release);
            cleanup();
            return;
        }

        WAVEFORMATEXTENSIBLE fmt{};
        fmt.Format.wFormatTag = WAVE_FORMAT_EXTENSIBLE;
        fmt.Format.nChannels = 2;
        fmt.Format.nSamplesPerSec = inst->mixer->sampleRate();
        fmt.Format.wBitsPerSample = 32;
        fmt.Format.nBlockAlign = 8;
        fmt.Format.nAvgBytesPerSec = fmt.Format.nSamplesPerSec * 8;
        fmt.Format.cbSize = sizeof(WAVEFORMATEXTENSIBLE) - sizeof(WAVEFORMATEX);
        fmt.Samples.wValidBitsPerSample = 32;
        fmt.dwChannelMask = SPEAKER_FRONT_LEFT | SPEAKER_FRONT_RIGHT;
        fmt.SubFormat = KSDATAFORMAT_SUBTYPE_IEEE_FLOAT;

        constexpr REFERENCE_TIME bufferDuration = 200000; // 20 ms
        DWORD flags = AUDCLNT_STREAMFLAGS_EVENTCALLBACK | AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM |
                      AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY;
        event = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        if (!event ||
            FAILED(client->Initialize(AUDCLNT_SHAREMODE_SHARED, flags, bufferDuration, 0,
                                      &fmt.Format, nullptr)) ||
            FAILED(client->SetEventHandle(event)) ||
            FAILED(client->GetService(__uuidof(IAudioRenderClient),
                                      reinterpret_cast<void **>(&render)))) {
            ready.store(-1, std::memory_order_release);
            cleanup();
            return;
        }

        UINT32 bufferFrames = 0;
        client->GetBufferSize(&bufferFrames);
        if (FAILED(client->Start())) {
            ready.store(-1, std::memory_order_release);
            cleanup();
            return;
        }
        started = true;
        ready.store(1, std::memory_order_release);

        while (inst->running.load(std::memory_order_acquire)) {
            WaitForSingleObject(event, 40);
            UINT32 padding = 0;
            if (FAILED(client->GetCurrentPadding(&padding)))
                break;
            UINT32 avail = bufferFrames > padding ? bufferFrames - padding : 0;
            if (avail == 0)
                continue;
            BYTE *data = nullptr;
            if (SUCCEEDED(render->GetBuffer(avail, &data)) && data) {
                inst->mixer->renderFrames(reinterpret_cast<float *>(data), std::size_t(avail));
                render->ReleaseBuffer(avail, 0);
            }
        }
        cleanup();
    });

    while (ready.load(std::memory_order_acquire) == 0)
        std::this_thread::yield();
    if (ready.load(std::memory_order_acquire) == 1) {
        impl_ = std::move(impl);
        outputOpen_ = true;
    }
}

AudioDevice::~AudioDevice() { impl_.reset(); }
} // namespace starta
