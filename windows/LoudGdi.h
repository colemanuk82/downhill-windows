// DOWNHILL for Windows - the loud look where there is no card to draw with yet: the waiting window and the notices, painted by GDI
// with the same display face.
#pragma once
#include <windows.h>
#include "LoudFont.inc"

static HFONT loudFont(int px) {
    static DWORD n = 0;
    static const HANDLE had = AddFontMemResourceEx((void*)LOUD_Bangers, (DWORD)sizeof LOUD_Bangers, nullptr, &n); // for this program only
    (void)had;
    return CreateFontW(-px, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Bangers");
}
// a dark ground with two slanted stripes, and the words across it with a hard shadow
static void loudPaint(HDC d, RECT r, const wchar_t* words, HFONT face) {
    auto fill = [&](COLORREF c, const POINT* p) {
        HBRUSH b = CreateSolidBrush(c);
        HGDIOBJ was = SelectObject(d, b), pen = SelectObject(d, GetStockObject(NULL_PEN));
        Polygon(d, p, 4);
        SelectObject(d, pen), SelectObject(d, was);
        DeleteObject(b);
    };
    HBRUSH b = CreateSolidBrush(RGB(19, 11, 36));
    FillRect(d, &r, b);
    DeleteObject(b);
    const int w = r.right - r.left, h = r.bottom - r.top, t = h / 14 + 3, lean = w / 40 + 2;
    const POINT top[4] = {{0, 0}, {w, 0}, {w, t / 2}, {0, t + lean / 3}}, foot[4] = {{0, h - t / 2}, {w, h - t - lean / 3}, {w, h}, {0, h}};
    fill(RGB(255, 41, 122), top);
    fill(RGB(255, 217, 15), foot);
    SelectObject(d, face);
    SetBkMode(d, TRANSPARENT);
    RECT s = r;
    OffsetRect(&s, 3, 3);
    SetTextColor(d, RGB(255, 41, 122));
    DrawTextW(d, words, -1, &s, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    SetTextColor(d, RGB(255, 255, 255));
    DrawTextW(d, words, -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
}
