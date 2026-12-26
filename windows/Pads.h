// DOWNHILL for Windows - gamepads. Xbox and compatible pads through XInput; DualShock 4 and DualSense read directly from their HID reports.
#pragma once
#include "Compat.h"
#include <atomic>
#include <memory>
#include <thread>
#include <xinput.h>
#include "../src/Controller.h"

struct SonyPad {
    static bool known(unsigned vid, unsigned pid) {
        return vid == 0x054C && (pid == 0x05C4 || pid == 0x09CC || pid == 0x0BA0 || pid == 0x0CE6 || pid == 0x0DF2);
    }
    static bool dualSense(unsigned pid) { return pid == 0x0CE6 || pid == 0x0DF2; }
    // Over USB, and over Bluetooth in both the short and the full form.
    static bool parse(const uint8_t* b, size_t n, bool sense, PadReport& out) {
        using K = PadReport;
        const uint8_t *axis, *press;
        uint8_t l2, r2;
        if (n >= 10 && b[0] == 0x01 && !(sense && n == 64)) {
            axis = b + 1;
            press = b + 5;
            l2 = b[8];
            r2 = b[9];
        } else if (n >= 64 && b[0] == 0x11 && !sense) {
            axis = b + 3;
            press = b + 7;
            l2 = b[10];
            r2 = b[11];
        } else if (sense && ((n == 64 && b[0] == 0x01) || (n > 64 && b[0] == 0x31))) {
            const uint8_t* q = b[0] == 0x31 ? b + 1 : b;
            axis = q + 1;
            press = q + 8;
            l2 = q[5];
            r2 = q[6];
        } else
            return false;
        auto stick = [](uint8_t v) { return std::max(-1.f, (v - 127.5f) / 127.5f); };
        out.x = stick(axis[0]);
        out.y = -stick(axis[1]);
        out.rx = stick(axis[2]);
        out.ry = -stick(axis[3]);
        out.brake = l2 / 255.f;
        out.tuck = r2 / 255.f;
        static const unsigned HAT[9] = {K::Up, K::Up | K::Right, K::Right, K::Right | K::Down, K::Down, K::Down | K::Left, K::Left, K::Left | K::Up, 0};
        out.keys = HAT[std::min<int>(press[0] & 15, 8)] | (press[0] & 0x10 ? K::Watch : 0u) | (press[0] & 0x20 ? K::Jump : 0u) |
                   (press[0] & 0x40 ? K::Back : 0u) | (press[0] & 0x80 ? K::Save : 0u) | (press[1] & 0x01 ? K::Backflip : 0u) |
                   (press[1] & 0x02 ? K::Frontflip : 0u) | (press[1] & 0x20 ? K::Menu : 0u) | (press[1] & 0x10 ? K::View : 0u) |
                   (press[1] & 0x80 ? K::Stick : 0u) | (press[1] & 0x40 ? K::LStick : 0u);
        return true;
    }
};

