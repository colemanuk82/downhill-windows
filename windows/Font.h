// DOWNHILL for Windows - lettering. The Mac game sets Futura and Avenir Next, which belong to macOS. Here Jost and Nunito Sans, both
// under the Open Font License, are built into the program. Sizes are the em, as in CoreText. The arrows are drawn here.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>
#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#ifdef __GNUC__
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#endif
#include "third_party/stb_truetype.h"
#ifdef __GNUC__
#pragma GCC diagnostic pop
#endif
#include "Fonts.inc"

struct Face {
    stbtt_fontinfo f{};
    float k = 0, em = 0;
    Face(const char* name, float size) : em(size) {
        const unsigned char* d = !strcmp(name, "Jost-Medium") ? FONT_Jost_Medium : !strcmp(name, "Nunito-Medium") ? FONT_Nunito_Medium : FONT_Nunito_DemiBold;
        stbtt_InitFont(&f, d, 0);
        k = stbtt_ScaleForMappingEmToPixels(&f, size);
    }
    static bool arrow(uint32_t c) { return c >= 0x2190 && c <= 0x2193; } // left, up, right, down
    float advance(uint32_t c) const {
        if (arrow(c))
            return em * ((c & 1) ? .72f : .95f);
        int a = 0, l = 0;
        stbtt_GetCodepointHMetrics(&f, (int)c, &a, &l);
        return a * k;
    }
    struct Box {
        int x0, y0, x1, y1; // pixels, y down, from the pen
    };
    Box box(uint32_t c) const {
        if (arrow(c)) {
            const float w = advance(c);
            return {0, (int)std::floor(-.78f * em), (int)std::ceil(w), (int)std::ceil(.08f * em)};
        }
        Box b{};
        stbtt_GetCodepointBitmapBox(&f, (int)c, k, k, &b.x0, &b.y0, &b.x1, &b.y1);
        return b;
    }
    // with the pen at (x, y) in a greyscale picture
    void draw(uint32_t c, uint8_t* px, int w, int h, float x, float y) const {
        const Box b = box(c);
        const int gw = b.x1 - b.x0, gh = b.y1 - b.y0, ox = (int)std::lround(x) + b.x0, oy = (int)std::lround(y) + b.y0;
        if (gw <= 0 || gh <= 0)
            return;
        std::vector<uint8_t> g((size_t)gw * gh, 0);
        if (!arrow(c))
            stbtt_MakeCodepointBitmap(&f, g.data(), gw, gh, gw, k, k, (int)c);
        else {
            // three strokes, by distance
            const float cx = advance(c) * .5f, cy = -.35f * em, r = .31f * em, half = .048f * em, tip = .21f * em;
            const float dx = c == 0x2190 ? -1.f : c == 0x2192 ? 1.f : 0.f, dy = c == 0x2191 ? -1.f : c == 0x2193 ? 1.f : 0.f;
            auto seg = [](float px_, float py, float ax, float ay, float bx, float by) {
                float ux = bx - ax, uy = by - ay, t = std::clamp(((px_ - ax) * ux + (py - ay) * uy) / (ux * ux + uy * uy), 0.f, 1.f);
                return std::hypot(px_ - ax - ux * t, py - ay - uy * t);
            };
            const float ex = cx + dx * r, ey = cy + dy * r;
            for (int j = 0; j < gh; j++)
                for (int i = 0; i < gw; i++) {
                    float p = b.x0 + i + .5f, q = b.y0 + j + .5f;
                    float d = std::min({seg(p, q, cx - dx * r, cy - dy * r, ex, ey), seg(p, q, ex, ey, ex - (dx + dy) * tip, ey - (dy + dx) * tip),
                                        seg(p, q, ex, ey, ex - (dx - dy) * tip, ey - (dy - dx) * tip)});
                    g[(size_t)j * gw + i] = (uint8_t)std::lround(255 * std::clamp(half - d + .5f, 0.f, 1.f));
                }
        }
        for (int j = 0; j < gh; j++)
            for (int i = 0; i < gw; i++) {
                const int X = ox + i, Y = oy + j;
                if (X >= 0 && Y >= 0 && X < w && Y < h) {
                    uint8_t& o = px[(size_t)Y * w + X];
                    o = std::max(o, g[(size_t)j * gw + i]);
                }
            }
    }
};
