// DOWNHILL for Windows - headers in an order that keeps the short names in Shared.metal away from the system's, and half floats.
#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <cstdint>
#include <cstring>
#undef near
#undef far
#undef small
#undef ERROR
struct Half { // IEEE half, rounded to nearest. Only ever filled and handed to the GPU
    uint16_t v = 0;
    Half() = default;
    Half(float f) {
        uint32_t x;
        memcpy(&x, &f, 4);
        const uint16_t s = (uint16_t)((x >> 16) & 0x8000);
        const int e = (int)((x >> 23) & 255) - 112;
        uint32_t m = x & 0x7fffff;
        if (e >= 31)
            v = (uint16_t)(s | 0x7bff);
        else if (e <= 0) {
            if (e < -10) {
                v = s;
                return;
            }
            m |= 0x800000;
            const int k = 14 - e;
            v = (uint16_t)(s | ((m + (1u << (k - 1))) >> k));
        } else
            v = (uint16_t)(s | (((uint32_t)e << 10) + ((m + 0x1000) >> 13)));
    }
};
#define __fp16 Half