struct Pads {
    typedef DWORD(WINAPI* GetState)(DWORD, XINPUT_STATE*);
    typedef DWORD(WINAPI* SetState)(DWORD, XINPUT_VIBRATION*);
    GetState get = nullptr;
    SetState set = nullptr;
    int slot = -1; // XInput user
    HANDLE sony = nullptr;
    bool sonySense = false;
    PadReport last;
    // Asking after a pad that is not there takes up to 13 ms, so a thread of its own does the asking, one at a time. What it shares
    // with us outlives us both
    struct Search {
        std::atomic<int> found{-1};
        std::atomic<bool> busy{false};
    };
    std::shared_ptr<Search> search = std::make_shared<Search>();
    double look = 0, still = 0;
    float strength = 1; // vibration, 0 to 1
    void open(HWND w) {
        HMODULE m = LoadLibraryExW(L"xinput1_4.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (!m)
            m = LoadLibraryExW(L"xinput9_1_0.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (m) {
            get = (GetState)(void*)GetProcAddress(m, "XInputGetState");
            set = (SetState)(void*)GetProcAddress(m, "XInputSetState");
        }
        RAWINPUTDEVICE d[2] = {{1, 5, RIDEV_DEVNOTIFY, w}, {1, 4, RIDEV_DEVNOTIFY, w}};
        RegisterRawInputDevices(d, 2, sizeof d[0]);
    }
    bool connected() const { return slot >= 0 || sony; }
    const PadLabels* labels() const { return sony ? &playstation : slot >= 0 ? &xbox : nullptr; }
    static PadReport from(const XINPUT_GAMEPAD& p) {
        using K = PadReport;
        auto on = [&](WORD b, unsigned k) { return p.wButtons & b ? k : 0u; };
        return {std::max(-1.f, p.sThumbLX / 32767.f), std::max(-1.f, p.sThumbLY / 32767.f), p.bLeftTrigger / 255.f, p.bRightTrigger / 255.f,
                on(XINPUT_GAMEPAD_X, K::Watch) | on(XINPUT_GAMEPAD_Y, K::Save) | on(XINPUT_GAMEPAD_A, K::Jump) | on(XINPUT_GAMEPAD_B, K::Back) |
                    on(XINPUT_GAMEPAD_START, K::Menu) | on(XINPUT_GAMEPAD_LEFT_SHOULDER, K::Backflip) | on(XINPUT_GAMEPAD_RIGHT_SHOULDER, K::Frontflip) |
                    on(XINPUT_GAMEPAD_DPAD_LEFT, K::Left) | on(XINPUT_GAMEPAD_DPAD_RIGHT, K::Right) | on(XINPUT_GAMEPAD_DPAD_UP, K::Up) |
                    on(XINPUT_GAMEPAD_DPAD_DOWN, K::Down) | on(XINPUT_GAMEPAD_BACK, K::View) | on(XINPUT_GAMEPAD_RIGHT_THUMB, K::Stick) |
                    on(XINPUT_GAMEPAD_LEFT_THUMB, K::LStick),
                std::max(-1.f, p.sThumbRX / 32767.f), std::max(-1.f, p.sThumbRY / 32767.f)};
    }
    enum Change { SAME, LOST, FOUND };
    Change poll(double t) {
        if (!get || sony)
            return SAME;
        XINPUT_STATE s{};
        if (slot >= 0) {
            if (get((DWORD)slot, &s) == ERROR_SUCCESS) {
                last = from(s.Gamepad);
                if (still && t > still)
                    rumble(0, 0, 0);
                return SAME;
            }
            slot = -1;
            last = {};
            return LOST;
        }
        if (const int f = search->found.exchange(-1); f >= 0 && get((DWORD)f, &s) == ERROR_SUCCESS) { // one that is there answers at once
            slot = f;
            last = from(s.Gamepad);
            return FOUND;
        }
        if (t < look || search->busy.exchange(true))
            return SAME;
        look = t + 2;
        std::thread([ask = get, q = search] {
            XINPUT_STATE s{};
            for (DWORD i = 0; i < 4; i++)
                if (ask(i, &s) == ERROR_SUCCESS) {
                    q->found = (int)i;
                    break;
                }
            q->busy = false;
        }).detach();
        return SAME;
    }
    void rumble(float low, float high, double until) {
        if (!set || slot < 0)
            return;
        XINPUT_VIBRATION v{(WORD)(low * strength * 65535), (WORD)(high * strength * 65535)};
        set((DWORD)slot, &v);
        still = low > 0 || high > 0 ? until : 0;
    }
    struct Pulse_ {
        float low = 0, high = 0;
        double until = 0;
    };
    Pulse_ pulses[4];
    void pulse(float low, float high, double t, double secs) {
        Pulse_* p = &pulses[0];
        for (auto& q : pulses)
            if (q.until < p->until)
                p = &q;
        *p = {low, high, t + secs};
    }
    void impact(float landing, bool collision, double t) {
        const float k = collision ? .82f : .16f + .46f * landing;
        pulse(k * (collision ? .8f : 1.f), collision ? k : k * .25f, t, collision ? .17 : .08 + .06 * landing);
    }
    // Once a frame: the steady feel of what the board is on, and over it whatever pulses are still running.
    void buzz(float low, float high, double t) {
        for (auto& p : pulses)
            if (t < p.until)
                low = mx(low, p.low), high = mx(high, p.high);
        if (low > 0 || high > 0)
            rumble(low, high, t + .1);
        else if (still)
            rumble(0, 0, 0);
    }
    void quiet() {
        for (auto& p : pulses)
            p = {};
        if (still)
            rumble(0, 0, 0);
    }
    // true when a Sony pad reported
    bool input(HRAWINPUT h, Change& c) {
        c = SAME;
        UINT n = 0;
        GetRawInputData(h, RID_INPUT, nullptr, &n, sizeof(RAWINPUTHEADER));
        std::vector<uint64_t> mem(n / 8 + 1);
        auto* r = reinterpret_cast<RAWINPUT*>(mem.data());
        if (!n || GetRawInputData(h, RID_INPUT, r, &n, sizeof(RAWINPUTHEADER)) != n || r->header.dwType != RIM_TYPEHID)
            return false;
        if (r->header.hDevice != sony) {
            RID_DEVICE_INFO i{};
            UINT z = i.cbSize = sizeof i;
            if (sony || slot >= 0 || GetRawInputDeviceInfoW(r->header.hDevice, RIDI_DEVICEINFO, &i, &z) == (UINT)-1 || !SonyPad::known(i.hid.dwVendorId, i.hid.dwProductId))
                return false;
            sony = r->header.hDevice;
            sonySense = SonyPad::dualSense(i.hid.dwProductId);
            c = FOUND;
        }
        bool any = false;
        for (DWORD k = 0; k < r->data.hid.dwCount; k++)
            any |= SonyPad::parse(r->data.hid.bRawData + k * r->data.hid.dwSizeHid, r->data.hid.dwSizeHid, sonySense, last);
        return any;
    }
    Change removed(HANDLE d) {
        if (d != sony || !sony)
            return SAME;
        sony = nullptr;
        last = {};
        return LOST;
    }
};
