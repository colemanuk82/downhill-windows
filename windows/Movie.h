// DOWNHILL for Windows - H.264/AAC export through Media Foundation, with the same contract as src/Movie.h. Keep all calls on one worker.
#pragma once
#include "Compat.h"
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <mferror.h>
#include <codecapi.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

static std::wstring wide(const std::string& s) {
    std::wstring w((size_t)MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, nullptr, 0), 0);
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, &w[0], (int)w.size());
    w.resize(w.size() - 1);
    return w;
}

class Movie {
  public:
    std::string error;
    Movie() = default;
    Movie(const Movie&) = delete;
    Movie& operator=(const Movie&) = delete;
    ~Movie() { cancel(); }

    bool start(const std::string& path, int width, int height, int fps = 30) {
        cancel();
        error.clear();
        if (path.empty() || width < 16 || height < 16 || width > 4096 || height > 4096 || ((width | height) & 1) || fps <= 0 || fps > 120 ||
            sampleRate % fps)
            return fail("Invalid movie path, size or frame rate");
        destination = wide(path);
        if (GetFileAttributesW(destination.c_str()) != INVALID_FILE_ATTRIBUTES)
            return fail("A file with this name already exists");
        // The functions are looked up at run time: Windows N has no Media Foundation, and the game should still start there.
        HMODULE plat = LoadLibraryExW(L"mfplat.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32), rw = LoadLibraryExW(L"mfreadwrite.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        auto get = [](HMODULE m, const char* n, auto& f) { f = m ? reinterpret_cast<std::remove_reference_t<decltype(f)>>((void*)GetProcAddress(m, n)) : nullptr; };
        get(plat, "MFStartup", startup);
        get(plat, "MFShutdown", shutdown);
        get(plat, "MFCreateMediaType", mediaType);
        get(plat, "MFCreateMemoryBuffer", memory);
        get(plat, "MFCreateSample", sample);
        get(plat, "MFCreateAttributes", attributes);
        get(rw, "MFCreateSinkWriterFromURL", sink);
        if (!startup || !shutdown || !mediaType || !memory || !sample || !attributes || !sink)
            return fail("Saving replays needs the Windows Media Feature Pack");
        CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        if (FAILED(startup(MF_VERSION, MFSTARTUP_LITE)))
            return fail("Media Foundation did not start");
        started = true;
        const size_t cut = destination.find_last_of(L"\\/");
        pending = (cut == std::wstring::npos ? L"" : destination.substr(0, cut + 1)) + L"downhill-" + std::to_wstring(GetCurrentProcessId()) + L"-" +
                  std::to_wstring(GetTickCount64()) + L".mp4";
        w = width;
        h = height;
        rate = fps;
        frame = 0;
        IMFAttributes* a = nullptr;
        attributes(&a, 2);
        a->SetUINT32(MF_READWRITE_ENABLE_HARDWARE_TRANSFORMS, TRUE);
        a->SetUINT32(MF_SINK_WRITER_DISABLE_THROTTLING, TRUE);
        HRESULT r = sink(pending.c_str(), nullptr, a, &writer);
        a->Release();
        if (FAILED(r))
            return fail("Cannot open the replay file", r);
        const UINT32 bits = (UINT32)std::clamp(int(double(w) * h * rate * .40), 1000000, 80000000);
        IMFMediaType *o = nullptr, *i = nullptr;
        auto picture = [&](IMFMediaType* t) {
            t->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
            t->SetUINT32(MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive);
            t->SetUINT64(MF_MT_FRAME_SIZE, (UINT64)w << 32 | (UINT32)h);
            t->SetUINT64(MF_MT_FRAME_RATE, (UINT64)rate << 32 | 1);
            t->SetUINT64(MF_MT_PIXEL_ASPECT_RATIO, (UINT64)1 << 32 | 1);
            t->SetUINT32(MF_MT_VIDEO_PRIMARIES, MFVideoPrimaries_BT709);
            t->SetUINT32(MF_MT_TRANSFER_FUNCTION, MFVideoTransFunc_709);
            t->SetUINT32(MF_MT_YUV_MATRIX, MFVideoTransferMatrix_BT709);
            t->SetUINT32(MF_MT_VIDEO_NOMINAL_RANGE, MFNominalRange_16_235);
        };
        mediaType(&o);
        picture(o);
        o->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_H264);
        o->SetUINT32(MF_MT_AVG_BITRATE, bits);
        o->SetUINT32(MF_MT_MPEG2_PROFILE, eAVEncH264VProfile_High);
        r = writer->AddStream(o, &video);
        o->Release();
        if (SUCCEEDED(r)) {
            mediaType(&i); // NV12, converted here so that the colours are BT.709 whichever encoder takes it
            picture(i);
            i->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_NV12);
            i->SetUINT32(MF_MT_DEFAULT_STRIDE, (UINT32)w);
            r = writer->SetInputMediaType(video, i, nullptr);
            i->Release();
        }
        if (FAILED(r))
            return fail("H.264 encoding unavailable", r);
        auto sound = [&](IMFMediaType* t, UINT32 depth) {
            t->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio);
            t->SetUINT32(MF_MT_AUDIO_NUM_CHANNELS, 2);
            t->SetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, sampleRate);
            t->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, depth);
        };
        mediaType(&o);
        sound(o, 16);
        o->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_AAC);
        o->SetUINT32(MF_MT_AUDIO_AVG_BYTES_PER_SECOND, 24000);
        r = writer->AddStream(o, &audio);
        o->Release();
        if (SUCCEEDED(r)) {
            mediaType(&i);
            sound(i, 16);
            i->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_PCM);
            i->SetUINT32(MF_MT_AUDIO_BLOCK_ALIGNMENT, 4);
            i->SetUINT32(MF_MT_AUDIO_AVG_BYTES_PER_SECOND, sampleRate * 4);
            r = writer->SetInputMediaType(audio, i, nullptr);
            i->Release();
        }
        if (FAILED(r))
            return fail("AAC encoding unavailable", r);
        r = writer->BeginWriting();
        return SUCCEEDED(r) || fail("Cannot start the replay encoder", r);
    }

    // Both tracks use the same integer frame clock. Provide 48000 / fps stereo sample pairs per frame.
    bool push(const void* bgra, size_t bytesPerRow, const float* interleavedStereo) {
        if (!writer || !bgra || bytesPerRow < size_t(w) * 4 || !interleavedStereo)
            return fail("Missing replay video or audio");
        const LONGLONG from = frame * 10000000ll / rate, to = (frame + 1) * 10000000ll / rate;
        HRESULT r = write(video, (DWORD)(w * h * 3 / 2), from, to - from, [&](BYTE* d) {
            const uint8_t* s = static_cast<const uint8_t*>(bgra);
            for (int y = 0; y < h; y++) {
                const uint8_t* p = s + y * bytesPerRow;
                BYTE* o = d + y * w;
                for (int x = 0; x < w; x++, p += 4)
                    o[x] = (BYTE)((p[2] * 11966 + p[1] * 40254 + p[0] * 4064 + (16 << 16) + 32768) >> 16);
            }
            for (int y = 0; y < h; y += 2) {
                const uint8_t *p = s + y * bytesPerRow, *q = p + bytesPerRow;
                BYTE* o = d + w * h + (y / 2) * w;
                for (int x = 0; x < w; x += 2, p += 8, q += 8) {
                    const int R = p[2] + p[6] + q[2] + q[6], G = p[1] + p[5] + q[1] + q[5], B = p[0] + p[4] + q[0] + q[4];
                    o[x] = (BYTE)std::clamp((-6596 * R - 22189 * G + 28784 * B + (128 << 18) + 131072) >> 18, 0, 255);
                    o[x + 1] = (BYTE)std::clamp((28784 * R - 26145 * G - 2639 * B + (128 << 18) + 131072) >> 18, 0, 255);
                }
            }
        });
        if (FAILED(r))
            return fail("Cannot encode a replay frame", r);
        const int n = sampleRate / rate;
        r = write(audio, (DWORD)n * 4, from, to - from, [&](BYTE* d) {
            int16_t* o = (int16_t*)d;
            for (int k = 0; k < n * 2; k++)
                o[k] = (int16_t)std::lround(std::clamp(interleavedStereo[k], -1.f, 1.f) * 32767);
        });
        if (FAILED(r))
            return fail("Cannot encode replay audio", r);
        ++frame;
        return true;
    }

    bool finish() {
        if (!writer || !frame)
            return fail("No replay to save");
        HRESULT r = writer->Finalize();
        if (FAILED(r))
            return fail("Cannot finish writing the replay", r);
        writer->Release();
        writer = nullptr;
        if (!MoveFileExW(pending.c_str(), destination.c_str(), 0)) // never over an existing file
            return fail("Cannot name the finished replay");
        pending.clear();
        cancel();
        return true;
    }

    void cancel() {
        if (writer)
            writer->Release();
        writer = nullptr;
        if (!pending.empty())
            DeleteFileW(pending.c_str());
        pending.clear();
        if (started) {
            shutdown();
            CoUninitialize();
        }
        started = false;
    }

  private:
    static constexpr int sampleRate = 48000;
    int w = 0, h = 0, rate = 0;
    int64_t frame = 0;
    bool started = false;
    std::wstring destination, pending;
    IMFSinkWriter* writer = nullptr;
    DWORD video = 0, audio = 0;
    decltype(&MFStartup) startup = nullptr;
    decltype(&MFShutdown) shutdown = nullptr;
    decltype(&MFCreateMediaType) mediaType = nullptr;
    decltype(&MFCreateMemoryBuffer) memory = nullptr;
    decltype(&MFCreateSample) sample = nullptr;
    decltype(&MFCreateAttributes) attributes = nullptr;
    decltype(&MFCreateSinkWriterFromURL) sink = nullptr;

    template <class F> HRESULT write(DWORD stream, DWORD bytes, LONGLONG at, LONGLONG length, F fill) {
        IMFMediaBuffer* b = nullptr;
        IMFSample* s = nullptr;
        BYTE* d = nullptr;
        HRESULT r = memory(bytes, &b);
        if (SUCCEEDED(r) && SUCCEEDED(r = b->Lock(&d, nullptr, nullptr))) {
            fill(d);
            b->Unlock();
            b->SetCurrentLength(bytes);
            if (SUCCEEDED(r = sample(&s))) {
                s->AddBuffer(b);
                s->SetSampleTime(at);
                s->SetSampleDuration(length);
                r = writer->WriteSample(stream, s);
            }
        }
        if (s)
            s->Release();
        if (b)
            b->Release();
        return r;
    }
    bool fail(const char* what, HRESULT r = S_OK) {
        error = what;
        if (FAILED(r)) {
            char t[32];
            snprintf(t, sizeof t, " (0x%08lX)", (unsigned long)r);
            error += t;
        }
        cancel();
        return false;
    }
};
