// DOWNHILL for Windows - the loud look: its colours, and the big lettering. Two display faces are turned at start-up into pictures of
// how far each dot lies from a letter's edge, so one small sheet gives outlines, shadows and crisp letters at any size. The sheet is
// made on its own thread and laid at the foot of the glyph atlas. The stickers and words drawn with it are in LoudParts.h.
#pragma once
#include "Font.h"
#include "AdFonts.inc"
#include "LoudFont.inc"
#include <future>
#include <map>

namespace loud {
enum { BANGERS, CHANGO, NFACE }; // slanted comic capitals for nearly everything; very fat round ones for GLOW and FROST
static const float EM[NFACE] = {112, 128}, SPREAD[NFACE] = {14, 20}; // of the sheet, in its own dots

struct Glyph {
    int x = 0, y = 0, w = 0, h = 0; // on the sheet, the spread all round included
    float ox = 0, oy = 0, adv = 0;  // from the pen to its top left, and on to the next
};
// squared distance along a line to the nearest nought (Felzenszwalb and Huttenlocher)
static void edt(float* f, int n, int step, std::vector<float>& d, std::vector<int>& v, std::vector<float>& z) {
    int k = 0;
    v[0] = 0, z[0] = -1e20f, z[1] = 1e20f;
    for (int q = 1; q < n; q++) {
        float s = ((f[q * step] + (float)q * q) - (f[v[k] * step] + (float)v[k] * v[k])) / (2 * q - 2 * v[k]);
        while (s <= z[k]) {
            k--;
            s = ((f[q * step] + (float)q * q) - (f[v[k] * step] + (float)v[k] * v[k])) / (2 * q - 2 * v[k]);
        }
        v[++k] = q, z[k] = s, z[k + 1] = 1e20f;
    }
    k = 0;
    for (int q = 0; q < n; q++) {
        while (z[k + 1] < q)
            k++;
        d[q] = (float)(q - v[k]) * (q - v[k]) + f[v[k] * step];
    }
    for (int q = 0; q < n; q++)
        f[q * step] = d[q];
}

struct Sheet {
    static const int W = 4096;
    int H = 0;
    std::vector<uint8_t> px;
    std::map<uint32_t, Glyph> g[NFACE];
    float cap[NFACE] = {}, dig[NFACE] = {}; // height of a capital and the widest figure, in ems

    Sheet() {
        std::vector<uint32_t> set[NFACE];
        for (uint32_t c = 32; c < 127; c++)
            set[BANGERS].push_back(c);
        for (uint32_t c : {0xd7u, 0xb7u, 0x2013u, 0x2019u, 0x201cu, 0x201du, 0xb0u, 0x2026u, 0xc0u, 0xc9u, 0xd6u, 0xdcu, 0xe0u, 0xe4u, 0xe7u, 0xe8u, 0xe9u, 0xf4u, 0xf6u, 0xfcu})
            set[BANGERS].push_back(c);
        for (const char* c = " !'-.0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ"; *c; c++)
            set[CHANGO].push_back((uint32_t)*c);
        struct Job {
            int f;
            uint32_t c;
        };
        std::vector<Job> jobs;
        stbtt_fontinfo font[NFACE];
        stbtt_InitFont(&font[BANGERS], LOUD_Bangers, 0);
        stbtt_InitFont(&font[CHANGO], AD_Chango, 0);
        float k[NFACE];
        int x = 1, y = 1, row = 0;
        for (int f = 0; f < NFACE; f++) {
            k[f] = stbtt_ScaleForMappingEmToPixels(&font[f], EM[f]);
            const int pad = (int)SPREAD[f];
            for (uint32_t c : set[f]) {
                int a = 0, l = 0, x0 = 0, y0 = 0, x1 = 0, y1 = 0;
                stbtt_GetCodepointHMetrics(&font[f], (int)c, &a, &l);
                stbtt_GetCodepointBitmapBox(&font[f], (int)c, k[f], k[f], &x0, &y0, &x1, &y1);
                Glyph q;
                q.adv = a * k[f];
                if (c >= '0' && c <= '9')
                    dig[f] = std::max(dig[f], q.adv / EM[f]);
                if (c == 'H')
                    cap[f] = -y0 / EM[f];
                if (x1 > x0 && y1 > y0) {
                    q.w = x1 - x0 + 2 * pad, q.h = y1 - y0 + 2 * pad, q.ox = (float)(x0 - pad), q.oy = (float)(y0 - pad);
                    if (x + q.w + 1 > W)
                        x = 1, y += row + 1, row = 0;
                    q.x = x, q.y = y;
                    x += q.w + 1;
                    row = std::max(row, q.h);
                    jobs.push_back({f, c});
                }
                g[f][c] = q;
            }
        }
        H = y + row + 1;
        px.assign((size_t)W * H, 0);
        std::vector<float> in, out, d;
        std::vector<int> v;
        std::vector<float> z;
        std::vector<uint8_t> bits;
        for (const Job& j : jobs) { // drawn at twice the size, measured, and halved
            const Glyph& q = g[j.f][j.c];
            const int w = q.w * 2, h = q.h * 2;
            bits.assign((size_t)w * h, 0);
            int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
            stbtt_GetCodepointBitmapBox(&font[j.f], (int)j.c, k[j.f] * 2, k[j.f] * 2, &x0, &y0, &x1, &y1);
            const int bx = std::max(0, x0 - (int)q.ox * 2), by = std::max(0, y0 - (int)q.oy * 2);
            stbtt_MakeCodepointBitmap(&font[j.f], &bits[(size_t)by * w + bx], std::min(w - bx, x1 - x0), std::min(h - by, y1 - y0), w, k[j.f] * 2, k[j.f] * 2, (int)j.c);
            in.assign(bits.size(), 0), out.assign(bits.size(), 0);
            for (size_t i = 0; i < bits.size(); i++)
                (bits[i] > 127 ? in[i] : out[i]) = 1e10f; // in: squared distance to the nearest dot outside, and the other way about
            const int n = std::max(w, h);
            d.resize(n), v.resize(n), z.resize((size_t)n + 1);
            for (auto* m : {&in, &out}) {
                for (int i = 0; i < w; i++)
                    edt(m->data() + i, h, w, d, v, z);
                for (int i = 0; i < h; i++)
                    edt(m->data() + (size_t)i * w, w, 1, d, v, z);
            }
            for (int yy = 0; yy < q.h; yy++)
                for (int xx = 0; xx < q.w; xx++) {
                    float s = 0;
                    for (int i = 0; i < 4; i++) {
                        const size_t at = (size_t)(yy * 2 + (i >> 1)) * w + xx * 2 + (i & 1);
                        s += bits[at] > 127 ? std::sqrt(in[at]) - .5f : .5f - std::sqrt(out[at]); // more than nought inside
                    }
                    px[(size_t)(q.y + yy) * W + q.x + xx] = (uint8_t)std::lround(255 * std::clamp(.5f + s / 8 / (2 * SPREAD[j.f]), 0.f, 1.f));
                }
        }
    }
};
// made once, on its own thread; set going as soon as there is a UI to want it
inline const std::shared_future<Sheet>& making() {
    static const std::shared_future<Sheet> f = std::async(std::launch::async, [] { return Sheet(); }).share();
    return f;
}
inline const Sheet& sheet() { return making().get(); }
struct Start {
    Start() { making(); }
};
} // namespace loud
