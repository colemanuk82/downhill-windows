// DOWNHILL for Windows - the sound device. A thread pulls 48 kHz stereo floats; Windows converts to whatever the device runs at.
#pragma once
#include "Compat.h"
#include <audioclient.h>
#include <mmdeviceapi.h>
#include <atomic>
#include <functional>
#include <string>
#include <thread>

class WasapiOut {
    std::thread t;
    std::atomic<bool> quit{false}, heard{false};
    template <class T> static void drop(T*& p) {
        if (p)
            p->Release();
        p = nullptr;
    }
    static std::wstring defaultId(IMMDeviceEnumerator* e) {
        IMMDevice* d = nullptr;
        LPWSTR s = nullptr;
        std::wstring r;
        if (SUCCEEDED(e->GetDefaultAudioEndpoint(eRender, eConsole, &d)) && SUCCEEDED(d->GetId(&s))) {
            r = s;
            CoTaskMemFree(s);
        }
        drop(d);
        return r;
    }
    // plays on the default device until it goes away, another becomes the default, or we stop
    void play(IMMDeviceEnumerator* e, const std::function<void(float*, int)>& fill) {
        const std::wstring id = defaultId(e);
        IMMDevice* d = nullptr;
        IAudioClient* c = nullptr;
        IAudioRenderClient* r = nullptr;
        HANDLE ev = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        WAVEFORMATEX f{};
        f.wFormatTag = 3; // WAVE_FORMAT_IEEE_FLOAT
        f.nChannels = 2;
        f.nSamplesPerSec = 48000;
        f.wBitsPerSample = 32;
        f.nBlockAlign = 8;
        f.nAvgBytesPerSec = 384000;
        const DWORD flags = AUDCLNT_STREAMFLAGS_EVENTCALLBACK | 0x80000000 | 0x08000000; // convert, at default quality
        UINT32 size = 0;
        BYTE* p = nullptr;
        if (!id.empty() && SUCCEEDED(e->GetDefaultAudioEndpoint(eRender, eConsole, &d)) &&
            SUCCEEDED(d->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, (void**)&c)) &&
            SUCCEEDED(c->Initialize(AUDCLNT_SHAREMODE_SHARED, flags, 300000, 0, &f, nullptr)) && SUCCEEDED(c->SetEventHandle(ev)) &&
            SUCCEEDED(c->GetBufferSize(&size)) && SUCCEEDED(c->GetService(__uuidof(IAudioRenderClient), (void**)&r)) && SUCCEEDED(c->Start())) {
            heard = true;
            ULONGLONG look = GetTickCount64() + 2000;
            while (!quit) {
                WaitForSingleObject(ev, 100);
                UINT32 used = 0;
                if (FAILED(c->GetCurrentPadding(&used)))
                    break;
                if (size > used) {
                    if (FAILED(r->GetBuffer(size - used, &p)))
                        break;
                    fill((float*)p, (int)(size - used));
                    r->ReleaseBuffer(size - used, 0);
                }
                if (GetTickCount64() > look) {
                    look = GetTickCount64() + 2000;
                    if (defaultId(e) != id)
                        break;
                }
            }
            c->Stop();
            heard = false;
        }
        drop(r);
        drop(c);
        drop(d);
        CloseHandle(ev);
    }

  public:
    bool playing() const { return heard; }
    explicit WasapiOut(std::function<void(float*, int)> fill) {
        t = std::thread([this, fill] {
            CoInitializeEx(nullptr, COINIT_MULTITHREADED);
            SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL);
            IMMDeviceEnumerator* e = nullptr;
            if (SUCCEEDED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, __uuidof(IMMDeviceEnumerator), (void**)&e)))
                while (!quit) {
                    play(e, fill);
                    for (int i = 0; i < 20 && !quit; i++)
                        Sleep(50); // no device, or it just changed: look again shortly
                }
            drop(e);
            CoUninitialize();
        });
    }
    ~WasapiOut() {
        quit = true;
        t.join();
    }
};
