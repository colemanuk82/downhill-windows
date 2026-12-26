// DOWNHILL - real-time renderer. The host prepends Shared.metal before compiling.
// Reverse-Z, 4x MSAA forward pass; baked sun and range; raymarched rider and powder; film finishing.

constexpr sampler sLin(coord::normalized, filter::linear, address::clamp_to_edge);
constexpr sampler sRepL(coord::normalized, filter::linear, address::repeat);
constexpr sampler sRep(coord::normalized, filter::linear, mip_filter::linear, address::repeat, max_anisotropy(8));
constexpr sampler sAni(coord::normalized, filter::linear, mip_filter::linear, address::clamp_to_edge,
                       max_anisotropy(8));
constexpr sampler sZero(coord::normalized, filter::linear, address::clamp_to_zero);
constexpr sampler sNear(coord::normalized, filter::nearest, address::clamp_to_edge);
constexpr sampler sTri(coord::normalized, filter::linear, mip_filter::linear, address::clamp_to_edge);
constexpr sampler sPan(coord::normalized, filter::linear, s_address::repeat, t_address::clamp_to_edge);
constexpr sampler sCmp(coord::normalized, filter::linear, address::clamp_to_edge, compare_func::less_equal);

constant int QL [[function_constant(0)]]; // 0 full picture, 1 the lighter build used by the lower tiers

constant float3 SUNC = float3(4.05f, 3.42f, 2.70f);
constant float3 SUNP = float3(3.58f, 3.38f, 3.06f);
constant float3 SNOWA = float3(0.905f, 0.935f, 0.965f);
constant float TAU = 6.2831853f;

static inline float ign(float2 p) {
    return fract(52.9829189f * fract(dot(p, float2(0.06711056f, 0.00583715f))));
}
static inline float4 proj(float3 P, constant FrameU& F) {
    float3 r = P - F.camP.xyz;
    float w = dot(r, F.camF.xyz);
    return float4(dot(r, F.camR.xyz) / F.camR.w + F.jit.x * w, dot(r, F.camU.xyz) / F.camU.w + F.jit.y * w, NEARZ, w);
}
#ifdef TEMPORAL
// Where a point relative to the previous eye stood on the previous frame, minus where it stands now, in pixels.
static inline float2 motion(float3 q, float2 n, constant FrameU& F) {
    float w = dot(q, F.pF.xyz);
    if (w < 0.02f)
        return float2(0.0f);
    float2 o = float2(dot(q, F.pR.xyz) / F.pR.w, dot(q, F.pU.xyz) / F.pU.w) / w;
    return (o - n) * float2(0.5f * float(F.W), -0.5f * float(F.Hh));
}
#endif
static inline float vn3(texture3d<float> NT, float3 p, uint s) { // value noise from a random lattice, quintic weights
    uint h = hashu(s * 7919u + 13u);
    float3 f = floor(p), u = p - f;
    u = u * u * u * (u * (u * 6.0f - 15.0f) + 10.0f);
    return NT.sample(sRepL,
                     (f + u + float3(float(h & 63u), float((h >> 6) & 63u), float((h >> 12) & 63u)) + 0.5f) / 64.0f,
                     level(0.0f))
                   .x *
               2.0f -
           1.0f;
}
static inline float3 bump(texture3d<float> NT, float3 n, float3 p, float f, float amp, uint s) {
    if (amp < 0.002f)
        return n;
    float e = 0.35f, a = vn3(NT, p * f, s);
    float3 g = float3(vn3(NT, p * f + float3(e, 0, 0), s) - a, vn3(NT, p * f + float3(0, e, 0), s) - a,
                      vn3(NT, p * f + float3(0, 0, e), s) - a) /
               e;
    g -= n * dot(n, g);
    return normalize(n - g * amp);
}

// The lattice of the noise runs with the axes, and shows as courses of brick on a cliff seen from some way off. Turned, it does not
static inline float3 askew(float3 p) { return float3(0.36f * p.x + 0.48f * p.y - 0.80f * p.z, -0.80f * p.x + 0.60f * p.y, 0.48f * p.x + 0.64f * p.y + 0.60f * p.z); }
static inline float3 unskew(float3 p) { return float3(0.36f * p.x - 0.80f * p.y + 0.48f * p.z, 0.48f * p.x + 0.60f * p.y + 0.64f * p.z, -0.80f * p.x + 0.60f * p.z); }
static inline float3 bumpSkew(texture3d<float> NT, float3 n, float3 p, float f, float amp, uint s) { return amp < 0.002f ? n : unskew(bump(NT, askew(n), askew(p), f, amp, s)); }

// ================================================================ weather, and keeping the view clear
// Every term is nothing in clear weather, so that picture is left as it was.
static inline float sunLeft(constant FrameU& F) {
    return 1.0f - 0.60f * F.wx.x - 0.10f * F.wx.z;
}
static inline float3 skyFill(float3 a, constant FrameU& F) { // under cloud the light comes from everywhere, and grey
    float l = dot(a, float3(0.25f, 0.62f, 0.13f));
    return mix(a, float3(0.97f, 1.0f, 1.08f) * (l * 1.45f + 0.04f), 0.75f * F.wx.x);
}
static inline float3 flatLight(float3 c, constant FrameU& F) { // for what was lit once at launch
    float l = dot(c, float3(0.25f, 0.62f, 0.13f));
    return mix(c, float3(0.94f, 1.0f, 1.10f) * (l * 0.72f + 0.16f), 0.65f * F.wx.x);
}
static inline float3 hazeCol(float3 d, constant FrameU& F) {
    float mu = max(dot(d, F.sun.xyz), 0.0f);
    float3 c = mix(float3(1.02f, 1.14f, 1.34f), float3(0.70f, 0.79f, 0.96f), F.wx.z);
    return c * (1.0f + 0.10f * ss(0.0f, 0.4f, d.y) + 0.16f * (1.0f - F.wx.z) * mu * mu * mu * mu);
}
static inline float3 weatherFog(float3 c, float t, float3 d, constant FrameU& F) {
    if (F.wx.w <= 0.0f)
        return c;
    float T = exp(-max(t - 12.0f, 0.0f) * F.wx.w); // half is left at 150 m in snowfall, at 90 m in a storm
    T = mix(T, exp(-t / 3000.0f), 0.08f * (1.0f - F.wx.z));
    return mix(hazeCol(d, F), c, T);
}
// ================================================================ lamps at night (Night.h)
// The whole picture is lit as if by day and then graded dark and blue in finalF. A lamp's light is wanted as it will be seen, warm
// and bright, so it is added to the colour after the grade and the sum is taken back through it.
static inline float3 underNight(float3 col, float3 add, constant FrameU& F) {
    if (F.gradeLo.w <= 0.0f)
        return col + add;
    const float3 Y = float3(0.2126f, 0.7152f, 0.0722f);
    float fade = F.gradeHi.w, y = dot(col, Y);
    float3 g = mix(F.gradeLo.xyz, F.gradeHi.xyz, ss(0.10f, 1.10f, y));
    float3 want = mix(col, float3(y), fade) * g + add;
    g = mix(F.gradeLo.xyz, F.gradeHi.xyz, ss(0.10f, 1.10f, dot(want, Y) / max(dot(g, Y), 0.05f)));
    float3 x = want / max(g, float3(0.05f));
    return max((x - fade * dot(x, Y)) / (1.0f - fade), float3(0.0f));
}
// What the lamps throw on a surface at P. toward comes back with which way they lie, weighted by their light
static float3 spotLight(float3 P, float3 N, float wrap, constant FrameU& F, thread float3& toward) {
    float3 sum = float3(0.0f);
    toward = float3(0.0f, 1e-4f, 0.0f);
    int n = int(F.night.x);
    for (int i = 0; i < n; i++) {
        float4 a = F.spot[i * 3];
        float3 d = a.xyz - P;
        float d2 = dot(d, d);
        if (d2 >= a.w * a.w)
            continue;
        float4 b = F.spot[i * 3 + 1], c = F.spot[i * 3 + 2];
        float3 l = d * rsqrt(max(d2, 1e-4f));
        float k = sat((-dot(l, b.xyz) - b.w) * c.w);
        if (k <= 0.0f)
            continue;
        float att = 1.0f - d2 / (a.w * a.w);
        float3 e = c.xyz * (att * att * k * k * (3.0f - 2.0f * k) * sat((dot(N, l) + wrap) / (1.0f + wrap)));
        sum += e;
        toward += l * dot(e, float3(0.3f, 0.55f, 0.15f));
    }
    return sum;
}
// The rider's soft shadow from those lamps: a standing capsule, as the rivals cast from the sun
static float spotShade(float3 P, constant FrameU& F) {
    float3 f = F.rider.xyz + float3(0.0f, 0.15f, 0.0f) - P;
    if (dot(f.xz, f.xz) > 30.0f)
        return 1.0f;
    float shade = 1.0f;
    int n = int(F.night.x);
    for (int i = 0; i < n; i++) {
        float4 a = F.spot[i * 3];
        float3 d = a.xyz - P, q = a.xyz - F.rider.xyz;
        float d2 = dot(d, d);
        if (d2 >= a.w * a.w || dot(q.xz, q.xz) < 2.5f) // his own torch casts none that can be seen
            continue;
        float3 l = d * rsqrt(max(d2, 1e-4f));
        float ly = 1.0f - l.y * l.y, k = clamp((l.y * dot(f, l) - f.y) / max(ly, 0.02f), 0.0f, 1.3f);
        float3 g = f + float3(0.0f, k, 0.0f);
        float s = dot(g, l);
        if (s <= 0.0f || s * s > d2)
            continue;
        float soft = 0.08f + 0.05f * s, r = length(g - l * s);
        shade *= 1.0f - 0.30f * (1.0f - ss(0.22f - min(soft, 0.2f), 0.22f + soft, r)) * sat(a.w / 20.0f);
    }
    return shade;
}

// 1 on the line from the lens to the rider and the piste just past, where nothing thrown up may hide things
// The Aurora's colours, green running to violet. F.slope.z is how strongly the figure being drawn has it, 0 to 1
static inline float3 auroraHue(float k) {
    return mix(float3(0.06f, 1.0f, 0.45f), float3(0.55f, 0.16f, 1.0f), sat(k));
}
// how far out from him and the board the glow stands, metres
#define HALO 0.26f
static inline float inSight(float3 p, constant FrameU& F) {
    float3 a = p - F.camP.xyz, b = F.rider.xyz + float3(0.0f, 1.0f, 0.0f) - F.camP.xyz;
    float la = max(length(a), 0.01f), lb = max(length(b), 0.01f);
    return (1.0f - ss(0.13f, 0.34f, length(a / la - b / lb))) * (1.0f - ss(lb + 3.0f, lb + 10.0f, la));
}

// ================================================================ sky and air
static float3 skyBase(float3 d, float3 L) {
    float y = max(d.y, 0.0f), mu = max(dot(d, L), 0.0f);
    float3 c = mix(float3(0.50f, 0.70f, 0.97f), float3(0.062f, 0.185f, 0.55f), 1.0f - exp(-y * 3.5f));
    float m2 = mu * mu, m8 = m2 * m2 * m2 * m2;
    return c + SUNC * (0.055f * m8 + 0.13f * pow(mu, 45.0f) + 0.50f * pow(mu, 420.0f) + 3.4f * pow(mu, 3600.0f));
}
// cloud is painted once at launch over the whole dome, and turns slowly overhead. x cover, y light
static float3 sky(float3 d, float3 L, float time, texture2d<float> SK) {
    float3 c = skyBase(d, L);
    if (d.y > 0.002f) {
        float2 k =
            SK.sample(sPan, float2(atan2(d.x, d.z) / TAU + 0.5f + time * 0.00012f, 1.0f - sqrt(d.y)), level(0.0f)).xy;
        float mu = max(dot(d, L), 0.0f);
        c = mix(c,
                float3(0.80f, 0.90f, 1.06f) * (0.72f + 0.62f * k.y) +
                    SUNC * (0.10f * pow(mu, 6.0f) + 0.40f * pow(mu, 48.0f)),
                k.x);
    }
    return c;
}
// The northern lights, up while the glow is: three tall folded curtains over the valley ahead, fine rays running up
// them, a sharp bright hem with pink under it, green above and red going to violet at the top. e0 is how high the lowest
// hem hangs: the CPU keeps it about a third of the way down the picture, so it crosses the faces of the far mountains.
// All sums of sines and one hashed noise per curtain, and nothing of it is worked out unless it is showing
static inline float rayNoise(float x, uint s) {
    float i = floor(x), f = x - i;
    f = f * f * (3.0f - 2.0f * f);
    return mix(u01(hash2(int(i), 7, s)), u01(hash2(int(i) + 1, 7, s)), f);
}
static float3 northern(float3 d, float t, float calm, float e0) {
    float e = d.y;
    float3 sum = float3(0.0f);
    if (e <= e0 - 0.08f || e >= 0.75f)
        return sum;
    float a = atan2(d.x, d.z);
    for (int i = 0; i < 3; i++) {
        float fi = float(i);
        float w = a * 9.0f + t * 0.07f + fi * 2.1f;
        float x = a + 0.070f * sin(w) + 0.025f * sin(a * 17.0f - t * 0.19f + fi); // the folds
        float hem = e0 + 0.060f * fi + 0.030f * sin(x * 13.0f + t * 0.11f + fi * 1.7f) + 0.012f * sin(x * 29.0f - t * 0.17f + fi);
        float up = e - hem;
        float prof = up < 0.0f ? exp(up * 52.0f) : exp(-up / (0.140f + 0.040f * fi)) * (1.0f + 1.1f * exp(-up * 45.0f));
        if (prof < 0.012f)
            continue;
        float rays = 0.66f * rayNoise(x * 85.0f + t * 0.55f, uint(31 + i)) + 0.34f * rayNoise(x * 33.0f - t * 0.32f, uint(47 + i));
        float fold = 0.5f + 0.5f * cos(w); // thicker where the sheet doubles back on itself
        float patch = (0.70f + 0.30f * sin(x * 3.0f + t * 0.05f + fi * 2.4f)) * (0.62f + 0.76f * fold * fold);
        float pulse = calm > 0.5f ? 1.0f : 1.0f + 0.32f * sin(x * 5.0f - t * 1.5f + fi * 3.0f);
        float3 col = mix(float3(0.10f, 1.00f, 0.36f), float3(0.62f, 0.09f, 0.50f), ss(0.08f, 0.30f, up));
        col = mix(col, float3(0.42f, 0.14f, 0.85f), ss(0.26f, 0.50f, up));
        col = mix(col, float3(1.00f, 0.16f, 0.60f), 0.6f * ss(0.010f, -0.022f, up));
        sum += col * (prof * patch * pulse * (0.22f + 1.30f * rays * rays) * (1.0f - 0.24f * fi));
    }
    return sum * (0.66f + 0.26f * cos(a));
}
kernel void skyBake(uint2 id [[thread_position_in_grid]], texture2d<float, access::write> O [[texture(0)]]) {
    float az = ((float(id.x) + 0.5f) / float(O.get_width()) - 0.5f) * TAU,
          v = 1.0f - (float(id.y) + 0.5f) / float(O.get_height()), y = v * v, h = sqrt(max(0.0f, 1.0f - y * y));
    float2 p = float2(sin(az), cos(az)) * h / (y + 0.11f);
    p = float2(p.x * 0.86f + p.y * 0.5f,
               -p.x * 0.5f + p.y * 0.86f); // wispy cirrus: sheared, warped filaments on a curved high deck
    float2 w = float2(gn(p.x * 0.7f, p.y * 0.7f, 71u), gn(p.x * 0.7f, p.y * 0.7f, 72u));
    p += 0.32f * w;
    float body = gn(p.x * 0.55f, p.y * 1.1f, 73u) + 0.35f * gn(p.x * 1.3f, p.y * 2.9f, 74u), f = 0.0f, a = 0.5f,
          sx = 1.1f, sy = 6.5f;
    for (uint o = 0; o < 7u; o++) {
        f += a * gn(p.x * sx + 0.4f * w.y * sy, p.y * sy, 75u + o);
        a *= 0.60f;
        sx *= 2.0f;
        sy *= 2.1f;
    }
    float n = 0.0f, b = 0.55f;
    float2 q = float2(az * 7.0f, y * 62.0f);
    for (uint o = 0; o < 6u; o++) {
        n += b * gn(q.x, q.y, 180u + o);
        b *= 0.55f;
        q *= 2.05f;
    } // banks lying far off along the horizon
    float ci = ss(-0.05f, 0.95f, body + 1.05f * f) * ss(0.0f, 0.09f, y),
          bank = ss(0.02f, 0.42f, n + 0.16f - fabs(y - 0.05f) * 9.0f) * ss(0.003f, 0.02f, y);
    O.write(float4(max(0.74f * ci, 0.80f * bank), sat(mix(0.55f + 0.7f * f, 0.50f + 1.3f * n, bank)), 0.0f, 0.0f), id);
}
static inline float3 skyAmb(float3 n) {
    return mix(float3(0.40f, 0.47f, 0.58f), float3(0.325f, 0.475f, 0.765f), 0.5f + 0.5f * n.y);
}
// light on things that stand above sunlit snow: blue from the sky, bright and warm from below
static inline float3 snowAmb(float3 n, float lit) {
    float u = 0.5f + 0.5f * n.y;
    float3 lo = mix(float3(0.42f, 0.50f, 0.66f), float3(1.34f, 1.24f, 1.14f), lit);
    return mix(lo, float3(0.325f, 0.475f, 0.765f), ss(0.0f, 1.0f, u) * 0.75f + 0.25f * u);
}
static float3 aerial(float3 c, float t, float3 d, float3 L) {
    float3 T = exp(-t * float3(1.6f, 2.5f, 4.1f) * 1e-5f);
    float mu = max(dot(d, L), 0.0f);
    return c * T + (float3(0.41f, 0.60f, 0.93f) + SUNC * (0.03f * mu * mu + 0.10f * pow(mu, 14.0f))) * (1.0f - T);
}
static float3 air(float3 c, float3 o, float3 d, float t, constant FrameU& F, texture2d<float> Fb) {
    if (t < 40.0f)
        return weatherFog(c, t, d, F);
    float3 L = F.sun.xyz;
    c = aerial(c, t, d, L);
    if (t > 260.0f && d.y < 0.60f) { // cold air pooled on the valley floor, in closed form. It thins out by itself on the way up: cut
                                     // off at an angle, it ended in a level line like the top of water when seen from inside
        const float Hs = 190.0f;
        float k = clamp(d.y * t / Hs, -14.0f, 14.0f), f = fabs(k) < 1e-3f ? 1.0f : (1.0f - exp(-k)) / k;
        float2 pe = o.xz + d.xz * min(t, 30000.0f);
        float pt = 1.5e-4f * exp(min(-(o.y + 950.0f - F.jit.w) / Hs, 0.0f)) * t * f * // never thicker than at its own level, however deep the valley
                   max(0.25f,
                       0.95f + 0.85f * Fb.sample(sRepL, pe * float2(1.0f / 6000.0f, 1.0f / 8400.0f), level(2.0f)).z),
              mu = max(dot(d, L), 0.0f);
        c = mix(c, float3(0.37f, 0.54f, 0.87f) + SUNC * (0.020f + 0.08f * mu * mu * mu * mu),
                (1.0f - exp(-pt)) * ss(260.0f, 700.0f, t));
    }
    if (t > 900.0f &&
        d.y <
            -0.004f) { // cloud lying in the valley: thin decks met exactly by the ray, lowest first, so there is no noise to hide
        const int N = QL > 0 ? 3 : 5;
        const float od = 0.30f / float(N);
        const float2 k = float2(1.0f / 6800.0f, 1.0f / 9400.0f);
        float yg = o.y + d.y * t;
        for (int i = 0; i < N; i++) {
            float v = float(i) / float(N - 1), h = -985.0f + 165.0f * v + F.jit.w, q = (h - o.y) / d.y, cl = h - yg;
            if (q < 900.0f || q > 32000.0f || cl <= 0.0f)
                continue;
            float2 p = o.xz + d.xz * q;
            float lv = max(0.0f, log2(q * F.camF.w / (-d.y * 26.0f)));
            float4 f = Fb.sample(sRep, p * k + float2(F.camP.w * 0.00016f + 0.013f * v, 0.02f * v), level(lv));
            float n = f.x + 0.25f * f.y;
            float a = ss(0.02f, 0.62f, n + 0.26f * (1.0f - v) - 0.10f);
            if (a <= 0.0f)
                continue;
            float lit = sat(
                0.52f + 0.30f * v +
                1.1f *
                    (n - 0.25f * f.y -
                     Fb.sample(sRep, (p + F.sunF.xz * 300.0f) * k + float2(F.camP.w * 0.00016f + 0.013f * v, 0.02f * v),
                               level(lv))
                         .x));
            a *= sat(cl / 45.0f) * ss(900.0f, 1700.0f, q) * (1.0f - ss(17000.0f, 32000.0f, q)) *
                 (1.0f - exp(od / min(d.y, -0.02f)));
            c = mix(c, aerial(SUNC * (0.07f + 0.36f * lit) + float3(0.19f, 0.30f, 0.50f), q, d, L), a);
        }
    }
    c = weatherFog(c, t, d, F);
    if (F.aur.x > 0.0f && t > 900.0f) {
        float night = F.aur.z;
        if (night > 0.0f) // the mist in the valley takes some of the green
            c = underNight(c, float3(0.006f, 0.050f, 0.028f) * (F.aur.x * night * ss(900.0f, 2600.0f, t) * ss(0.02f, -0.10f, d.y - F.aur.w)), F);
        // the curtains hang this side of the far range: nearer slopes, trees and the rider stand in front of them
        float far = ss(2800.0f, 4200.0f, t);
        if (far > 0.0f) {
            float3 lights = northern(d, F.camP.w, F.aur.y, F.aur.w) * (F.aur.x * far * 0.72f * (1.0f - 0.55f * F.wx.x));
            // by day bright snow would swallow them, so it is deepened just where they pass
            c *= mix(float3(1.0f), float3(0.34f, 0.46f, 0.66f), (1.0f - night) * sat(dot(lights, float3(0.2f, 0.7f, 0.1f)) * 1.8f));
            c = underNight(c, lights, F);
        }
    }
    return c;
}

// ================================================================ sunlight
constant float2 DISK[12] = {float2(0.204f, 0.0f),    float2(-0.261f, 0.239f),  float2(0.040f, -0.455f),
                            float2(0.329f, 0.429f),  float2(-0.603f, -0.107f), float2(0.571f, -0.363f),
                            float2(-0.193f, 0.710f), float2(-0.365f, -0.702f), float2(0.791f, 0.283f),
                            float2(-0.822f, 0.340f), float2(0.394f, -0.848f),  float2(0.300f, 0.931f)};
// where a point falls in the baked sun map. w is how near the rim of its tile it lies, 1 outside
static float4 sunAt(float3 P, constant FrameU& F, thread uint& k) {
    float a = dot(P, F.shA.xyz), b = dot(P, F.shB.xyz);
    int i = int(floor((a - F.shA.w) / F.shP.x));
    k = 0u;
    if (i < 0 || i >= int(F.shB.w))
        return float4(0.0f, 0.0f, 0.0f, 1.0f);
    float4 T = F.tile[i];
    k = uint(T.w); // which layer holds it: on an open mountain a few take turns, following the rider
    float2 uv = float2((a - T.x) / F.shP.y + 0.5f, 0.5f - (b - T.y) / F.shP.y);
    return float4(uv, 0.5f - (dot(P, F.sun.xyz) - T.z + 0.05f) / F.shP.z, max(fabs(uv.x - 0.5f), fabs(uv.y - 0.5f)));
}
// filtered comparisons on a fixed disc: a soft edge with no stipple in it
static float sunStatic(float3 P, constant FrameU& F, depth2d_array<float> S, float soft) {
    uint k;
    float4 q = sunAt(P, F, k);
    if (q.w > 0.499f)
        return 1.0f;
    float zb = 0.0f, nb = 0.0f, R0 = (0.26f + 2.6f * soft) / F.shP.y;
    const int NB = QL > 0 ? 4 : 6, NS = QL > 0 ? 6 : 12;
    for (int i = 0; i < NB; i++) {
        float s = S.sample(sNear, q.xy + DISK[(i * 2 + 1) % 12] * R0, k, level(0.0f));
        if (s < q.z) {
            zb += s;
            nb += 1.0f;
        }
    }
    if (nb < 0.5f)
        return 1.0f;
    float pen = clamp(max(0.0f, q.z - zb / nb) * F.shP.z * 0.0066f + soft + 0.35f * F.wx.x, 0.045f, 0.70f) / F.shP.y, v = 0.0f;
    for (int i = 0; i < NS; i++)
        v += S.sample_compare(sCmp, q.xy + DISK[NS == 6 ? i * 2 : i] * pen, k, q.z, level(0.0f));
    return mix(mix(v / float(NS), 1.0f, ss(0.47f, 0.499f, q.w)), 1.0f, 0.45f * F.wx.x);
}
static float sunFast(float3 P, constant FrameU& F, depth2d_array<float> S) {
    uint k;
    float4 q = sunAt(P, F, k);
    if (q.w > 0.499f)
        return 1.0f;
    float r = 0.20f / F.shP.y, v = 0.0f;
    for (int i = 0; i < 4; i++)
        v += S.sample_compare(sCmp, q.xy + float2(i & 1 ? r : -r, i & 2 ? r : -r), k, q.z, level(0.0f));
    return mix(mix(v * 0.25f, 1.0f, ss(0.47f, 0.499f, q.w)), 1.0f, 0.45f * F.wx.x);
}
static float sunRider(float3 P, constant FrameU& F, texture2d<float> RS, float rnd, float bias) {
    float3 q = P - F.rsO.xyz;
    float e = F.rsO.w;
    float2 uv = float2(dot(q, F.rsR.xyz), dot(q, F.rsU.xyz)) / (2.0f * e) + 0.5f;
    if (any(uv < 0.02f) || any(uv > 0.98f))
        return 1.0f;
    float d = dot(q, F.sun.xyz), a0 = rnd * TAU, sb = 0.0f, n = 0.0f;
    const float GA = 2.3999632f;
    for (int i = 0; i < 7; i++) {
        float r = sqrt((float(i) + 0.5f) / 7.0f) * 0.075f / (2.0f * e), k = float(i) * GA + a0;
        float s = RS.sample(sNear, uv + r * float2(cos(k), sin(k))).x;
        if (s > d + bias) {
            sb += s;
            n += 1.0f;
        }
    }
    if (n < 0.5f)
        return 1.0f;
    float pen = clamp((sb / n - d) * 0.0085f, 0.006f, 0.16f) / (2.0f * e), v = 0.0f;
    const int NS = QL > 0 ? 7 : 16;
    for (int i = 0; i < NS; i++) {
        float r = sqrt((float(i) + 0.5f) / float(NS)) * pen, k = float(i) * GA + a0;
        v += RS.sample(sNear, uv + r * float2(cos(k), sin(k))).x > d + bias ? 0.0f : 1.0f;
    }
    return mix(v / float(NS), 1.0f, 0.45f * F.wx.x);
}
static inline float lightTau(float3 P, constant FrameU& F, texture3d<float> Lt) {
    if (F.misc.w < 0.5f)
        return 0.0f;
    float3 q = (float3(P.x, P.y + GSHEAR * P.z, P.z) / GH - F.grid.xyz) / float3(GX, GY, GZ);
    if (any(q < 0.0f) || any(q > 1.0f))
        return 0.0f;
    return Lt.sample(sZero, q, level(0.0f)).x;
}
struct Surf {
    float3 N, alb;
    float spec, gloss, wrap, trans, snow, fres, sheen;
};
static Surf newSurf(float3 N, float3 alb) {
    Surf S;
    S.N = N;
    S.alb = alb;
    S.spec = 0.0f;
    S.gloss = 20.0f;
    S.wrap = 0.0f;
    S.trans = 0.0f;
    S.snow = 0.0f;
    S.fres = 0.0f;
    S.sheen = 0.0f;
    return S;
}
static float3 sunShade(thread const Surf& S, float3 rd, float3 L) {
    float nl = dot(S.N, L), d = sat((nl + S.wrap) / (1.0f + S.wrap)), fwd = max(dot(rd, L), 0.0f);
    float3 tint = mix(float3(1.0f), mix(float3(0.62f, 0.80f, 1.12f), float3(1.0f), ss(-0.05f, 0.30f, nl)), S.snow);
    float3 c = S.alb * d * tint * (1.0f + S.snow * 0.42f * fwd * fwd * fwd * (1.0f - sat(-dot(S.N, rd)))) +
               S.alb * S.trans * max(0.0f, -nl) * (0.6f + 1.4f * fwd * fwd);
    if (S.sheen > 0.0f) {
        float gz = 1.0f - max(dot(S.N, -rd), 0.0f);
        c += (S.sheen * (0.4f + 1.6f * fwd) * gz * gz * gz * sat(nl * 2.0f + 0.35f)) *
             (0.5f + 0.5f * S.alb / max(max(S.alb.x, max(S.alb.y, S.alb.z)), 0.02f));
    }
    if (S.spec > 0.0f && nl > 0.0f)
        c += S.spec * pow(max(dot(S.N, normalize(L - rd)), 0.0f), S.gloss) * (S.gloss + 8.0f) * 0.04f * nl;
    return c * SUNC;
}
static void rockMat(thread Surf& S, float3 p, float sn, texture3d<float> NT) {
    float n = vn3(NT, p * 0.8f, 81u), m = vn3(NT, p * 3.1f, 82u),
          st = vn3(NT, float3(p.x * 0.35f, p.y * 2.6f + p.x * 0.7f + n, p.z * 0.35f), 83u);
    float3 c = mix(float3(0.082f, 0.080f, 0.082f), float3(0.268f, 0.234f, 0.197f), sat(0.42f + 0.42f * n + 0.50f * st));
    c *= 0.70f + 0.50f * m;
    c *= 1.0f - 0.45f * ss(0.10f, 0.0f, fabs(vn3(NT, float3(p.x * 1.7f, p.y * 0.9f, p.z * 1.7f), 80u)));
    c = mix(c, float3(0.30f, 0.30f, 0.27f), 0.30f * ss(0.25f, 0.50f, vn3(NT, p * 6.0f, 79u) + 0.3f * n));
    S.alb = mix(c, SNOWA, sn);
    S.snow = sn;
    S.wrap = 0.10f * sn;
    S.spec = 0.03f * (1.0f - sn);
    S.gloss = 18.0f;
}

// ================================================================ launch bakes
// bearings are packed 1.6 times tighter down the valley, where the run looks, than behind it
static inline float azU(float a) {
    float s = min(fabs(a) * 2.0f / TAU, 1.0f);
    return 0.5f + 0.5f * sign(a) * s * (1.6f - 0.6f * s);
}
static inline float uAz(float u) {
    float w = 2.0f * u - 1.0f;
    return sign(w) * (1.6f - sqrt(max(0.0f, 2.56f - 2.4f * fabs(w)))) / 1.2f * 0.5f * TAU;
}
static inline float2 polarUV(float2 xz, constant Geo& g) {
    float2 d = xz - float2(0.0f, PCZ);
    return float2(azU(atan2(d.x, d.y)), ringV(length(d)));
}
kernel void wideBake(uint2 id [[thread_position_in_grid]], constant Geo& g [[buffer(0)]],
                     DEV const float* T [[buffer(1)]], DEV const float* M [[buffer(2)]],
                     texture2d<float, access::write> O [[texture(0)]]) {
    O.write(float4(groundW(g.wx0 + float(id.x) * g.wcell, g.wz0 + float(id.y) * g.wcell, 2.4f, T, M, g)), id);
}
kernel void farVerts(uint2 id [[thread_position_in_grid]], uint2 n [[threads_per_grid]], constant Geo& g [[buffer(0)]],
                     DEV const float* T [[buffer(1)]], DEV const float* M [[buffer(2)]],
                     device packed_float3* V [[buffer(3)]]) {
    float a = (float(id.x) / float(n.x - 1) - 0.5f) * TAU, r = ringR(float(id.y) / float(n.y - 1)), x = r * sin(a),
          z = PCZ + r * cos(a);
    V[id.y * n.x + id.x] = packed_float3(float3(x, groundW(x, z, r * 0.0032f, T, M, g), z));
}
static inline float crownH(float2 p) {
    float2 r = float2(0.788f * p.x - 0.616f * p.y, 0.616f * p.x + 0.788f * p.y);
    return max(crumbs(r.x, r.y, 9.0f, 0.76f, 161u), 0.85f * crumbs(r.x + 4.0f, r.y, 13.5f, 0.60f, 172u));
}
// the whole range, lit once: strata, ledge snow, glacier bands, forest canopy, long mountain shadows
kernel void farBake(uint2 id [[thread_position_in_grid]], constant Geo& g [[buffer(0)]],
                    DEV const float* T [[buffer(1)]], DEV const float* M [[buffer(2)]], constant PostU& U [[buffer(3)]],
                    constant uint4& R [[buffer(4)]], texture2d<float> HM [[texture(0)]],
                    texture2d<float, access::write> O [[texture(1)]], texture3d<float> NT [[texture(2)]]) {
    uint2 px = uint2(id.x, id.y + R.x);
    float a = uAz((float(px.x) + 0.5f) / float(R.y)), r = ringR((float(px.y) + 0.5f) / float(R.z)), x = r * sin(a),
          z = PCZ + r * cos(a), fp = max(r * 0.00062f, 0.45f);
    float h0 = groundW(x, z, fp, T, M, g), gx = (groundW(x + fp, z, fp, T, M, g) - h0) / fp,
          gz = (groundW(x, z + fp, fp, T, M, g) - h0) / fp;
    float3 P = float3(x, h0, z);
    Surf S = newSurf(normalize(float3(-gx, 1.0f, -gz)), SNOWA);
    S.snow = 1.0f;
    S.wrap = 0.05f;
    float sl = length(float2(gx, gz)), b = farBlend(x, z, g), rk = 0.0f, dim = 1.0f;
    float3 L = normalize(mix(U.a.xyz, U.b.xyz, ss(700.0f, 3200.0f, r)));
    if (b > 0.0f) {
        float n1 = gn(x / 210.0f, z / 210.0f, 86u), n2 = gn(x / 47.0f, z / 47.0f, 87u) * ow(47.0f, fp),
              n3 = gn(x / 13.0f, z / 13.0f, 94u) * ow(13.0f, fp),
              st = gn((x + z) / 420.0f, (h0 + 0.14f * x) / 24.0f, 88u) * ow(24.0f, fp);
        float bare = ss(0.49f, 0.63f,
                        cliffS(x, z, M, g) + 0.26f * (min(sl, 2.0f) - 0.95f) + 0.17f * n2 + 0.17f * st + 0.10f * n3);
        rk = bare * b * 0.96f;
        float gl = ss(0.18f, 0.45f, gn(x / 620.0f, z / 620.0f, 162u)) * (1.0f - bare) * ss(100.0f, 400.0f, h0);
        if (gl > 0.0f)
            S.alb = mix(S.alb, float3(0.47f, 0.68f, 0.84f),
                        0.70f * gl * ss(-0.08f, 0.45f, gn((x + 40.0f * n1) / 120.0f, (h0 + 0.2f * z) / 17.0f, 163u)) *
                            ow(17.0f, fp));
        float tl = g.treeline + 150.0f * n1 + 70.0f * n2,
              fr = (1.0f - ss(tl - 60.0f, tl + 50.0f, h0)) * (1.0f - ss(1.25f, 1.70f, sl)) * b,
              river = (1.0f - ss(g.river, g.river + 20.0f, h0 + 9.0f * n1)) * (1.0f - ss(0.08f, 0.22f, sl)); // on the flat only: ice does not lie on a hillside
        if (river > 0.0f)
            S.alb = mix(S.alb, float3(0.52f, 0.70f, 0.86f),
                        0.55f * river * ss(0.20f, 0.02f, fabs(gn(x / 260.0f, z / 260.0f, 164u))));
        if (fr > 0.0f) { // unbroken forest, opened by a few broad meadows and by slide paths on steep ground only
            float mead = gn(x / 1150.0f, z / 1150.0f, 89u) + 0.55f * gn(x / 420.0f, z / 420.0f, 92u) + 0.20f * n2 +
                         0.12f * n3,
                  chute = 1.0f - 0.92f * ss(0.38f, 0.50f, gn(x / 95.0f + 0.35f * n1, z / 420.0f, 160u) + 0.10f * n3) *
                                     ss(0.42f, 0.70f, sl),
                  sp = mix(0.5f, 0.5f + 0.5f * gn(x / 17.0f, z / 17.0f, 90u), ow(17.0f, fp));
            float real = max(ss(950.0f, 1150.0f, fabs(x)),
                             ss(g.zFar - 200.0f, g.zFar, z)); // nearer than this the trees are really there, standing on snow
            float3 fo = mix(float3(0.009f, 0.017f, 0.021f), float3(0.040f, 0.060f, 0.070f), sp * sp);
            float k = fr * ss(-0.52f, -0.42f, mead) * chute * (1.0f - 0.95f * river) * mix(0.30f, 0.97f, real),
                  crown = ow(9.0f, fp * 1.2f);
            dim = mix(1.0f, 0.82f, k);
            if (k > 0.05f && crown > 0.0f) {
                float2 cp = P.xz + 7.0f * float2(gn(x / 37.0f, z / 37.0f, 170u), gn(x / 37.0f, z / 37.0f, 173u));
                float c0 = crownH(cp), cx = crownH(cp + float2(1.8f, 0.0f)), cz = crownH(cp + float2(0.0f, 1.8f));
                float up = crownH(cp + normalize(L.xz) * 6.0f);
                S.N = normalize(S.N + float3(c0 - cx, 0.0f, c0 - cz) * (0.60f * crown * k));
                fo = mix(fo, float3(0.42f, 0.48f, 0.56f), 0.36f * crown * ss(1.8f, 4.2f, c0) * (0.35f + 0.65f * sp));
                dim *= 1.0f - 0.55f * k * crown * ss(0.0f, 3.0f, up - c0);
            }
            S.alb = mix(S.alb, fo, k);
            S.snow = 1.0f - k;
            rk *= 1.0f - k;
        }
    }
    if (rk > 0.001f) {
        float3 al = S.alb;
        float sn = S.snow;
        rockMat(S, P / 34.0f, ss(0.62f, 0.86f, S.N.y + 0.25f * vn3(NT, P * 0.05f, 91u)), NT);
        S.alb = mix(al, S.alb, rk);
        S.snow = mix(sn, S.snow, rk);
    }
    float vis = 1.0f;
    if (r > 420.0f) { // sweep the relief towards the sun; the shadow edge softens with distance
        float t = 45.0f;
        for (int i = 0; i < 40; i++) {
            float3 q = P + L * t;
            float h =
                HM.sample(sLin, (float2(q.x - g.fx0, q.z - FARZ(g) - g.fz0) / g.fcell + 0.5f) / float(g.fn), level(0.0f))
                        .x *
                    g.span +
                g.lo;
            h = mix(h, -4000.0f, g.rnx > 0 ? 0.0f : 1.0f - farBlend(q.x, q.z, g));
            vis = min(vis, sat(0.5f + (q.y + 5.0f - h) / (0.012f * t + 6.0f)));
            if (q.y > g.lo + (g.rnx > 0 ? 0.97f : 0.7125f) * g.span || vis <= 0.0f)
                break;
            t += max(16.0f, t * 0.115f);
        }
    }
    float nl = dot(S.N, L), d = sat((nl + S.wrap) / (1.0f + S.wrap));
    float3 tint = mix(float3(1.0f), mix(float3(0.62f, 0.80f, 1.12f), float3(1.0f), ss(-0.05f, 0.30f, nl)), S.snow);
    float3 amb = skyAmb(S.N) * mix(float3(1.0f), float3(0.80f, 0.89f, 1.0f), S.snow) *
                 mix(float3(1.0f), float3(0.78f, 0.97f, 1.20f), ss(700.0f, 2600.0f, r));
    O.write(float4(S.alb * (SUNC * d * tint * vis * dim + amb * (0.45f + 0.55f * dim)), 1.0f), px);
}
// the outer forest's shade, drawn once: a tapering streak laid down-sun from every trunk
struct ShdO {
    float4 pos [[position]];
    float2 q;
    float sd [[flat]];
};
vertex ShdO shadeV(uint vid [[vertex_id]], uint iid [[instance_id]], const device F4* S [[buffer(0)]],
                   constant F4& A [[buffer(1)]], constant Geo& g [[buffer(2)]]) {
    F4 s = S[iid];
    float2 q = float2(vid & 1u ? 1.0f : -1.0f, float(vid >> 1)),
           p = s.xy + A.xy * (q.y * (s.z + 1.5f) - 1.5f) + float2(-A.y, A.x) * (q.x * s.w * 1.15f),
           u = (p - float2(SDX0, SDZ0)) / float2(SDW, SDH(g));
    ShdO o;
    o.pos = float4(u.x * 2.0f - 1.0f, 1.0f - u.y * 2.0f, 0.0f, 1.0f);
    o.q = q;
    o.sd = float(iid & 1023u);
    return o;
}
fragment float4 shadeF(ShdO in [[stage_in]]) {
    float x = fabs(in.q.x), y = in.q.y,
          h = (1.0f - y) * 0.84f + 0.05f + 0.12f * gn(y * 11.0f, in.sd * 1.7f + sign(in.q.x), 190u),
          e = 0.09f + 0.22f * y;
    return float4(1.0f - 0.80f * (1.0f - ss(h - e, h + e, x)) * (1.0f - ss(0.80f, 1.0f, y)) * ss(0.0f, 0.04f, y));
}

// ================================================================ terrain
static float gridQ(texture2d<float> H, float2 u, float2 n) {
    u = clamp(u, float2(2.0f), n - 3.0f);
    float2 i = floor(u + 0.5f), f = u - i, a = 0.5f * (0.5f - f) * (0.5f - f), c = 0.5f * (0.5f + f) * (0.5f + f),
           b = 1.0f - a - c;
    int2 k = int2(i);
    float s = 0.0f;
    for (int y = -1; y <= 1; y++) {
        float wy = y < 0 ? a.y : y > 0 ? c.y : b.y;
        s += wy * (a.x * H.read(uint2(k + int2(-1, y))).x + b.x * H.read(uint2(k + int2(0, y))).x +
                   c.x * H.read(uint2(k + int2(1, y))).x);
    }
    return s;
}
static inline float courseEdge(float2 p, constant Geo& G) {
    float2 a = p - float2(G.cx0, G.cz0), b = float2(G.cnx, G.cnz) * G.ccell - a;
    return min(min(a.x, a.y), min(b.x, b.y));
}
static float groundTex(float2 p, constant Geo& G, texture2d<float> C, texture2d<float> W) {
    float w = ss(4.0f, 30.0f, courseEdge(p, G)), h = 0.0f;
    if (w > 0.0f)
        h += w * gridQ(C, (p - float2(G.cx0, G.cz0)) / G.ccell, float2(G.cnx, G.cnz));
    if (w < 1.0f)
        h += (1.0f - w) * gridQ(W, (p - float2(G.wx0, G.wz0)) / G.wcell, float2(G.wn));
    return h;
}
static inline float trailH(float4 t) {
    return t.x + t.y * (1.0f - sat(-t.x / 0.08f));
}
static inline float2 pisteUV(float2 p, constant Geo& G) {
    return (p - float2(G.cx0, G.cz0) + 0.5f * G.ccell) / (G.ccell * float2(G.cnx, G.cnz));
}
static inline float relief(float4 snow) {
    return 0.76f + 0.52f * snow.x - 0.43f * snow.y - 0.36f * snow.z;
}
struct TerO {
    float4 pos [[position]];
    float3 P;
};
vertex TerO terrainV(uint vid [[vertex_id]], uint iid [[instance_id]], constant FrameU& F [[buffer(0)]],
                     constant Geo& G [[buffer(1)]], constant PatchI* I [[buffer(2)]], texture2d<float> C [[texture(0)]],
                     texture2d<float> W [[texture(1)]], texture2d<float> TL [[texture(2)]],
                     texture2d<float> TR [[texture(3)]], texture2d<float> Pack [[texture(4)]]) {
    PatchI q = I[iid];
    uint ix = vid % 33u, iz = vid / 33u;
    float c = q.cell;
    float2 p = float2(q.ox, q.oz) + float2(float(ix), float(iz)) * c;
    float2 e = min(p - float2(q.lx, q.lz), float2(q.lx, q.lz) + q.ext - p) / c;
    float m = sat(1.0f - min(e.x, e.y) / 12.0f);
    p -= float2(float(ix & 1u), float(iz & 1u)) * (c * m); // slide on to the coarser grid at the border: watertight
    float y = groundTex(p, G, C, W), dc = length(float3(p.x, y, p.y) - F.camP.xyz);
    if (dc < 46.0f) {
        // A shared edge needs matching displacement mips as well as matching x,z.
        float footprint = c * (1.0f + m);
        float a = 0.8f * p.x + 0.6f * p.y, b = -0.6f * p.x + 0.8f * p.y;
        float drift = TL.sample(sRep, float2(a, b) / 12.0f, level(log2(max(1.0f, footprint / 0.012f)))).z *
                      relief(Pack.sample(sLin, pisteUV(p, G), level(0.0f))) * (1.0f - ss(16.0f, 44.0f, dc));
        float v = 1.0f - ss(F.trail.z * 0.86f, F.trail.z, max(fabs(p.x - F.trail.x), fabs(p.y - F.trail.y)));
        if (v > 0.0f) {
            float4 track = TR.sample(sRep, p / (float(TRAIL_N) * TRAIL_C),
                                     level(min(float(TRAIL_MIPS), log2(max(1.0f, footprint / TRAIL_C)))));
            drift *= 1.0f - 0.80f * v * track.z;
            y += v * trailH(track) * (1.0f - ss(24.0f, 44.0f, dc));
        }
        y += drift;
    }
    TerO o;
    o.P = float3(p.x, y, p.y);
    o.pos = proj(o.P, F);
    return o;
}
// ice facets: world-anchored cells sized to the pixel footprint, two octaves cross-faded
static float glitter(float3 P, float3 N, float3 H, float fp) {
    float lv = log2(max(fp, 0.0016f) / 0.0016f), l0 = floor(lv), f = lv - l0, sum = 0.0f;
    for (int k = 0; k < 2; k++) {
        float c = 0.0034f * exp2(l0 + float(k));
        float2 cell = P.xz / c;
        int2 i = int2(floor(cell));
        float2 uv = fract(cell) - 0.5f;
        uint h = hash2(i.x, i.y, 131u + uint(l0) + uint(k));
        float a = u01(h) * TAU, r = 0.85f * sqrt(u01(hashu(h)));
        sum += (k == 0 ? 1.0f - f : f) * (1.0f - ss(0.02f, 0.25f, dot(uv, uv))) *
               ss(0.9984f, 0.9999f, dot(normalize(N + r * float3(cos(a), 0.25f * sin(a * 3.0f), sin(a))), H));
    }
    return sum;
}
fragment float4 terrainF(TerO in [[stage_in]], constant FrameU& F [[buffer(0)]], constant Geo& G [[buffer(1)]],
                         texture2d<float> CN [[texture(0)]], texture2d<float> FC [[texture(1)]],
                         texture2d<float> TL [[texture(2)]], texture2d<float> TR [[texture(3)]],
                         depth2d_array<float> SM [[texture(4)]], texture2d<float> RS [[texture(5)]],
                         texture3d<float> Lt [[texture(6)]], texture2d<float> Fb [[texture(7)]],
                         texture3d<float> NT [[texture(8)]], texture2d<float> SD [[texture(9)]],
                         texture2d<float> Pack [[texture(10)]], texture2d<float> Wear [[texture(11)]]) {
    float3 P = in.P, v = P - F.camP.xyz;
    float t = length(v);
    float3 rd = v / t, L = F.sun.xyz;
    float fp = t * F.camF.w, shd = SD.sample(sAni, (P.xz - float2(SDX0, SDZ0)) / float2(SDW, SDH(G))).x,
          wc = ss(8.0f, 36.0f, courseEdge(P.xz, G));
    float2 pu = polarUV(P.xz, G), pdx = dfdx(pu), pdy = dfdy(pu);
    float4 cn = CN.sample(sAni, pisteUV(P.xz, G)), snow = Pack.sample(sAni, pisteUV(P.xz, G));
    // dx = x - xc(z). Recover its transverse gradient on a bend to align
    // the ribs and integrate their movement through the shutter during a carve.
    float2 dz = float2(dfdx(P.z), dfdy(P.z)), dl = float2(dfdx(snow.w), dfdy(snow.w));
    float2 offsetGrad = dl - float2(dfdx(P.x), dfdy(P.x));
    float2 across = float2(1.0f, clamp(dot(offsetGrad, dz) / max(dot(dz, dz), 1.0e-8f), -1.0f, 1.0f));
    float laneWidth = abs(dl.x) + abs(dl.y), sweep = abs(dot(across, F.cvel.xz)) * F.cvel.w;
    float2 w = float2(0.8f * P.x + 0.6f * P.z, -0.6f * P.x + 0.8f * P.z);
    float4 d1 = TL.sample(sRep, w / 12.0f),
           d2 = TL.sample(sRep, float2(0.45f * w.x + 0.893f * w.y, -0.893f * w.x + 0.45f * w.y) / 43.0f + 0.37f),
           d3 = TL.sample(sRep, w.yx / 2.3f + 0.11f), d4 = TL.sample(sRep, w / 171.0f + 0.7f);
    float4 fb = Fb.sample(sRep, P.xz / 210.0f);
    float3 col = float3(0.0f), lampN = float3(0.0f, 1.0f, 0.0f), lampA = SNOWA; // what a lamp will find here
    if (wc > 0.0f) {
        // wind relief at four scales, from drifts you could lie down behind to icy grooves a finger wide; hollows hold blue light, crests catch the sun
        float g3 = 0.55f * (1.0f - ss(0.006f, 0.022f, fp)),
              cav = sat(0.52f + 8.0f * d1.z + 5.0f * d2.z + 3.0f * d3.z * g3);
        float2 det = 1.30f * float2(0.8f * d1.x - 0.6f * d1.y, 0.6f * d1.x + 0.8f * d1.y) +
                     0.70f * float2(0.8f * d4.x - 0.6f * d4.y, 0.6f * d4.x + 0.8f * d4.y) +
                     0.90f * (d2.x * float2(-0.176f, 0.984f) + d2.y * float2(-0.984f, -0.176f)) +
                     g3 * float2(0.8f * d3.y - 0.6f * d3.x, 0.6f * d3.y + 0.8f * d3.x);
        float ds = 0.0f, dep = 0.0f, lip = 0.0f, shade = 0.0f,
              tv = 1.0f - ss(F.trail.z * 0.86f, F.trail.z, max(fabs(P.x - F.trail.x), fabs(P.z - F.trail.y)));
        float2 ts = float2(0.0f);
        if (tv > 0.0f && fp < 0.25f) {
            float k = 1.0f / (float(TRAIL_N) * TRAIL_C), e = max(TRAIL_C * 0.75f, fp),
                  lv = log2(max(fp, TRAIL_C) / TRAIL_C);
            float2 q = P.xz * k;
            float4 c0 = TR.sample(sRepL, q, level(lv));
            ds = c0.z * tv;
            float hx1 = trailH(TR.sample(sRepL, q + float2(e * k, 0), level(lv))),
                  hx0 = trailH(TR.sample(sRepL, q - float2(e * k, 0), level(lv))),
                  hz1 = trailH(TR.sample(sRepL, q + float2(0, e * k), level(lv))),
                  hz0 = trailH(TR.sample(sRepL, q - float2(0, e * k), level(lv)));
            ts = float2(hx1 - hx0, hz1 - hz0) / (2.0f * e) * tv;
            float ch = trailH(c0);
            dep = sat(-ch / 0.14f) * tv;
            lip = sat(ch / 0.07f) * tv;
            // The bank opposite the light casts a narrow blue shadow into the trench.
            float wall = trailH(TR.sample(sRepL, q + L.xz * (0.18f * k), level(lv)));
            shade = ss(0.005f, 0.09f, wall - ch - 0.18f * (L.y - dot(cn.xy, L.xz))) * tv * ds;
        }
        float loose = snow.x, ice = snow.y, groom = snow.z;
        // A tiller's worn corduroy follows each run of the cat. It is crushed by
        // the base, broken by wind and filtered away before it can alias at speed.
        float pass = snow.w + 0.13f * d2.z + 0.26f * d4.z;
        float rib = groom * (1.0f - ds) * ow(0.068f, laneWidth) * (1.0f - ss(0.008f, 0.068f, sweep)) *
                    sat(0.73f + d2.w * 0.46f - d1.w * 0.19f);
        float phase = pass * (TAU / 0.068f);
        float seam = (abs(pass) - 2.2f) * 9.0f;
        float overlap = groom * (1.0f - ds) * (1.0f - ss(0.0f, 1.0f, abs(seam))) * ow(0.24f, laneWidth);
        float2 sl = cn.xy + det * (relief(snow) * (1.0f - 0.78f * ds) + 0.62f * lip) + clamp(ts, -2.2f, 2.2f);
        sl += across * (0.155f * rib * sin(phase) - 0.36f * overlap * seam * sign(pass));
        cav = sat(mix(0.52f, cav, relief(snow)) + 0.13f * rib * cos(phase) + 0.18f * lip);
        Surf S = newSurf(normalize(float3(-sl.x, 1.0f, -sl.y)), SNOWA);
        S.snow = 1.0f;
        float glaze = sat(ice * (0.92f + 0.32f * d2.w) + 0.38f * ds * (1.0f - loose));
        S.wrap = 0.044f + 0.054f * loose - 0.026f * glaze;
        S.sheen = 0.020f + 0.033f * loose + 0.065f * glaze;
        S.spec = 0.014f + 0.19f * glaze;
        S.gloss = 22.0f + 88.0f * glaze;
        S.alb *= mix(float3(1.0f), float3(0.895f, 0.932f, 0.978f), ss(-0.2f, 0.6f, d1.w) * 0.8f) *
                 (1.0f - float3(0.070f, 0.048f, 0.018f) * ss(-0.15f, 0.55f, fb.x + 0.5f * fb.y));
        S.alb *= mix(float3(0.875f, 0.930f, 0.985f), float3(1.02f), cav);
        S.alb *= mix(float3(1.0f), float3(0.58f, 0.73f, 0.88f), glaze);
        { // what others have left (Rough.h): painted as well as shaped, so that it reads at speed under any sky
            float4 wr = Wear.sample(sAni, pisteUV(P.xz, G));
            float a = (wr.w - 0.5f) * 8.0f, tr = 0.0f, seen = ow(0.22f, fp);
            if (wr.x > 0.01f && seen > 0.0f)
                for (int k = 0; k < 4; k++) { // old board tracks, crossing and recrossing
                    float x = (float(k) - 1.5f) * 0.5f + 0.45f * sin(P.z * (0.10f + 0.035f * float(k)) + float(k) * 2.1f);
                    tr = max(tr, 1.0f - ss(0.035f, 0.11f, abs(a - x)));
                }
            S.alb *= mix(float3(1.0f), float3(0.66f, 0.74f, 0.85f), wr.x);
            S.alb *= 1.0f - float3(0.22f, 0.17f, 0.09f) * tr * wr.x * seen;
            S.alb *= mix(float3(1.0f), float3(0.56f, 0.66f, 0.82f), wr.y);
            S.alb *= mix(float3(1.0f), float3(0.80f, 0.90f, 1.03f), wr.z);
            float hard = max(0.6f * wr.x, wr.z);
            S.spec += 0.16f * hard;
            S.gloss += 70.0f * hard;
            S.sheen += 0.05f * hard;
        }
        if (F.mood.y == 3.0f) { // spring slush: wet, grey in the hollows, shining toward the sun
            S.alb *= mix(float3(0.90f, 0.905f, 0.90f), float3(0.74f, 0.77f, 0.79f), sat(0.65f - 0.8f * d1.w + 0.35f * ds - 0.3f * cav));
            S.spec += 0.10f;
            S.gloss = 46.0f;
        }
        S.alb *= 1.0f - float3(0.15f, 0.084f, 0.025f) * ds * (0.52f + 0.48f * dep);
        if (cn.w < -0.02f) {
            Surf Q = S;
            float k = ss(0.25f, 0.6f, -cn.w);
            if (G.rnx > 0) { // whole cliffs, not a lone outcrop: buttresses first, then ledges, and cracks only where they can be seen
                // no two parts of a face alike: the ground the noise is read from is bent by a slow noise first, and turned at every other scale
                float3 slow = float3(vn3(NT, P * 0.013f, 151u), vn3(NT, P * 0.017f, 152u), vn3(NT, P * 0.015f, 153u)), W = P + 9.0f * slow;
                Q.N = bump(NT, Q.N, W, 0.045f, 0.75f, 92u);
                Q.N = bumpSkew(NT, Q.N, W, 0.17f, 0.60f * ow(6.0f, fp), 93u);
                Q.N = bump(NT, Q.N, W + 2.3f * float3(slow.y, slow.z, slow.x), 0.61f, 0.42f * ow(1.4f, fp) * (0.45f + 0.9f * sat(0.5f + slow.x)), 94u);
                rockMat(Q, mix(W, askew(W), 0.35f) / mix(9.0f, 19.0f, sat(0.5f + 1.2f * slow.z)), ss(0.50f, 0.92f, Q.N.y + 0.22f * vn3(NT, P * 0.06f, 91u) + 0.12f * vn3(NT, P * 0.31f, 95u) + 0.16f * vn3(NT, P * 1.7f, 98u) * ow(0.6f, fp) + 0.12f * vn3(NT, P * 6.3f, 99u) * ow(0.16f, fp)), NT);
                k = ss(0.20f, 0.75f, -cn.w + 0.35f * vn3(NT, P * 0.09f, 96u) + 0.15f * vn3(NT, P * 0.4f, 97u));
            } else {
                Q.N = bump(NT, Q.N, P, 2.1f, 0.65f, 92u);
                rockMat(Q, P, ss(0.60f, 0.84f, Q.N.y + 0.2f * vn3(NT, P * 2.4f, 91u)), NT);
            }
            float face = G.rnx > 0 ? ss(1.15f, 1.65f, length(cn.xy)) * (1.0f - ss(110.0f, 190.0f, t)) : 0.0f;
            if (face > 0.0f) { // a cliff near enough to touch: beds of rock laid across it, joints down it, and snow on the ledges alone
                float wv = 4.5f * vn3(NT, askew(P) * 0.021f, 154u) + 1.5f * vn3(NT, P * 0.085f, 140u) + 0.30f * vn3(NT, P * 0.42f, 141u), y = P.y + 0.20f * P.x - 0.12f * P.z + wv;
                float fine = 1.0f - ss(28.0f, 75.0f, t); // the joints and thin beds go first with distance
float tier = floor(y / 8.5f), yb = tier * 8.0f + fract(y / 8.5f) * (3.0f + floor(4.0f * u01(hashu(uint(int(tier) + 8192))))); // thick beds in one storey, thin in the next
                float bed = fract(yb), thin = fract(y / 0.37f + 0.35f * vn3(NT, P * 1.1f, 142u)), id = u01(hashu(uint(int(floor(yb)) + 65536)));
                float a1 = vn3(NT, P * 1.05f, 143u), a2 = vn3(NT, P * 3.4f, 144u) * ow(0.30f, fp), a3 = vn3(NT, P * 10.0f, 145u) * ow(0.10f, fp);
                float shelf = ss(0.80f, 0.98f, bed) * ow(1.7f, fp) * ss(-0.30f, 0.10f, vn3(NT, P * float3(0.11f, 0.05f, 0.11f), 157u)), under = (1.0f - ss(0.0f, 0.16f, bed)) * ow(1.7f, fp);
                float joint = 1.0f - ss(0.012f, 0.055f, fabs(vn3(NT, P * float3(0.50f, 0.11f, 0.50f) + 0.10f * a1 + 0.9f * vn3(NT, askew(P) * 0.055f, 156u), 146u))) * (0.25f + 0.75f * fine);
                float hgt = 0.5f + 0.32f * a1 + 0.20f * a2 + 0.10f * a3 + 0.16f * shelf - 0.30f * under - 0.35f * joint;
                float3 M = normalize(float3(-cn.x, 1.0f, -cn.y));
                M = normalize(M + float3(0.0f, 0.95f * shelf - 0.75f * under + 0.30f * (ss(0.75f, 1.0f, thin) - ss(0.25f, 0.0f, thin)) * ow(0.37f, fp) * fine, 0.0f));
                M = bump(NT, bump(NT, bump(NT, M, P, 1.05f, 0.85f, 143u), P, 3.4f, 0.60f * ow(0.30f, fp), 144u), P, 10.0f, 0.34f * ow(0.10f, fp), 145u);
                float3 c = mix(float3(0.070f, 0.070f, 0.076f), float3(0.235f, 0.208f, 0.180f), sat(0.25f + 0.55f * id + 0.30f * a1 + 0.12f * a2));
                c = mix(c, float3(0.20f, 0.13f, 0.085f), 0.35f * ss(0.15f, 0.45f, vn3(NT, P * float3(0.30f, 0.75f, 0.30f), 147u))); // rust, washed down
                c *= (0.55f + 0.75f * sat(hgt)) * (1.0f - 0.55f * joint) * (0.88f + 0.24f * thin * ow(0.37f, fp) * fine);
                // what a ledge will hold: whole faces blown bare, and here and there one bed that has kept its snow a long way
                float wide = vn3(NT, P * float3(0.040f, 0.055f, 0.040f), 149u), kept = vn3(NT, float3(P.x * 0.045f, floor(yb) * 0.61f, P.z * 0.045f), 150u);
                float lie = ss(0.50f, 0.57f, M.y + 0.22f * (hgt - 0.5f) + 0.05f * vn3(NT, P * 0.55f, 148u) - 0.09f + 0.42f * wide + 0.34f * shelf * ss(0.0f, 0.22f, kept));
                float edge = ss(0.40f, 0.52f, -cn.w + 0.55f * (hgt - 0.5f) + 0.10f * a2); // bare where the rock stands up through the snow
                Q.alb = mix(Q.alb, mix(c, SNOWA, lie), face);
                Q.snow = mix(Q.snow, lie, face);
                Q.N = normalize(mix(Q.N, M, face));
                Q.spec = mix(Q.spec, 0.05f * (1.0f - lie), face);
                k = mix(k, edge, face);
            }
            S.alb = mix(S.alb, Q.alb, k);
            S.snow = mix(1.0f, Q.snow, k);
            S.N = normalize(mix(S.N, Q.N, k));
        }
        S.alb = mix(S.alb, float3(0.035f, 0.20f, 0.60f),
                    0.82f * ss(0.22f, 0.62f, cn.w) * (0.75f + 0.25f * d1.w) * (1.0f - 0.6f * ds));
        float3 delta = P - F.rider.xyz;
        float contact = 1.0f - ss(0.015f, 0.60f, dot(delta, delta));
        float ao = cn.z * (1.0f - 0.43f * dep) * mix(0.80f, 1.06f, cav) * (0.72f + 0.28f * shd) *
                   (1.0f - 0.44f * contact), vis = 0.0f;
        if (dot(S.N, L) > -S.wrap) {
            float3 Q = P + float3(0.0f, 0.05f, 0.0f) + S.N * 0.03f;
            vis = sunStatic(Q, F, SM, 0.0f) * shd * (1.0f - 0.81f * shade) * (1.0f - 0.85f * sat(cn.w * 5.0f) * (1.0f - ss(0.20f, 0.24f, cn.w))); // the lee of a bump
            if (vis > 0.0f && t < 60.0f)
                vis *= sunRider(P, F, RS, 0.37f, 0.02f) * exp(-0.75f * lightTau(P, F, Lt));
            for (int i = 0; i < int(F.mood.z) && vis > 0.0f; i++) { // the rivals' shadows: a standing capsule each
                float3 f = F.riv[i].xyz - P;
                if (dot(f.xz, f.xz) > 196.0f)
                    continue;
                float h = F.riv[i].w, ly = 1.0f - L.y * L.y, k = clamp((L.y * dot(f, L) - f.y) / max(ly, 0.02f), 0.0f, h);
                float3 g = f + float3(0.0f, k, 0.0f);
                float s = max(dot(g, L), 0.0f), r = length(g - L * s), soft = 0.05f + 0.035f * s;
                vis *= 1.0f - 0.92f * (1.0f - ss(0.21f - soft, 0.21f + soft, r));
            }
        }
        // Grazing light skims the crust. Shield the lee pockets from the direct
        // beam while retaining blue skylight and bright glints above the ridges.
        float ridge = sat(cav + 0.17f * d1.w + 0.27f * d2.w + 0.15f * fb.w + 0.12f * overlap);
        float beam = 1.0f - S.snow * ((1.0f - ridge) * 0.43f + 0.09f * glaze + 0.065f * ds);
        lampN = S.N;
        lampA = S.alb * (0.84f + 0.16f * cav);
        col = sunShade(S, rd, L) * (vis * beam * sunLeft(F)) + S.alb * skyFill(skyAmb(S.N) * float3(0.80f, 0.89f, 1.0f), F) * (1.10f * ao);
        if (vis > 0.0f && t < 64.0f)
            col += SUNC * (glitter(P, S.N, normalize(L - rd), fp) * 4.8f * vis * S.snow * (1.0f - ss(34.0f, 64.0f, t)) *
                           (0.25f + 0.75f * ss(-0.2f, 0.4f, fb.z)) * (0.35f + 0.90f * cav) * (1.0f - F.wx.x));
    }
    if (wc < 1.0f)
        col = mix(flatLight(FC.sample(sAni, pu, gradient2d(pdx, pdy)).xyz *
                                (1.0f + 0.30f * clamp(d2.x + d1.y + d4.x, -1.0f, 1.0f) * (1.0f - ss(0.3f, 1.5f, fp))) *
                                mix(float3(0.36f, 0.48f, 0.74f), float3(1.0f), max(shd, F.wx.x)),
                            F),
                  col, wc);
    if (F.wx.z > 0.0f && t < 110.0f) { // snow driven along the ground: long pale tongues running with the wind
        float2 q = (P.xz - F.wind.xz) * float2(1.0f / 24.0f, 1.0f / 4.0f);
        float n = Fb.sample(sRep, q).x + 0.6f * Fb.sample(sRep, q * float2(3.0f, 2.0f) + 0.37f).y;
        float s = ss(-0.08f, 0.45f, n) * F.wx.z * (0.45f + 0.55f * F.wind.w) * (1.0f - ss(45.0f, 110.0f, t));
        col = mix(col, hazeCol(rd, F) * 1.25f, 0.75f * s);
    }
    if (F.aur.x > 0.0f && F.aur.z > 0.0f)
        col = underNight(col, float3(0.008f, 0.050f, 0.024f) * (F.aur.x * F.aur.z), F);
    if (F.night.x > 0.0f) {
        float3 to, e = spotLight(P, lampN, 0.10f, F, to);
        float much = dot(e, float3(0.3f, 0.55f, 0.15f));
        if (much > 0.002f) {
            e *= lampA * spotShade(P, F);
            if (t < 40.0f) // the crystals that happen to face the lamp
                e += float3(much * glitter(P, lampN, normalize(normalize(to) - rd), fp) * 1.6f * (1.0f - ss(25.0f, 40.0f, t)));
            col = underNight(col, e * 2.0f, F);
        }
    }
    float lk = length(F.lamp.zw);
    if (lk > 0.0f) {
        float2 h = F.lamp.zw / lk, d = P.xz - F.lamp.xy;
        float a = dot(d, h), b = fabs(dot(d, float2(-h.y, h.x))), w = 2.0f + a * 0.45f;
        if (a > 0.0f && a < 30.0f && b < w)
            col += float3(0.85f, 0.76f, 0.56f) * (0.7f * F.mood.x * lk * ss(0.0f, 2.0f, a) * (1.0f - ss(6.0f, 30.0f, a)) * (1.0f - ss(w * 0.5f, w, b)));
    }
    if (F.slope.z > 0.0f) { // its light on the snow about him
        float2 d = P.xz - F.rider.xz;
        float r2 = dot(d, d);
        if (r2 < 25.0f && fabs(P.y - F.rider.y) < 5.0f) { // the colour takes over from the white, which a tint alone would not show
            float3 hue = auroraHue(0.5f + 0.5f * sin(sqrt(r2) * 2.6f - (F.slope.w > 0.5f ? 0.0f : F.camP.w * 3.0f)));
            float k = F.slope.z * exp(-r2 * 0.28f);
            col = mix(col, hue * (dot(col, float3(0.3f, 0.55f, 0.15f)) * 1.25f), (0.8f - 0.3f * F.night.x) * k) + hue * (0.12f * k * k * F.night.x);
        }
    }
    return float4(air(col, F.camP.xyz, rd, t, F, Fb), 1.0f);
}
vertex TerO farV(uint vid [[vertex_id]], const device packed_float3* V [[buffer(1)]],
                 constant FrameU& F [[buffer(0)]]) {
    float3 p = float3(V[vid]);
    float2 e = min(p.xz - F.clip.xy, F.clip.xy + F.clip.z - p.xz);
    p.y -= 70.0f * ss(0.0f, 0.14f * F.clip.z, min(e.x, e.y));
    TerO o;
    o.P = p;
    o.pos = proj(p, F);
    return o;
}
fragment float4 farF(TerO in [[stage_in]], constant FrameU& F [[buffer(0)]], constant Geo& G [[buffer(1)]], texture2d<float> FC [[texture(0)]],
                     texture2d<float> Fb [[texture(1)]]) {
    float3 v = in.P - F.camP.xyz;
    float t = length(v);
    return float4(air(flatLight(FC.sample(sAni, polarUV(in.P.xz, G)).xyz, F), F.camP.xyz, v / t, t, F, Fb), 1.0f);
}
struct SkyO {
    float4 pos [[position]];
    float2 n;
};
vertex SkyO skyV(uint vid [[vertex_id]]) {
    SkyO o;
    o.n = float2(vid == 1 ? 3.0f : -1.0f, vid == 2 ? 3.0f : -1.0f);
    o.pos = float4(o.n, 0.0f, 1.0f);
    return o;
}
fragment float4 skyF(SkyO in [[stage_in]], constant FrameU& F [[buffer(0)]], texture2d<float> SK [[texture(0)]]) {
    float2 sn = in.n - F.jit.xy;
    float3 d = normalize(F.camF.xyz + F.camR.xyz * (sn.x * F.camR.w) + F.camU.xyz * (sn.y * F.camU.w)), L = F.sun.xyz;
    float3 c = d.y > -0.02f ? sky(d, L, F.camP.w, SK) : aerial(float3(0.5f), 60000.0f, d, L);
    float disk = ss(0.999982f, 0.999991f, dot(d, L)), veil = 0.0f; // veil: cloud in front of the northern lights
    if (F.aur.x > 0.0f && d.y > 0.0f)
        veil = 0.75f * SK.sample(sPan, float2(atan2(d.x, d.z) / TAU + 0.5f + F.camP.w * 0.00012f, 1.0f - sqrt(d.y)), level(0.0f)).x;
    if (F.wx.x > 0.0f) {
        float2 k = SK.sample(sPan, float2(atan2(d.x, d.z) / TAU + 0.5f + F.camP.w * (0.0003f + 0.0012f * F.wx.z),
                                          1.0f - sqrt(max(d.y, 0.0f))),
                             level(0.0f))
                       .xy;
        float mu = max(dot(d, L), 0.0f);
        float3 lid = hazeCol(d, F) * (0.80f + 0.20f * k.y + 0.16f * k.x - 0.10f * F.wx.z) +
                     SUNC * (0.09f * pow(mu, 24.0f) + 0.16f * pow(mu, 300.0f)) * (1.0f - F.wx.y);
        c = mix(c, lid, F.wx.x * (0.74f + 0.24f * F.wx.y));
        c = mix(c, hazeCol(d, F), F.wx.y * (1.0f - ss(0.02f, 0.40f, d.y)));
        disk *= 1.0f - F.wx.x;
    }
    if (F.aur.x > 0.0f) {
        float night = F.aur.z;
        // by day there would be nothing to see, so the sky is deepened behind them
        c *= mix(float3(1.0f), float3(0.38f, 0.50f, 0.74f), F.aur.x * (1.0f - night) * (1.0f - ss(0.30f, 0.65f, d.y - F.aur.w)));
        float3 lights = northern(d, F.camP.w, F.aur.y, F.aur.w) * (F.aur.x * mix(1.00f, 0.92f, night) * (1.0f - veil) * (1.0f - 0.55f * F.wx.x));
        c = underNight(c, lights, F);
    }
    return float4(c + float3(240.0f, 212.0f, 172.0f) * disk, 1.0f);
}

// ================================================================ live trench
kernel void trailClear(uint2 id [[thread_position_in_grid]], constant TrailU& U [[buffer(0)]],
                       texture2d<float, access::write> T [[texture(0)]]) {
    T.write(float4(0.0f), uint2((int2(id) + int2(U.ox, U.oz)) & (TRAIL_N - 1)));
}
kernel void trailStamp(uint2 id [[thread_position_in_grid]], constant TrailU& U [[buffer(0)]],
                       constant StampU* S [[buffer(1)]], texture2d<float, access::read_write> T [[texture(0)]]) {
    int2 g = int2(id) + int2(U.ox, U.oz);
    uint2 w = uint2(g & (TRAIL_N - 1));
    float x = (float(g.x) + 0.5f) * TRAIL_C, z = (float(g.y) + 0.5f) * TRAIL_C, cutD = 0.0f, berm = 0.0f, mark = 0.0f;
    bool any0 = false;
    // a clean trough pressed by a wide board: long soft walls, brushed floor, loose crumbs thrown to the outside. Nothing repeats along the cut
    float n1 = 0.034f * gn(x * 0.9f, z * 0.9f, 30u) + 0.022f * gn(x * 4.1f, z * 4.1f, 31u) +
               0.014f * gn(x * 12.0f, z * 12.0f, 32u);
    for (int i = 0; i < U.n; i++) {
        float4 a = S[i].a, b = S[i].b;
        float2 d = a.zw - a.xy;
        float l = max(length(d), 1e-4f);
        d /= l;
        float2 q = float2(x, z) - a.xy;
        float u = dot(q, d);
        if (b.x > 5.0f) { // a landing: an oval bowl, a rim of heaved-up blocks, and spray lying out along the way he was going
            float2 c = q - d * (0.5f * l);
            float a1 = dot(c, d) / (0.5f * l + b.z), a2 = (c.x * d.y - c.y * d.x) / b.z, ang = atan2(a2, a1),
                  r = sqrt(a1 * a1 + a2 * a2) + 2.6f * n1 + 0.10f * gn(ang * 2.2f, a.x + a.y, 51u);
            if (r > 2.6f)
                continue;
            any0 = true;
            float bowl = 1.0f - ss(0.25f, 1.05f, r), k = (r - 1.13f) / (r < 1.13f ? 0.14f : 0.34f),
                  rays = sat(0.5f + 0.9f * gn(ang * 5.0f, 0.4f * a.x + a.y, 52u)), front = 0.72f + 0.28f * sign(a1) * min(1.0f, abs(a1)),
                  fall = sat(1.0f - (r - 1.0f) / (0.55f + 0.95f * rays)) * ss(0.85f, 1.05f, r);
            cutD = min(cutD, -b.y * bowl * (1.0f + 0.16f * gn(x * 5.0f, z * 5.0f, 53u)));
            float lump = max(0.95f * crumbs(x, z, 0.11f, 0.70f * fall, 54u), 0.85f * crumbs(x - 0.3f * z, z + 0.2f * x, 0.24f, 0.34f * fall, 55u));
            berm = max(berm, b.y * front * (0.62f * exp(-k * k) * (0.7f + 0.5f * rays)) + lump * sat(b.y * 7.0f) * (0.35f + 0.65f * b.w));
            mark = max(mark, max(bowl, 0.8f * fall) * sat(0.45f + 6.0f * b.y));
            continue;
        }
        if (u < -0.05f || u > l + 0.05f)
            continue;
        float s = q.x * d.y - q.y * d.x, e = b.x, ae = fabs(e), loose = b.w, boost = ss(0.10f, 0.19f, b.y);
        if (fabs(s) > 2.2f)
            continue;
        any0 = true; // s grows to the rider's right
        // Penetration is recorded in metres at contact. Ice takes a score,
        // powder slumps back into the sides and spills over the outside edge.
        float dv = 1.0f + 0.086f * gn(z * 0.19f + x * 0.11f, 3.1f, 46u),
              slump = sat(0.45f + 0.55f * gn(x * 0.55f, z * 0.55f, 48u));
        float dep = b.y * dv, flr = 0.123f - 0.036f * ae + 0.04f * boost + b.z,
              hw = flr + 0.062f + dep * (0.75f + 0.90f * slump), aa = fabs(s) + n1 * (0.36f + loose),
              wall = 1.0f - ss(flr, hw, aa);
        float fl = -dep * wall * (1.0f + 0.38f * clamp(e * s / hw, -1.0f, 1.0f)) +
                   wall * min(0.009f, 0.17f * dep) *
                       (gn((s + 0.03f * gn(z * 2.0f, 0.3f, 36u)) * 16.0f, z * 0.6f, 33u) +
                        gn(x * 9.0f, z * 9.0f, 34u));
        cutD = min(cutD, fl);
        float outer = max(0.0f, -e * sign(s)), tt = (aa - hw - 0.036f) / (0.075f + 0.12f * outer + 0.08f * loose),
              bh = dep * (0.24f + 0.69f * outer + 0.17f * boost) * exp(-tt * tt);
        bh *= 0.90f + 0.28f * gn(x * 0.8f, z * 0.8f, 35u) + 0.20f * gn(x * 7.3f, z * 7.3f, 37u);
        float rim = ss(hw * 0.72f, hw * 1.05f, aa) * sat(dep * 10.0f),
              fall = 1.0f - sat((aa - hw) / (0.32f + 1.05f * outer + 0.6f * boost));
        fall *= fall;
        float c = 0.0f;
        if (fall > 0.01f && rim > 0.01f) {
            c = 0.80f * crumbs(x, z, 0.085f, 0.62f * fall, 42u);
            c = max(c, 0.72f * crumbs(x + 0.35f * z, z - 0.2f * x, 0.19f,
                                      0.20f * fall * (0.35f + 0.65f * outer + boost), 45u));
        }
        berm = max(berm, max(bh, 0.0f) + c * rim);
        mark = max(mark, max(wall, fall * rim) * sat(0.34f + 17.0f * dep + 0.17f * ae));
    }
    if (!any0)
        return;
    float4 o = T.read(w);
    T.write(float4(min(o.x, cutD), max(o.y, berm), max(o.z, mark), 1.0f), w);
}

// one level of the trench's mip chain, over a dirty rectangle only; the map wraps
kernel void trailMip(uint2 id [[thread_position_in_grid]], constant TrailU& U [[buffer(0)]],
                     texture2d<float, access::read> A [[texture(0)]],
                     texture2d<float, access::write> O [[texture(1)]]) {
    int m = int(O.get_width()) - 1, m2 = m * 2 + 1;
    int2 g = int2(id) + int2(U.ox, U.oz), s = g * 2;
    float4 v = float4(0.0f);
    for (int y = 0; y < 2; y++)
        for (int x = 0; x < 2; x++)
            v += A.read(uint2((s + int2(x, y)) & m2));
    O.write(v * 0.25f, uint2(g & m));
}

// ================================================================ powder
struct Em {
    float3 p, v;
    float te, str, burst, fast;
};
static Em emitter(uint id, uint seed, constant PartU& U, DEV const uint* cum, DEV const EmState* E,
                  texture3d<float> NT) {
    int lo = 0, hi = U.n - 1;
    while (hi - lo > 1) {
        int m = (lo + hi) / 2;
        if (cum[m] <= id)
            lo = m;
        else
            hi = m;
    }
    uint h0 = hashu(id * 2u + seed * 0x51ED270Bu), h1 = hashu(h0 + 1u), h2 = hashu(h1 + 2u), h3 = hashu(h2 + 3u),
         h4 = hashu(h3 + 4u), h5 = hashu(h4 + 5u);
    float f = sat((float(id - cum[lo]) + u01(h0)) / max(1.0f, float(cum[hi] - cum[lo])));
    float4 p = mix(E[lo].p, E[hi].p, f), v = mix(E[lo].v, E[hi].v, f), s = mix(E[lo].s, E[hi].s, f),
           u = mix(E[lo].u, E[hi].u, f);
    Em e;
    e.te = U.t0 + (float(lo) + f) / EM_RATE;
    e.str = p.w;
    e.burst = v.w;
    e.fast = ss(16.0f, 31.0f, length(v.xyz));
    float3 dir = normalize(v.xyz + float3(0.0f, 0.0f, 1e-3f));
    float along = (u01(h1) - 0.55f) * 1.35f + s.w;
    float rib = 0.55f + 0.55f * (0.5f + 0.5f * gn(e.te * 34.0f + along * 5.0f, along * 3.0f, 51u)) +
                0.45f * max(0.0f, gn(e.te * 11.0f, along * 1.7f, 52u)); // coherent fingers in the sheet
    float q = u01(h2), r = u01(h3), a = u01(h4) * TAU, c = u01(h5);
    float3 carve = v.xyz * u.w * (0.70f + 0.35f * r) + s.xyz * p.w * (1.0f + 7.4f * q * sqrt(q)) * rib +
                   u.xyz * p.w * (0.6f + 4.9f * r * c + 1.6f * q) *
                       rib; // a sheet that opens into a fan: the fastest snow goes widest and highest
    if (u01(hashu(h5 + 9u)) > 0.68f)
        carve = v.xyz * u.w * 0.55f + s.xyz * p.w * (0.6f + 2.7f * q) * rib +
                u.xyz * p.w * 0.24f * r; // a third skims off across the surface
    float3 rs = cross(u.xyz, dir), rad = cos(a) * dir + sin(a) * rs;
    float lobes = 0.65f + 0.7f * (0.5f + 0.5f * gn(a * 2.1f, e.te * 9.0f, 53u));
    // displaced snow escapes along the long edges and behind: little is thrown on ahead, where the rider is looking
    float3 fan = dir * cos(a) * (cos(a) < 0.0f ? 1.0f : 0.3f) + rs * sin(a) * 1.7f;
    float3 burst = v.xyz * u.w * (0.40f + 0.45f * r) + fan * p.w * (0.8f + 4.6f * q) * lobes +
                   u.xyz * p.w * (0.45f + 2.80f * r * sqrt(c)) * lobes;
    e.v = mix(carve, burst, sat(e.burst)) +
          (float3(u01(hashu(h5 + 1u)), u01(hashu(h5 + 2u)), u01(hashu(h5 + 3u))) - 0.5f) * (0.35f + 0.9f * p.w);
    e.p = p.xyz + dir * along + s.xyz * (0.10f + 0.16f * c) * (1.0f - sat(e.burst)) +
          rad * 0.45f * sqrt(q) * sat(e.burst) + u.xyz * 0.05f;
    return e;
}
static inline float3 drift(float3 p, float3 v, float age, float k, float3 vt) {
    return p + (v - vt) * (1.0f - exp(-k * age)) / k + vt * age;
}
kernel void splat(uint tid [[thread_position_in_grid]], constant PartU& U [[buffer(0)]],
                  DEV const uint* cum [[buffer(1)]], DEV const EmState* E [[buffer(2)]],
                  device atomic_uint* G [[buffer(3)]], texture3d<float> NT [[texture(0)]]) {
    uint id = U.first + tid * uint(U.stride);
    Em e = emitter(id, 1u, U, cum, E, NT);
    float age = U.time - e.te;
    if (age <= 0.0f || age > EM_LIFE)
        return;
    float hard = sat((e.str - 0.55f) * 1.5f);
    uint h = hashu(id + 991u);
    float k =
        (2.3f + 3.4f * u01(h)) * mix(1.0f, 0.52f, sat(e.burst * 2.5f)) * mix(1.0f, 0.74f, hard * (1.0f - sat(e.burst)));
    float3 p = drift(e.p, e.v, age, k, float3(0.45f, -0.42f - 0.35f * u01(hashu(h)), -0.25f)),
           q = p * 1.25f + float3(0.0f, -0.5f * U.time, 0.0f);
    p += 0.34f * pow(age, 0.8f) * float3(vn3(NT, q, 61u), 0.7f * vn3(NT, q, 62u), vn3(NT, q, 63u));
    q = p * 4.3f;
    p += 0.13f * sqrt(age) * float3(vn3(NT, q, 64u), vn3(NT, q, 65u), vn3(NT, q, 66u));
    float m = exp(-age * 1.55f) * (1.0f - ss(1.5f, EM_LIFE, age)) * ss(0.0f, 0.025f, age) *
              (0.35f + 1.3f * u01(hashu(h + 7u))) * (1.0f + 1.15f * hard);
    // Impact breaks the crust into clods. Leave a smaller fraction as suspended
    // dust so the chase camera can see the shoulders through the landing.
    m *= 1.0f - 0.34f * sat(e.burst);
    m *= 1.0f + 0.75f * e.fast * (1.0f - sat(e.burst)); // a fast edge leaves a longer, brighter trail
    float3 gp = float3(p.x / GH, (p.y + GSHEAR * p.z) / GH, p.z / GH) - U.grid.xyz - 0.5f, fl = floor(gp), f = gp - fl;
    int3 i = int3(fl);
    if (i.x < 0 || i.y < 0 || i.z < 0 || i.x >= GX - 1 || i.y >= GY - 1 || i.z >= GZ - 1)
        return;
    float3 gap = min(gp, float3(GX - 1, GY - 1, GZ - 1) - gp);
    m *= ss(0.0f, 13.0f, min(gap.x, gap.z)) * ss(0.0f, 6.0f, gap.y);
    for (int c = 0; c < 8; c++) {
        int3 o = int3(c & 1, (c >> 1) & 1, (c >> 2) & 1), j = i + o;
        float ww = (o.x ? f.x : 1.0f - f.x) * (o.y ? f.y : 1.0f - f.y) * (o.z ? f.z : 1.0f - f.z);
        atomic_fetch_add_explicit(&G[(j.z * GY + j.y) * GX + j.x], uint(m * ww * 512.0f + 0.5f), memory_order_relaxed);
    }
}
kernel void gridClear(uint id [[thread_position_in_grid]], device uint4* G [[buffer(0)]]) {
    G[id] = uint4(0u);
}
kernel void resolveDens(uint3 id [[thread_position_in_grid]], DEV const uint* G [[buffer(0)]],
                        constant PartU& U [[buffer(1)]], texture3d<float, access::write> D [[texture(0)]]) {
    float s = float(G[(id.z * GY + id.y) * GX + id.x]) / 512.0f * U.scale;
    D.write(float4(s / (1.0f + s * 0.085f)), id);
}
kernel void occupancy(uint3 id [[threadgroup_position_in_grid]], uint lane [[thread_index_in_simdgroup]],
                      uint lanes [[threads_per_simdgroup]], texture3d<float, access::read> D [[texture(0)]],
                      texture3d<float, access::write> O [[texture(1)]]) {
    // Retain the one-voxel halo used by trilinear sampling. Repeating edge voxels leaves the maximum unchanged.
    constexpr int side = BRICK + 2;
    int3 start = int3(id) * BRICK - 1;
    float m = 0.0f;
    for (uint i = lane; i < side * side * side; i += lanes) {
        int3 v = start + int3(i % side, (i / side) % side, i / (side * side));
        m = max(m, D.read(uint3(clamp(v, int3(0), int3(GX - 1, GY - 1, GZ - 1)))).x);
    }
    m = simd_max(m);
    if (lane == 0)
        O.write(float4(m), id);
}
kernel void lightVol(uint3 id [[thread_position_in_grid]], constant FrameU& F [[buffer(0)]],
                     texture3d<float> D [[texture(0)]], texture3d<float, access::write> Lt [[texture(1)]]) {
    float3 q = (float3(id) + 0.5f) * 2.0f, d = float3(F.sun.x, F.sun.y + GSHEAR * F.sun.z, F.sun.z) / GH,
           inv = 1.0f / float3(GX, GY, GZ);
    float t = 0.05f, dt = QL > 0 ? 0.17f : 0.12f, tau = 0.0f;
    const int NS = QL > 0 ? 8 : 15;
    const float gr = QL > 0 ? 1.34f : 1.17f;
    for (int i = 0; i < NS; i++) {
        float3 p = (q + d * (t + 0.5f * dt)) * inv;
        if (any(p < 0.0f) || any(p > 1.0f))
            break;
        tau += D.sample(sZero, p, level(0.0f)).x * dt;
        t += dt;
        dt *= gr;
    }
    Lt.write(float4(min(tau, 60.0f)), id);
}
static bool boxHit(float3 o, float3 inv, float3 a, float3 b, thread float& t0, thread float& t1) {
    float3 u = (a - o) * inv, v = (b - o) * inv, mi = min(u, v), ma = max(u, v);
    t0 = max(t0, max(mi.x, max(mi.y, mi.z)));
    t1 = min(t1, min(ma.x, min(ma.y, ma.z)));
    return t0 < t1;
}
kernel void powder(uint2 id [[thread_position_in_grid]], constant FrameU& F [[buffer(0)]],
                   depth2d<float> Dp [[texture(0)]], texture3d<float> Dn [[texture(1)]],
                   texture3d<float> Lt [[texture(2)]], texture3d<float, access::read> Oc [[texture(3)]],
                   texture3d<float> NT [[texture(4)]], depth2d_array<float> SM [[texture(5)]],
                   texture2d<float, access::write> O [[texture(6)]]) {
    uint2 fp = min(id * 2u + 1u, uint2(F.W - 1, F.Hh - 1));
    float2 n = (float2(fp) + 0.5f) / float2(F.W, F.Hh) * 2.0f - 1.0f;
    n.y = -n.y;
    n -= F.jit.xy;
    float3 ro = F.camP.xyz, ru = F.camF.xyz + F.camR.xyz * (n.x * F.camR.w) + F.camU.xyz * (n.y * F.camU.w);
    float rl = length(ru);
    float3 rd = ru / rl;
    float dz = Dp.read(fp), tt = dz > 1e-6f ? NEARZ / dz * rl : 60000.0f, t0 = 0.05f, t1 = min(tt, 34.0f);
    float3 q0 = float3(ro.x, ro.y + GSHEAR * ro.z, ro.z) / GH - F.grid.xyz,
           qd = float3(rd.x, rd.y + GSHEAR * rd.z, rd.z) / GH;
    qd = select(qd, float3(1e-5f), fabs(qd) < 1e-5f);
    if (F.misc.w < 0.5f || !boxHit(q0, 1.0f / qd, float3(0.5f), float3(GX, GY, GZ) - 0.5f, t0, t1)) {
        O.write(float4(0, 0, 0, 1), id);
        return;
    }
    float3 inv = 1.0f / float3(GX, GY, GZ), Ls = float3(0.0f), La = float3(0.0f);
    float lit = 0.0f, far = 0.0f; // the Aurora in the spray: how much of what is seen is his wake, and how far behind him
    float rn = ign(float2(id) + F.jit.z), clr = clamp(length(F.rider.xyz - ro), 1.4f, 5.5f), Tr = 1.0f, wsum = 0.0f, tp = 0.0f,
          cs = dot(rd, F.sun.xyz), hg = 0.64f / pow(1.36f - 1.2f * cs, 1.5f), hb = 0.36f / pow(1.64f - 1.6f * cs, 1.5f),
          ph = min(0.27f * hg + 0.10f * hb + 0.17f, 2.2f), t = t0;
    const int NS = QL > 0 ? 64 : 110;
    const float ds = QL > 0 ? 1.6f : 1.0f;
    for (int i = 0; i < NS && t < t1; i++) {
        int3 bc = clamp(int3(floor((q0 + qd * t) / float(BRICK))), int3(0), int3(GX, GY, GZ) / BRICK - 1);
        if (Oc.read(uint3(bc)).x <= 0.004f) {
            float3 ex = ((float3(bc) + select(float3(0.0f), float3(1.0f), qd > 0.0f)) * float(BRICK) - q0) / qd;
            t = max(t, min(ex.x, min(ex.y, ex.z))) + 0.004f;
            continue;
        }
        float dt = (0.085f + 0.017f * t) * ds, u = t + rn * dt;
        if (u >= t1)
            break;
        float3 q = (q0 + qd * u) * inv;
        float sg = Dn.sample(sZero, q, level(0.0f)).x *
                   ss(0.22f, 0.85f, u / clr); // the lens rides in clear air: nothing hangs right in front of it
        if (F.fx.x > 0.0f) // and a landing's cloud is thinned where it would hide the rider and the way on
            sg *= 1.0f - 0.56f * F.fx.x * inSight(ro + rd * u, F);
        if (sg > 0.004f) {                    // torn wisps and curdled lobes ride below the lattice's own scale
            float3 wp = ro + rd * u - float3(0.40f, -0.50f, -0.22f) * F.camP.w;
            float nz = 0.64f * vn3(NT, wp * 3.8f, 171u) + 0.42f * vn3(NT, wp.zxy * 11.5f, 172u);
            if (QL == 0 && t < 10.0f)
                nz += 0.26f * vn3(NT, wp.yzx * 31.0f, 173u);
            sg *= exp(2.65f * nz - 0.36f) * ss(0.0f, 0.18f, sg + 0.18f * nz + 0.03f);
            float a = 1.0f - exp(-sg * dt), w = Tr * a, tau = Lt.sample(sZero, q, level(0.0f)).x;
            Ls += SUNP * w * (ph * exp(-2.0f * tau) + 0.15f * exp(-0.45f * tau)) * (1.0f - 0.5f * F.wx.x);
            La += w * float3(0.27f, 0.41f, 0.68f) * (0.42f + 0.58f * exp(-0.55f * tau));
            if (F.slope.z > 0.0f) {
                float3 off = ro + rd * u - F.rider.xyz;
                float k = w * exp(-dot(off, off) * 0.012f);
                lit += k;
                far += k * length(off);
            }
            wsum += w;
            tp += w * u;
            Tr *= 1.0f - a;
            if (Tr < 0.02f)
                break;
        }
        t += dt;
    }
    if (wsum > 0.003f)
        Ls *= sunStatic(ro + rd * (tp / wsum), F, SM, 0.12f);
    float3 col = (Ls + La) * 0.90f;
    if (lit > 0.0f) {
        float bright = dot(col, float3(0.3f, 0.55f, 0.15f));
        col = mix(col, auroraHue(far / lit / 7.0f) * (bright * 1.7f), 0.85f * F.slope.z * sat(lit / max(wsum, 0.001f)));
    }
    if (F.night.x > 0.0f && wsum > 0.003f) {
        float3 to, e = spotLight(ro + rd * (tp / wsum), float3(0.0f, 1.0f, 0.0f), 1.0f, F, to);
        col = underNight(col, e * (1.5f * (1.0f - Tr)), F);
    }
    O.write(float4(col, 0.10f + 0.90f * Tr), id); // even the thickest cloud lets a little through
}
struct Grain {
    F4 p, v;
};
kernel void grains(uint tid [[thread_position_in_grid]], constant PartU& U [[buffer(0)]],
                   DEV const uint* cum [[buffer(1)]], DEV const EmState* E [[buffer(2)]], device Grain* C [[buffer(3)]],
                   texture3d<float> NT [[texture(0)]]) {
    uint id = U.first + tid * uint(U.stride);
    Em e = emitter(uint(float(id) * GRAIN_RATIO), 3u, U, cum, E, NT);
    float age = U.time - e.te;
    uint h = hashu(id * 3u + 77u);
    float r = min(0.026f, 0.0016f * pow(max(u01(h), 0.0016f), -0.50f)), big = u01(hashu(h + 22u));
    if (u01(hashu(h + 21u)) < 0.085f * sat((e.str - 0.40f) * 1.6f))
        r = 0.010f + 0.034f * big * big * big; // clods broken out by a hard edge or a heavy landing
    float small = sat(0.004f / r), k = 0.30f + 1.5f * small * u01(hashu(h));
    float3 vel = e.v * (1.12f - 0.25f * sat(r / 0.02f)), vt = float3(0.1f, -9.81f / k, 0.0f),
           p = drift(e.p, vel, max(age, 0.0f), k, vt);
    float dc = length(p - U.cam.xyz), rr = max(r, dc * U.pxAngle * 0.55f), al = sat(r * r / (rr * rr) * 1.6f + 0.10f);
    al *= ss(0.25f, 0.8f, dc) * ss(0.0f, 0.03f, age) * (1.0f - ss(1.1f, GRAIN_LIFE, age));
    if (age <= 0.0f)
        al = 0.0f;
    C[tid].p = float4(p, rr);
    C[tid].v = float4((vel - vt) * exp(-k * max(age, 0.0f)) + vt, al);
}
struct GraO {
    float4 pos [[position]];
    float2 q;
    float al [[flat]];
    float sd [[flat]];
    float gl [[flat]];
    float t;
};
static GraO
streak(uint vid, uint iid, float3 p, float3 v, float r, float al,
       constant FrameU& F) { // a lit bead drawn out along its path across one shutter; now and then a facet flashes
    float4 a = proj(p, F), b = proj(p + (v - F.cvel.xyz) * F.cvel.w, F);
    GraO o;
    float spin = u01(hashu(iid + 509u));
    float tw = sin(F.camP.w * (6.0f + 9.0f * spin) + TAU * u01(hashu(iid + 19u)));
    o.gl = 3.2f * ss(0.95f, 1.0f, tw) * spin;
    o.q = float2(vid & 1u ? 1.0f : -1.0f, vid & 2u ? 1.0f : -1.0f);
    o.al = al;
    o.sd = r > 0.0125f ? spin * TAU + 0.01f : 0.0f;
    o.t = a.w;
    if (a.w < 0.15f || b.w < 0.1f || al <= 0.002f) {
        o.pos = float4(0, 0, -1, 1);
        return o;
    }
    float2 asp = float2(F.camR.w, F.camU.w), s0 = a.xy / a.w * asp, s1 = b.xy / b.w * asp, d = s1 - s0;
    float l = length(d), rs = r / a.w;
    d = l > 1e-6f ? d / l : float2(1, 0);
    l = min(l, 0.10f);
    float2 c = s0 + d * (0.5f * l), pq = c + d * (o.q.x * (rs + 0.5f * l)) + float2(-d.y, d.x) * (o.q.y * rs);
    o.al *= mix(1.0f, 2.0f * rs / (2.0f * rs + l), 0.82f);
    o.pos = float4(pq / asp * a.w, a.z, a.w);
    return o;
}
vertex GraO grainV(uint vid [[vertex_id]], uint iid [[instance_id]], constant FrameU& F [[buffer(0)]],
                   const device Grain* C [[buffer(1)]]) {
    // The sliding history reindexes every frame. Preserve each grain's own spin.
    uint id = (uint(F.grid.w) + iid * uint(F.trail.w)) & 65535u;
    float3 p = C[iid].p.xyz;
    float dc = length(p - F.camP.xyz), r = min(C[iid].p.w, dc * 0.0062f), al = C[iid].v.w;
    al *= ss(0.7f, 3.2f, dc) * (1.0f - 0.35f * sat((r - 0.012f) / 0.022f));
    al *= 1.0f - (0.42f + 0.36f * F.fx.x) * inSight(p, F);
    GraO o = streak(vid, id, p, C[iid].v.xyz, r, al, F);
    float soft = (1.0f - ss(1.8f, 5.5f, dc)) * ss(0.005f, 0.012f, r);
    if (soft > 0.0f)
        o.sd = -soft; // a big one close by is a blur, never a hard white disc
    return o;
}
vertex GraO flakeV(uint vid [[vertex_id]], uint iid [[instance_id]], constant FrameU& F [[buffer(0)]]) {
    uint h = hashu(iid * 31u + 5u), h1 = hashu(h + 1u), h2 = hashu(h + 2u), h3 = hashu(h + 3u);
    const float3 B = float3(15.0f, 9.0f, 17.0f);
    // Integrate gusts, rather than multiplying a changing velocity by elapsed time.
    float a = F.camP.w * 0.71f + TAU * u01(h1), b = F.camP.w * 1.34f + TAU * u01(h3);
    float3 mean = float3(0.94f, -0.24f - 0.27f * u01(h), 0.25f),
           w = mean + float3(0.497f * cos(a), 0.201f * cos(b), -0.268f * sin(b)),
           travel = mean * F.camP.w + float3(0.70f * sin(a), 0.15f * sin(b), 0.20f * cos(b)),
           c = F.camP.xyz + F.camF.xyz * 7.5f, base = float3(u01(h1), u01(h2), u01(h3));
    float3 offset = fract(base + (travel - c) / B) - 0.5f, p = c + offset * B;
    if (iid & 1u) { // at speed, loose snow close over the piste goes by underneath
        float lift = u01(h2) * u01(h2);
        p.y = F.rider.y + F.slope.x * (p.x - F.rider.x) + F.slope.y * (p.z - F.rider.z) + 0.03f + 0.7f * lift;
        offset.y = 0.0f;
        w *= float3(1.0f, 0.0f, 1.0f);
    }
    float d = length(p - F.camP.xyz), size = (0.0016f + 0.0028f * u01(h)) * (F.mood.y == 1.0f ? 1.5f : 1.0f) * (iid % 23u == 0u ? 3.2f : 1.0f), // a few big enough to see
          r = max(size, d * F.camF.w * 0.60f);
    float fade = 1.0f - ss(0.38f, 0.5f, max(max(abs(offset.x), abs(offset.y)), abs(offset.z)));
    return streak(vid, iid, p, w, r,
                  (iid & 1u ? 1.5f * F.fx.w : 1.0f) * (0.30f + 0.45f * u01(hashu(h3))) * ss(0.5f, 1.9f, d) * fade * size / r, F);
}
// Weather snow in three depths round the lens: a few big soft ones close by, a shower of clear ones, a fine screen far off;
// in a storm some are driven along the ground as well. Each is wrapped in its own box carried ahead of the camera.
struct FallO {
    float4 pos [[position]];
    float2 q;
    float al [[flat]];
    float soft [[flat]];
    float3 col [[flat]];
    float2 mv [[flat]];
};
vertex FallO fallV(uint vid [[vertex_id]], uint iid [[instance_id]], constant FrameU& F [[buffer(0)]]) {
    uint h = hashu(iid * 29u + 11u), h1 = hashu(h + 1u), h2 = hashu(h + 2u), h3 = hashu(h + 3u);
    uint k = iid % 40u;
    int layer = k == 0u ? 0 : k < 18u ? 1 : (k >= 32u && F.wx.z > 0.0f) ? 3 : 2;
    float3 B = layer == 0 ? float3(7.0f, 6.0f, 8.0f) : layer == 1 ? float3(18.0f, 12.0f, 24.0f) :
               layer == 2 ? float3(48.0f, 24.0f, 48.0f) : float3(16.0f, 1.0f, 32.0f);
    float ahead = layer == 0 ? 3.5f : layer == 1 ? 11.0f : layer == 2 ? 30.0f : 12.0f;
    float fast = 1.0f + 0.25f * float(h & 3u), wob = F.camP.w * (0.8f + 0.5f * u01(h3)) + TAU * u01(h1);
    float3 c = F.camP.xyz + F.camF.xyz * ahead, base = float3(u01(h1), u01(h2), u01(h3));
    float3 travel = F.wind.xyz * fast + float3(0.45f * sin(wob), 0.12f * sin(wob * 1.7f), 0.30f * cos(wob));
    float3 v = F.gale.xyz * fast + float3(0.36f * cos(wob), 0.14f * cos(wob * 1.7f), -0.24f * sin(wob));
    float3 off = fract(base + (travel - c) / B) - 0.5f, p = c + off * B;
    float edge = max(abs(off.x), abs(off.z));
    if (layer == 3) { // hugging the snow under the rider
        float lift = u01(h2) * u01(h2);
        p.y = F.rider.y + F.slope.x * (p.x - F.rider.x) + F.slope.y * (p.z - F.rider.z) + 0.03f + 0.55f * lift;
        v.y = 0.0f;
        v.x += 3.0f;
    } else
        edge = max(edge, abs(off.y));
    float d = length(p - F.camP.xyz);
    float size = layer == 0 ? 0.013f + 0.015f * u01(h) : layer == 1 ? 0.009f + 0.009f * u01(h) :
                 layer == 2 ? 0.011f + 0.014f * u01(h) : 0.005f + 0.009f * u01(h);
    float r = max(size, d * F.camF.w * 0.75f);
    float al = (layer == 0 ? 0.55f : layer == 1 ? 0.95f : layer == 2 ? 0.62f : 0.55f) * min(1.0f, 1.4f * size / r);
    al *= F.wx.y * ss(0.45f, 1.6f, d) * (1.0f - ss(0.40f, 0.5f, edge));
    al *= 1.0f - (layer == 0 ? 0.65f : 0.25f) * inSight(p, F); // the rider and the gates stay readable
    float4 a = proj(p, F), b = proj(p + (v - F.cvel.xyz) * F.cvel.w, F);
    FallO o;
    o.q = float2(vid & 1u ? 1.0f : -1.0f, vid & 2u ? 1.0f : -1.0f);
    o.soft = layer == 0 ? 1.0f : 0.35f;
    o.al = al;
    // a flake is brighter than the haze behind it, or it cannot be seen
    o.col = weatherFog(SUNP * 0.45f * sunLeft(F) + float3(0.95f, 1.08f, 1.32f), d * 0.5f, (p - F.camP.xyz) / max(d, 0.01f), F);
    if (F.night.x > 0.0f) { // flakes crossing a beam are what shows it
        float3 to, e = spotLight(p, (F.camP.xyz - p) / max(d, 0.01f), 1.0f, F, to);
        o.col = underNight(o.col, e * 1.8f, F);
        al *= 1.0f + min(dot(e, float3(0.3f, 0.55f, 0.15f)), 0.6f);
        o.al = min(al, 1.0f);
    }
    o.mv = float2(0.0f);
    if (a.w < 0.15f || b.w < 0.1f || al <= 0.004f) {
        o.pos = float4(0, 0, -1, 1);
        return o;
    }
#ifdef TEMPORAL
    o.mv = motion(p - v * F.gale.w - F.pP.xyz, a.xy / a.w - F.jit.xy, F);
#endif
    float2 asp = float2(F.camR.w, F.camU.w), s0 = a.xy / a.w * asp, s1 = b.xy / b.w * asp, t = s1 - s0;
    float l = length(t), rs = r / a.w;
    t = l > 1e-6f ? t / l : float2(1, 0);
    l = min(l, 0.12f);
    float2 mid = s0 + t * (0.5f * l), pq = mid + t * (o.q.x * (rs + 0.5f * l)) + float2(-t.y, t.x) * (o.q.y * rs);
    o.al *= mix(1.0f, 2.0f * rs / (2.0f * rs + l), 0.6f);
    o.pos = float4(pq / asp * a.w, a.z, a.w);
    return o;
}
struct FallF {
    float4 c [[color(0)]];
#ifdef TEMPORAL
    float4 m [[color(1)]]; // its own motion in pixels, 0, 2; nothing where it is too faint to matter
#endif
};
fragment FallF fallF(FallO in [[stage_in]]) {
    float r2 = dot(in.q, in.q);
    if (r2 > 1.0f)
        discard_fragment();
    float u = 1.0f - r2, a = in.al * mix(ss(0.0f, 0.55f, sqrt(u)), u * u, in.soft);
    if (a < 0.02f)
        discard_fragment();
    FallF o;
    o.c = float4(in.col * a, a);
#ifdef TEMPORAL
    o.m = a > 0.18f ? float4(in.mv, 0.0f, 2.0f) : float4(0.0f);
#endif
    return o;
}
// at speed, and on boost, thin streaks of air slide out past the edges of the lens
struct WindO {
    float4 pos [[position]];
    float2 q;
    float al [[flat]];
};
vertex WindO windV(uint vid [[vertex_id]], uint iid [[instance_id]], constant FrameU& F [[buffer(0)]]) {
    uint h = hashu(iid * 37u + 3u), h1 = hashu(h + 1u), h2 = hashu(h + 2u);
    float run = F.camP.w * (1.5f + 1.3f * u01(h1)) + u01(h2);
    uint h3 = hashu(h2 + iid + uint(floor(run)) * 131u); // a new place every time round
    float s = fract(run), an = TAU * u01(h3);
    float2 dir = float2(cos(an), sin(an));
    float far = 0.50f + 0.58f * s + 0.16f * u01(hashu(h3)), len = 0.05f + 0.20f * F.fx.y * s, wide = 0.0011f + 0.0012f * u01(h);
    WindO o;
    o.q = float2(vid & 1u ? 1.0f : -1.0f, vid & 2u ? 1.0f : -1.0f);
    float2 p = dir * (far + 0.5f * len * o.q.x) + float2(-dir.y, dir.x) * (wide * o.q.y);
    p.y *= 0.85f;
    o.al = 0.34f * F.fx.y * sin(3.14159f * s);
    o.pos = float4(p.x, p.y, 0.999f, 1.0f);
    return o;
}
fragment float4 windF(WindO in [[stage_in]]) {
    float a = in.al * max(0.0f, 1.0f - in.q.x * in.q.x) * max(0.0f, 1.0f - in.q.y * in.q.y);
    return float4(float3(1.25f, 1.40f, 1.65f) * a, a);
}
// snow thrown up by the rivals: soft round puffs, moved on the CPU
struct PuffI {
    F4 p; // w radius
    F4 a; // cover, spin, dye (red, green, blue in bytes; 0 snow), how much its flare lights it
};
struct PufO {
    float4 pos [[position]];
    float3 P;
    float2 q;
    float2 al; // cover, spin
    float4 dye [[flat]]; // w how hot
    float3 lamp [[flat]];
};
vertex PufO puffV(uint vid [[vertex_id]], uint iid [[instance_id]], constant FrameU& F [[buffer(0)]],
                  const device PuffI* I [[buffer(1)]]) {
    PuffI i = I[iid];
    PufO o;
    o.q = float2(vid & 1u ? 1.0f : -1.0f, vid & 2u ? 1.0f : -1.0f);
    float dc = length(i.p.xyz - F.camP.xyz);
    o.P = i.p.xyz + (F.camR.xyz * o.q.x + F.camU.xyz * o.q.y) * (i.p.w * mix(0.45f, 1.0f, ss(1.0f, 7.0f, dc)));
    o.al = i.a.xy;
    o.al.x *= ss(0.8f, 4.5f, dc) * (1.0f - 0.7f * inSight(i.p.xyz, F));
    uint dye = uint(i.a.z);
    o.dye = float4(float(dye >> 16), float((dye >> 8) & 255u), float(dye & 255u), 0.0f) / 255.0f;
    o.dye.w = i.a.w;
    o.lamp = float3(0.0f);
    if (F.night.x > 0.0f) {
        float3 to;
        o.lamp = spotLight(i.p.xyz, -F.camF.xyz, 1.0f, F, to);
    }
    o.pos = proj(o.P, F);
    return o;
}
fragment float4 puffF(PufO in [[stage_in]], constant FrameU& F [[buffer(0)]], depth2d_array<float> SM [[texture(0)]],
                      texture2d<float> Fb [[texture(1)]]) {
    float r2 = dot(in.q, in.q);
    if (r2 > 1.0f)
        discard_fragment();
    float z = sqrt(1.0f - r2), c = cos(in.al.y), s = sin(in.al.y);
    float2 u = float2(in.q.x * c - in.q.y * s, in.q.x * s + in.q.y * c);
    float n = Fb.sample(sRep, u * 0.11f + in.al.y).x + 0.6f * Fb.sample(sRep, u * 0.31f + 0.3f * in.al.y).y;
    float a = in.al.x * z * z * sat(0.72f + 0.95f * n);
    float3 N = F.camR.xyz * in.q.x + F.camU.xyz * in.q.y - F.camF.xyz * z;
    float nl = sat(dot(N, F.sun.xyz) * 0.5f + 0.5f), vis = sunStatic(in.P, F, SM, 0.0f), t = length(in.P - F.camP.xyz);
    float3 col = SUNP * (0.16f + 0.62f * nl * nl) * vis * sunLeft(F) + skyFill(float3(0.27f, 0.41f, 0.68f), F), body = SNOWA;
    if (dot(in.dye.xyz, in.dye.xyz) > 0.0f) { // a flare's smoke: its own colour in whatever light there is
        body = in.dye.xyz;
        col = body * (SUNP * (0.22f + 0.45f * nl * nl) * (0.4f + 0.6f * vis) * sunLeft(F) + skyFill(float3(0.55f, 0.65f, 0.85f), F));
        col = underNight(col, body * (in.dye.w * 1.7f), F);
    }
    if (F.night.x > 0.0f)
        col = underNight(col, body * in.lamp * 1.5f, F);
    col = weatherFog(col, t, (in.P - F.camP.xyz) / max(t, 0.01f), F);
    a *= ss(0.4f, 1.4f, t);
    return float4(col * a, a);
}
// spots of light in the air (LifeGlow), added over the scene: lamps, flares, flashes, sparks and shafts in snowfall
struct GlowI {
    F4 a; // where, radius
    F4 b; // colour as it is to be seen; shape: 0 a point, 1 a halo, 2.x a streak whose tail is x seconds old, 3 a shaft
    F4 c; // the far end of a streak or shaft, from the near one; its radius there
};
struct GloO {
    float4 pos [[position]];
    float2 q;
    float3 col [[flat]];
    float shape [[flat]];
    float2 mv [[flat]];
    float2 streak [[flat]]; // a spark: its length and the radius of its far end, both in radii of the head
};
static GloO glowQuad(uint vid, GlowI g, constant FrameU& F) {
    GloO o;
    o.q = float2(vid & 1u ? 1.0f : -1.0f, vid & 2u ? 1.0f : -1.0f);
    o.shape = g.b.w;
    o.mv = float2(0.0f);
    o.streak = float2(0.0f, 1.0f);
    float3 p = g.a.xyz;
    float d = max(length(p - F.camP.xyz), 0.01f), r = g.a.w, keep = 1.0f, least = d * F.camF.w * 1.1f;
    if (g.b.w >= 2.0f) { // stretched from one end to the other
        float3 e = p + g.c.xyz;
        float4 a = proj(p, F), b = proj(e, F);
        if (a.w < 0.3f || b.w < 0.3f) {
            o.pos = float4(0, 0, -1, 1);
            o.col = float3(0.0f);
            return o;
        }
        float2 asp = float2(F.camR.w, F.camU.w), s0 = a.xy / a.w * asp, s1 = b.xy / b.w * asp, t = s1 - s0;
        float l = length(t);
        t = l > 1e-6f ? t / l : float2(1, 0);
        float r0 = max(r, least), r1 = max(g.c.w, least), end = o.q.x * 0.5f + 0.5f, w = mix(a.w, b.w, end), wide = mix(r0 / a.w, r1 / b.w, end);
        keep = min(1.0f, 0.4f + 0.6f * r / r0);
        float2 pq = mix(s0, s1, end) + t * (o.q.x * wide) + float2(-t.y, t.x) * (o.q.y * wide);
        if (g.b.w >= 4.0f) { // a spark: round at both ends, and q counted in radii of the head from the head
            float R0 = r0 / a.w, R1 = max(g.c.w, least * 0.6f) / b.w, W = max(R0, R1), along = end > 0.5f ? l + R1 : -R0;
            pq = s0 + t * along + float2(-t.y, t.x) * (o.q.y * W);
            o.streak = float2(l / R0, R1 / R0);
            o.q = float2(along, o.q.y * W) / R0;
        }
        o.pos = float4(pq / asp * w, NEARZ, w);
#ifdef TEMPORAL
        if (g.b.w < 3.0f || g.b.w >= 4.0f) { // a spark: where it was a frame ago is back along its tail
            float age = g.b.w < 3.0f ? g.b.w - 2.0f : fract(g.b.w);
            o.mv = motion(p + g.c.xyz * min(F.gale.w / max(age, 0.02f), 1.0f) - F.pP.xyz, a.xy / a.w - F.jit.xy, F);
        }
#endif
    } else {
        float3 to = (F.camP.xyz - p) / d;
        float pull = min(r * 0.8f, d * 0.4f); // out in front of the lamp it comes from
        p += to * pull;
        r *= (d - pull) / d;
        if (r < least) {
            keep = 0.35f + 0.65f * r / least;
            r = least;
        }
        o.pos = proj(p + (F.camR.xyz * o.q.x + F.camU.xyz * o.q.y) * r, F);
    }
    float T = exp(-max(d - 20.0f, 0.0f) * F.wx.w * 0.45f);
    o.col = underNight(float3(0.0f), g.b.xyz * (keep * T), F);
    return o;
}
vertex GloO glowV(uint vid [[vertex_id]], uint iid [[instance_id]], constant FrameU& F [[buffer(0)]], const device GlowI* I [[buffer(1)]]) {
    return glowQuad(vid, I[iid], F);
}
vertex GloO sparkV(uint vid [[vertex_id]], uint iid [[instance_id]], constant FrameU& F [[buffer(0)]], const device GlowI* I [[buffer(1)]]) {
    return glowQuad(vid, I[iid], F);
}
fragment FallF glowF(GloO in [[stage_in]]) {
    float a, core = 0.0f;
    if (in.shape >= 4.0f) { // a soft round glow drawn out along its flight, thinning and dimming to the far end
        float s = clamp(in.q.x, 0.0f, in.streak.x), k = s / max(in.streak.x, 0.001f), w = mix(1.0f, in.streak.y, k);
        float2 d = float2(in.q.x - s, in.q.y);
        float r2 = dot(d, d) / max(w * w, 0.001f);
        a = max(0.0f, 1.0f - r2);
        a = a * a * w;
        float piece = floor(in.shape); // 4 head, 5 tail; 6 and 7 the same with more to follow
        if (piece == 4.0f || piece == 6.0f) // the burning head
            core = exp(-7.0f * dot(in.q, in.q));
        else if (in.q.x < 0.0f) // a piece of tail: no cap on the near end, or the joins show as beads
            a = 0.0f;
        if (piece >= 6.0f && in.q.x > in.streak.x + 0.05f) // (a hair over, so that a bend leaves no nick)
            a = 0.0f;
    } else if (in.shape < 0.5f) {
        float r2 = dot(in.q, in.q);
        a = max(0.0f, 1.0f - r2);
        a *= a;
    } else if (in.shape < 1.5f) {
        float r2 = dot(in.q, in.q);
        a = max(0.0f, 1.0f - r2);
        a = a * a * a * 0.8f;
    } else if (in.shape < 3.0f) { // bright at the head
        float h = 0.5f - 0.5f * in.q.x;
        a = max(0.0f, 1.0f - in.q.y * in.q.y) * h * ss(0.0f, 0.12f, 1.0f - h * 0.96f);
    } else { // a shaft: soft sides, dying away from the lamp
        float s = max(0.0f, 1.0f - in.q.y * in.q.y), along = 0.5f + 0.5f * in.q.x;
        a = s * s * (1.0f - along) * ss(0.0f, 0.15f, along);
    }
    if (a < 0.004f)
        discard_fragment();
    FallF o;
    o.c = float4(in.col * a + max(in.col.r, max(in.col.g, in.col.b)) * core * 0.55f, 0.0f); // nothing is taken from what is behind
#ifdef TEMPORAL
    o.m = float4(in.mv, 0.0f, 2.0f);
#endif
    return o;
}
fragment float4 grainF(GraO in [[stage_in]], constant FrameU& F [[buffer(0)]]) {
    float r2 = dot(in.q, in.q);
    if (in.sd > 0.0f) {
        float an = atan2(in.q.y, in.q.x);
        r2 *= 1.18f + 0.20f * sin(an * 3.0f + in.sd) + 0.13f * sin(an * 7.0f + 2.0f * in.sd);
    }
    if (r2 > 1.0f)
        discard_fragment();
    float z = sqrt(1.0f - r2);
    float3 L = float3(dot(F.sun.xyz, F.camR.xyz), dot(F.sun.xyz, F.camU.xyz), -dot(F.sun.xyz, F.camF.xyz));
    float nl = sat(dot(normalize(float3(in.q, z)), L) * 0.6f + 0.5f), a = in.al * ss(0.0f, 0.5f, z);
    if (in.sd < 0.0f)
        a = mix(a, in.al * z * z * z, -in.sd);
    return float4((SUNP * (0.10f + 0.85f * nl * nl + in.gl * (1.0f - F.wx.x)) * F.rider.w * (1.0f - 0.3f * F.wx.x) +
                   skyFill(float3(0.27f, 0.41f, 0.68f), F)) *
                      a,
                  a);
}

// The boards of Kit.h, in its order from 1, each with its own base and top sheet. x across and y along the board, -1 to 1;
// w is roughly a pixel on it, so that the edges of the shapes do not crawl
static inline float artStep(float edge, float v, float w) { return ss(edge - w, edge + w, v); }
static inline float3 boardArt(int d, float x, float y, bool base, float fp) {
    float w = clamp(fp * 4.0f, 0.004f, 0.25f), ax = fabs(x);
    if (d == 1) { // Razorline: two long rails of colour, and a slash across
        float3 ground = base ? float3(0.80f, 0.82f, 0.86f) : float3(0.010f, 0.030f, 0.17f);
        float rail = artStep(0.52f, ax, w) * (1.0f - artStep(0.70f, ax, w));
        float slash = 1.0f - artStep(0.05f, fabs(y - 0.12f * x - 0.45f), w * 0.2f);
        float3 c = mix(ground, base ? float3(0.015f, 0.06f, 0.36f) : float3(0.55f, 0.58f, 0.62f), rail);
        return mix(c, float3(0.62f, 0.018f, 0.020f), slash);
    }
    if (d == 2) { // Softserve: soft waves
        float t = y * 5.5f + 0.55f * sin(x * 3.1f + y * 2.0f);
        float band = artStep(0.0f, sin(t * 2.2f), w * 4.0f);
        return base ? mix(float3(0.86f, 0.72f, 0.55f), float3(0.80f, 0.16f, 0.30f), band)
                    : mix(float3(0.85f, 0.30f, 0.42f), float3(0.30f, 0.72f, 0.52f), band);
    }
    if (d == 3) { // Porpoise: a sea, and something round in it
        float sea = artStep(0.10f + 0.16f * sin(x * 4.0f), y, w * 0.3f);
        float r = length(float2(x, (y - 0.55f) * 5.0f));
        float spot = 1.0f - artStep(0.62f, r, w);
        float3 c = base ? mix(float3(0.78f, 0.82f, 0.84f), float3(0.012f, 0.22f, 0.28f), sea)
                        : mix(float3(0.012f, 0.17f, 0.22f), float3(0.70f, 0.78f, 0.80f), sea);
        return mix(c, float3(0.80f, 0.20f, 0.05f), spot);
    }
    if (d == 4) { // Longshot: chevrons, all pointing the same way
        float f = fract(y * 3.2f + ax * 0.9f);
        float chev = artStep(0.62f, f, w * 2.0f) * artStep(0.12f, y + 0.55f, w);
        float mid_ = 1.0f - artStep(0.12f, ax, w);
        return base ? mix(float3(0.82f, 0.52f, 0.010f), float3(0.012f, 0.012f, 0.014f), mid_)
                    : mix(float3(0.012f, 0.012f, 0.016f), float3(0.82f, 0.52f, 0.010f), chev);
    }
    if (d == 5) { // Ridgeback: a line of peaks
        float peak = 0.34f * fabs(fract(x * 1.3f + 0.25f) * 2.0f - 1.0f) + 0.10f * fabs(fract(x * 3.7f) * 2.0f - 1.0f);
        float under = artStep(peak - 0.55f, y, w * 0.3f);
        float crest = 1.0f - artStep(0.035f, fabs(y + 0.55f - peak), w * 0.3f);
        float3 c = base ? mix(float3(0.055f, 0.030f, 0.016f), float3(0.60f, 0.20f, 0.015f), under)
                        : mix(float3(0.060f, 0.075f, 0.030f), float3(0.13f, 0.16f, 0.055f), under);
        return mix(c, float3(0.78f, 0.70f, 0.50f), crest);
    }
    if (d == 6) { // Grasshopper: spots
        float2 g = float2(x * 1.6f + 4.0f, y * 7.5f + 8.0f);
        g.x += 0.5f * step(0.5f, fract(floor(g.y) * 0.5f));
        float r = length(float2(fract(g.x), fract(g.y)) - 0.5f);
        float spot = 1.0f - artStep(0.30f, r, w * 3.0f);
        float ring = spot * artStep(0.17f, r, w * 3.0f);
        return base ? mix(float3(0.012f, 0.016f, 0.012f), float3(0.30f, 0.70f, 0.030f), ring)
                    : mix(float3(0.24f, 0.60f, 0.030f), float3(0.012f, 0.016f, 0.012f), spot);
    }
    // Hornet: warning stripes, and an arrowhead on the base
    float stripe = artStep(0.5f, fract(y * 4.0f + x * 0.55f), w * 2.0f);
    float head = 1.0f - artStep(0.0f, ax * 0.55f + y - 0.62f, w * 0.3f);
    float tip = head * artStep(0.18f, y, w * 0.3f);
    return base ? mix(float3(0.014f, 0.012f, 0.012f), float3(0.85f, 0.62f, 0.008f), tip)
                : mix(float3(0.85f, 0.62f, 0.008f), float3(0.014f, 0.012f, 0.012f), stripe);
}
// ================================================================ timber, rock, gates
struct Vtx {
    packed_float3 p;
    uint n;
    ushort2 uv;
    uchar4 m;
};
struct TreO {
    float4 pos [[position]];
    float3 P, N, q;
    float2 uv;
    float ao;
    float var [[flat]];
    uint mat [[flat]];
    float4 inst [[flat]];
#ifdef TEMPORAL
    float3 was; // where this point stood a frame ago
#endif
};
static float3 octN(uint a) {
    float2 e = float2(float(short(a & 0xffffu)), float(short(a >> 16))) / 32767.0f;
    float3 n = float3(e, 1.0f - fabs(e.x) - fabs(e.y));
    if (n.z < 0.0f) {
        float2 s = select(float2(-1.0f), float2(1.0f), n.xy >= 0.0f);
        n.xy = (1.0f - abs(n.yx)) * s;
    }
    return normalize(n);
}
static inline float3 orient(float3 p, float4 r) {
    p = float3(p.x * r.x - p.z * r.y, p.y, p.x * r.y + p.z * r.x);
    return p + float3(r.z, 0.0f, r.w) * p.y - float3(0.0f, r.z * p.x + r.w * p.z, 0.0f);
}
// How far the breeze, or the excitement, has carried a vertex of a national flag or of someone in the crowd at time tm.
static float3 sceneryMove(uint mat, float3 P, float3 N, float2 uv, float fx, float tm) {
    if (mat == uint(M_NATION)) {
        float a = tm * 6.2f - uv.x * 7.5f + P.z * 1.7f + uv.y * 0.9f;
        return N * (fx * (0.17f * sin(a) + 0.05f * sin(tm * 10.3f - uv.x * 14.0f + P.z))) +
               float3(0.0f, fx * fx * 0.06f * sin(tm * 3.1f + P.z), 0.0f);
    }
    float ph = uv.x * 6.2831853f, h = uv.y * 2.5f, w = 6.5f + 4.0f * fract(uv.x * 7.0f);
    float cheer = ss(-0.2f, 0.7f, sin(tm * 0.7f + ph * 3.0f)) * fx; // excitement comes in bursts
    float up = 0.018f * sin(tm * 2.3f + ph) * ss(0.7f, 1.0f, h);
    if (fx > 0.6f)
        up += max(0.0f, sin(tm * w + ph)) * 0.20f * ss(0.2f, 0.7f, cheer);
    float side = h * 0.030f * sin(tm * 1.7f + ph) + max(h - 1.15f, 0.0f) * 0.16f * cheer * sin(tm * w * 1.3f + ph);
    return float3(side * 0.7f, up, side * 0.7f);
}
// A flag that has been ridden over goes flat, with a bounce, the way the rider was going, and stays there. ago is taken off its age.
static float3 toppled(uint mat, float kind, float3 P, constant FrameU& F, float ago) {
    if (kind >= 0.0f || (mat != uint(M_POLE) && mat != uint(M_FLAG)))
        return P;
    for (int i = 0; i < MAXDOWN; i++) {
        float4 a = F.downA[i], b = F.downB[i];
        if (b.y < 0.0f)
            continue;
        float3 q = P - a.xyz;
        if (dot(q.xz, q.xz) > b.z * b.z || q.y > 3.0f || q.y < -1.2f)
            continue;
        float x = max(b.y - ago, 0.0f) / 0.30f;
        float an = b.x * (x < 1.0f ? x * x : 1.0f - 0.16f * exp(-3.2f * (x - 1.0f)) * fabs(sin((x - 1.0f) * 4.4f)));
        float2 d = float2(sin(a.w), cos(a.w));
        float s = dot(q.xz, d), sa = sin(an), ca = cos(an);
        float2 side = q.xz - d * s;
        s = s * ca + q.y * sa;
        float h = q.y * ca - (dot(q.xz, d)) * sa;
        return a.xyz + float3(side.x + d.x * s, h, side.y + d.y * s);
    }
    return P;
}
vertex TreO treeV(uint vid [[vertex_id]], uint iid [[instance_id]], constant FrameU& F [[buffer(0)]],
                  const device Vtx* V [[buffer(1)]], const device TInst* I [[buffer(2)]]) {
    Vtx v = V[vid];
    TInst t = I[iid];
    float3 q = orient(float3(v.p) * t.p.w, t.r), P = q + t.p.xyz;
    TreO o;
    o.mat = v.m.x;
    float fx = float(v.m.w) / 255.0f, tm = F.camP.w;
    if (o.mat == uint(M_FLAG) || o.mat == uint(M_BANNER))
        P += fx * float3(0.05f, 0.0f, 0.16f) *
             (sin(tm * 6.1f + P.x * 2.7f + P.y * 1.9f) + 0.6f * sin(tm * 9.7f + P.x * 5.3f));
    else if (t.m.w >= 0.0f && o.mat != uint(M_POLE) && o.mat != uint(M_ROCK)) {
        float k = sat(q.y / 12.0f);
        P += float3(1.0f, 0.0f, 0.4f) * (k * k * 0.055f * sin(tm * 1.1f + t.m.x * 40.0f) +
                                         0.010f * sat(length(q.xz)) * sin(tm * 2.7f + q.y * 2.0f + t.m.x * 90.0f));
    }
    o.N = orient(octN(v.n), t.r);
    o.uv = float2(v.uv) / 65535.0f;
    float3 still = P;
    if (o.mat == uint(M_NATION) || o.mat == uint(M_CROWD))
        P += sceneryMove(o.mat, still, o.N, o.uv, fx, tm);
#ifdef TEMPORAL
    o.was = toppled(o.mat, t.m.w, P, F, F.gale.w);
    if (o.mat == uint(M_NATION) || o.mat == uint(M_CROWD))
        o.was = still + sceneryMove(o.mat, still, o.N, o.uv, fx, F.pP.w);
#endif
    P = toppled(o.mat, t.m.w, P, F, 0.0f);
    if (o.mat == uint(M_NATION)) { // the folds tilt the cloth to the light
        float a = tm * 6.2f - o.uv.x * 7.5f + still.z * 1.7f + o.uv.y * 0.9f;
        o.N = normalize(o.N - float3(-o.N.z, 0.0f, o.N.x) * ((0.17f * sin(a) - o.uv.x * 1.27f * cos(a)) / 1.7f));
    }
    o.P = P;
    o.q = q;
    o.ao = float(v.m.z) / 255.0f;
    o.var = float(v.m.y) / 255.0f;
    o.inst = float4(t.m.x, t.m.y, t.m.z, t.p.w);
    o.pos = proj(P, F);
    return o;
}
// paint and jackets, in the order of the PT_ names in Scenery.h
// Where a piece of the sponsors' artwork lies in the one picture that holds it all (Sponsors.h, windows/Ads.h): corner, then size
static float4 adBox(int c) {
    if (c < 16)
        return float4(float(c % 4) * 0.25f, float(c / 4) * 0.0625f, 0.25f, 0.0625f);
    if (c < 32)
        return float4(float(c - 16) * 0.0625f, 0.25f, 0.0625f, 0.0625f);
    if (c < 48)
        return float4(float((c - 32) % 8) * 0.125f, 0.3125f + float((c - 32) / 8) * 0.03125f, 0.125f, 0.03125f);
    if (c < 64)
        return float4(float((c - 48) % 4) * 0.25f, 0.375f + float((c - 48) / 4) * 0.03125f, 0.25f, 0.03125f);
    if (c < 80)
        return float4(float((c - 64) % 4) * 0.25f, 0.5f + float((c - 64) / 4) * 0.0625f, 0.25f, 0.0625f);
    return float4(float((c - 80) % 8) * 0.125f, 0.75f + float((c - 80) / 8) * 0.125f, 0.125f, 0.125f);
}
static float4 adLook(float4 t) { return float4(pow(max(t.xyz, 0.0f), float3(2.2f)) * 0.86f + 0.004f, t.w); } // from the page to paint
// uv 0..1 across the piece, v down. dx, dy: how far uv moves from one pixel to the next
static float4 adGrad(texture2d<float> AD, int c, float2 uv, float2 dx, float2 dy) {
    float4 b = adBox(c);
    float2 q = b.xy + b.zw * clamp(uv, 0.006f, 0.994f);
    return adLook(AD.sample(sAni, q, gradient2d(dx * b.zw, dy * b.zw)));
}
// the same where there are no neighbours to ask: wide is how much of the piece one pixel covers
static float4 adLevel(texture2d<float> AD, int c, float2 uv, float wide) {
    float4 b = adBox(c);
    return adLook(AD.sample(sLin, b.xy + b.zw * clamp(uv, 0.006f, 0.994f), level(max(log2(max(wide * b.z * 4096.0f, 1e-4f)), 0.0f))));
}
static float3 paintCol(int i) {
    if (i == 0) return float3(0.52f, 0.025f, 0.018f);
    if (i == 1) return float3(0.012f, 0.13f, 0.52f);
    if (i == 2) return float3(0.80f, 0.53f, 0.012f);
    if (i == 3) return float3(0.014f, 0.24f, 0.075f);
    if (i == 4) return float3(0.85f, 0.19f, 0.006f);
    if (i == 5) return float3(0.66f, 0.055f, 0.22f);
    if (i == 6) return float3(0.008f, 0.30f, 0.31f);
    if (i == 7) return float3(0.14f, 0.035f, 0.30f);
    if (i == 8) return float3(0.74f, 0.76f, 0.78f);
    if (i == 9) return float3(0.012f, 0.030f, 0.11f);
    if (i == 10) return float3(0.29f, 0.55f, 0.030f);
    if (i == 11) return float3(0.19f, 0.016f, 0.032f);
    if (i == 12) return float3(0.010f, 0.011f, 0.014f);
    if (i == 13) return float3(0.060f, 0.072f, 0.095f);
    if (i == 14) return float3(0.52f, 0.27f, 0.17f);
    if (i == 15) return float3(0.19f, 0.13f, 0.065f);
    if (i == 16) return float3(0.46f, 0.36f, 0.16f);
    if (i == 18) return float3(0.150f, 0.075f, 0.032f); // fur: chamois, dark, winter white, fox, raven
    if (i == 19) return float3(0.045f, 0.028f, 0.018f);
    if (i == 20) return float3(0.62f, 0.60f, 0.54f);
    if (i == 21) return float3(0.50f, 0.135f, 0.018f);
    if (i == 22) return float3(0.008f, 0.009f, 0.016f);
    if (i == 23) return float3(0.60f, 0.27f, 0.010f); // beacon, lamp, tail lamp
    if (i == 24) return float3(0.70f, 0.68f, 0.55f);
    if (i == 25) return float3(0.45f, 0.012f, 0.008f);
    if (i == 27) return float3(0.45f, 0.30f, 0.075f); // straw, green lamp, ploughed snow
    if (i == 28) return float3(0.012f, 0.62f, 0.10f);
    if (i == 29) return float3(0.80f, 0.83f, 0.88f);
    if (i == 30) return float3(0.95f, 0.02f, 0.01f); // a start light
    if (i == 26) return float3(0.23f, 0.26f, 0.29f); // galvanised
    if (i == 40) return float3(0.20f, 0.22f, 0.24f); // a floodlight's glass, by day
    if (i == 31) return float3(0.95f, 0.16f, 0.004f); // a letter to collect, and the light about it
    if (i == 32) return float3(0.90f, 0.015f, 0.20f);
    if (i == 33) return float3(0.006f, 0.002f, 0.018f); // spilt oil, black going violet
    if (i >= 60) { // the buildings' own (Buildings.h): windows, lanterns, timber, render, stone and roofs
        if (i == 60 || i == 61) return float3(0.022f, 0.034f, 0.055f);
        if (i == 62) return float3(0.75f, 0.52f, 0.22f);
        if (i == 63) return float3(0.55f, 0.030f, 0.012f);
        if (i == 64) return float3(0.112f, 0.068f, 0.040f);
        if (i == 65) return float3(0.078f, 0.050f, 0.031f);
        if (i == 66) return float3(0.235f, 0.145f, 0.072f);
        if (i == 67) return float3(0.170f, 0.150f, 0.130f);
        if (i == 68) return float3(0.23f, 0.040f, 0.030f);
        if (i == 69) return float3(0.18f, 0.28f, 0.17f);
        if (i == 70) return float3(0.60f, 0.33f, 0.070f);
        if (i == 71) return float3(0.70f, 0.64f, 0.50f);
        if (i == 72) return float3(0.17f, 0.23f, 0.29f);
        if (i == 73) return float3(0.46f, 0.14f, 0.065f);
        if (i == 74) return float3(0.25f, 0.23f, 0.21f);
        if (i == 75) return float3(0.045f, 0.052f, 0.065f);
        return float3(0.095f, 0.090f, 0.088f);
    }
    return float3(0.030f, 0.033f, 0.042f);
}
// National flags. p.x runs from the hoist to the fly, p.y from the top down; each in its own proportions.
static float3 nationFlag(int c, float2 p) {
    float3 white = float3(0.80f, 0.81f, 0.82f), red = float3(0.55f, 0.016f, 0.022f), blue = float3(0.006f, 0.040f, 0.23f);
    float u = p.x, v = p.y;
    if (c >= 32) { // feather flags: one colour, with a white band
        float3 dye = c == 32 ? red : c == 33 ? blue : c == 34 ? float3(0.85f, 0.19f, 0.006f) : float3(0.80f, 0.53f, 0.012f);
        return v > 0.38f && v < 0.52f ? white : dye;
    }
    if (c == 13 && u < 0.5f && v < 0.5f) // New Zealand's canton is the Union
        c = 9, u *= 2.0f, v *= 2.0f;
    if (c == 0) { // Switzerland, square
        float x = fabs(u - 0.5f), y = fabs(v - 0.5f);
        return (x < 0.09375f && y < 0.3125f) || (y < 0.09375f && x < 0.3125f) ? white : red;
    }
    if (c == 1) // France
        return u < 0.33333f ? float3(0.0f, 0.022f, 0.29f) : u < 0.66667f ? white : float3(0.74f, 0.010f, 0.018f);
    if (c == 2) // Italy
        return u < 0.33333f ? float3(0.0f, 0.26f, 0.060f) : u < 0.66667f ? float3(0.87f, 0.88f, 0.86f) : float3(0.61f, 0.024f, 0.030f);
    if (c == 3) // Austria
        return v > 0.33333f && v < 0.66667f ? white : float3(0.57f, 0.012f, 0.027f);
    if (c == 4) // Germany
        return v < 0.33333f ? float3(0.008f, 0.008f, 0.008f) : v < 0.66667f ? float3(0.72f, 0.0f, 0.0f) : float3(0.93f, 0.62f, 0.0f);
    if (c == 5) { // Norway, 22 by 16
        float x = u * 22.0f, y = v * 16.0f;
        if ((x > 7.0f && x < 9.0f) || (y > 7.0f && y < 9.0f))
            return float3(0.0f, 0.016f, 0.105f);
        return (x > 6.0f && x < 10.0f) || (y > 6.0f && y < 10.0f) ? white : float3(0.49f, 0.004f, 0.024f);
    }
    if (c == 6) { // Sweden, 16 by 10
        float x = u * 16.0f, y = v * 10.0f;
        return (x > 5.0f && x < 7.0f) || (y > 4.0f && y < 6.0f) ? float3(0.99f, 0.60f, 0.0f) : float3(0.0f, 0.145f, 0.38f);
    }
    if (c == 7) { // Finland, 18 by 11
        float x = u * 18.0f, y = v * 11.0f;
        return (x > 5.0f && x < 8.0f) || (y > 4.0f && y < 7.0f) ? float3(0.0f, 0.028f, 0.23f) : white;
    }
    if (c == 8) // Japan
        return length(float2((u - 0.5f) * 1.5f, v - 0.5f)) < 0.3f ? float3(0.50f, 0.0f, 0.026f) : white;
    if (c == 9) { // United Kingdom, 60 by 30: the red saltire counterchanged, broad white uppermost at the hoist
        float x = u * 60.0f, y = v * 30.0f, ax = fabs(x - 30.0f), ay = fabs(y - 15.0f);
        if (ax < 3.0f || ay < 3.0f)
            return red;
        if (ax < 5.0f || ay < 5.0f)
            return white;
        float d1 = (2.0f * y - x) * 0.4472136f, d2 = (2.0f * y + x - 60.0f) * 0.4472136f, s = x < 30.0f ? 1.0f : -1.0f;
        if ((d1 * s > 0.0f && d1 * s < 2.0f) || (d2 * s > 0.0f && d2 * s < 2.0f))
            return red;
        return fabs(d1) < 3.0f || fabs(d2) < 3.0f ? white : blue;
    }
    if (c == 12) { // Canada, 2 by 1: red sides and a plain leaf, drawn as its right half and mirrored
        const float2 L[12] = {float2(0.0f, -0.38f), float2(0.08f, -0.22f), float2(0.15f, -0.26f), float2(0.12f, -0.05f),
                              float2(0.27f, -0.17f), float2(0.37f, -0.11f), float2(0.31f, 0.04f), float2(0.34f, 0.08f),
                              float2(0.15f, 0.19f), float2(0.02f, 0.19f), float2(0.02f, 0.36f), float2(0.0f, 0.36f)};
        float2 q = float2(fabs(u - 0.5f) * 2.0f, v - 0.5f);
        bool leaf = false;
        for (int i = 0, j = 11; i < 12; j = i++)
            if ((L[i].y > q.y) != (L[j].y > q.y) && q.x < L[i].x + (L[j].x - L[i].x) * (q.y - L[i].y) / (L[j].y - L[i].y))
                leaf = !leaf;
        return leaf || u < 0.25f || u > 0.75f ? red : white;
    }
    if (c == 10) // Netherlands
        return v < 0.33333f ? float3(0.42f, 0.012f, 0.020f) : v < 0.66667f ? white : float3(0.012f, 0.060f, 0.26f);
    if (c == 13) { // New Zealand, 60 by 30: the Union in the canton, four red stars edged white for the Southern Cross
        float2 q = float2(u * 60.0f, v * 30.0f);
        float d = min(min(length(q - float2(45.0f, 6.0f)), length(q - float2(39.0f, 13.0f))),
                      min(length(q - float2(51.0f, 11.5f)), length(q - float2(45.0f, 24.0f))));
        return d < 1.6f ? red : d < 2.6f ? white : blue;
    }
    if (c == 14) { // the United States: thirteen stripes, and the stars as even dots
        if (u < 0.4f && v < 0.53846f) {
            float2 q = float2(u / 0.4f * 6.0f, v / 0.53846f * 5.0f) - 0.5f, o = fabs(q - round(q));
            return length(o * float2(1.0f, 0.8f)) < 0.24f ? white : float3(0.012f, 0.030f, 0.130f);
        }
        return (int(v * 13.0f) & 1) == 0 ? float3(0.45f, 0.006f, 0.025f) : white;
    }
    if (u < 0.5f - fabs(v - 0.5f)) // Czechia
        return float3(0.006f, 0.062f, 0.21f);
    return v < 0.5f ? white : float3(0.68f, 0.006f, 0.010f);
}
// Orange netting: a diamond mesh cut from the panel's uv, a rope along the top and bottom. Returns how much of the pixel it covers.
static float netCover(float2 uv, float fp) {
    float a = uv.x * 20.0f + uv.y * 15.0f, b = uv.x * 20.0f - uv.y * 15.0f;
    float d = 0.5f - max(fabs(fract(a) - 0.5f), fabs(fract(b) - 0.5f)); // distance to the nearest cord, in cells
    float cord = 1.0f - ss(0.15f - fp * 6.0f, 0.15f + fp * 6.0f, d);
    float c = mix(cord, 0.70f, ss(0.007f, 0.022f, fp)); // far off it is a steady veil, never a moire
    return uv.y < 0.035f || uv.y > 0.965f ? 1.0f : c;
}
// Both meshes in a distance transition own complementary portions of the
// existing four samples. Dissolving entire pixels leaves a visible screen door.
struct CoverO {
    float4 color [[color(0)]];
    uint mask [[sample_mask]];
};
static uint forestCoverage(float fade, float coverage, float2 pixel) {
    if (fade >= 1.0f && coverage >= 1.0f)
        return 15u;
    float lo = max(0.0f, -fade), hi = fade < 0.0f ? 1.0f : fade;
    float rn = ign(pixel);
#ifdef TEMPORAL
    // One sample a pixel. The dither moves every frame and the upscaler gathers it.
    return coverage > 0.5f && rn >= lo && rn < hi ? 15u : 0u;
#endif
    uint start = uint(4.0f * lo + rn), end = uint(4.0f * mix(lo, hi, coverage) + rn);
    return (1u << end) - (1u << start);
}
#ifdef TEMPORAL
struct PropO {
    float4 color [[color(0)]];
    float4 m [[color(1)]]; // motion in pixels, the depth it belongs to, 1; zero for all that stands still
    uint mask [[sample_mask]];
};
#endif
#ifndef TEMPORAL
struct PropO {
    float4 color [[color(0)]];
    uint mask [[sample_mask]];
};
#endif
fragment PropO treeF(TreO in [[stage_in]], bool front [[front_facing]], constant FrameU& F [[buffer(0)]],
                      texture2d<float> BG [[texture(0)]], depth2d_array<float> SM [[texture(1)]],
                      texture3d<float> NT [[texture(2)]], texture2d<float> Fb [[texture(3)]],
                      texture2d<float> WM [[texture(4)]], texture3d<float> Lt [[texture(5)]],
                      texture2d<float> RS [[texture(6)]], texture2d<float> AD [[texture(7)]]) {
    float4 bg = BG.sample(sRep, in.uv), ad = float4(0.0f);
    if (int(in.mat) == M_AD) {
        ad = adGrad(AD, int(round(in.var * 255.0f)), in.uv, dfdx(in.uv), dfdy(in.uv));
        if (ad.w < 0.5f)
            discard_fragment();
    }
    float fw = max(fwidth(bg.w), 1e-3f), cov = 1.0f;
    float3 v = in.P - F.camP.xyz;
    float t = length(v), fp = t * F.camF.w;
    float3 rd = v / t, L = F.sun.xyz, N = normalize(in.N + 1e-6f);
    int m = int(in.mat);
    if (m == M_FAN)
        cov = sat((bg.w - 0.5f) / fw + 0.5f);
    float fade = in.inst.y;
    if (m == M_NET) { // cut out by dithering its coverage
        fade = netCover(in.uv, fp);
        if (fade <= 0.001f)
            discard_fragment();
    }
    uint mask = forestCoverage(fade, cov * ss(0.27f, 1.10f, t), in.pos.xy + F.jit.z);
    if (!mask)
        discard_fragment();
    if (m == M_FAN || m == M_NEEDLE || m == M_BARK || m == M_DEAD || (m == M_SNOW && in.inst.z > 3.0f)) {
        float keep = ss(1.2f, 5.5f, t); // a bough at the lens is a dark quarter of the picture
        float3 to = F.rider.xyz + float3(0.0f, 0.8f, 0.0f) - F.camP.xyz;
        float far = length(to), along = dot(v, to) / max(far, 0.01f);
        if (along > 0.0f && along < far - 0.6f)
            keep = min(keep, mix(0.12f, 1.0f, ss(0.45f, 1.7f, length(v - to * (along / max(far, 0.01f))))));
        if (keep < 1.0f && ign(in.pos.xy + F.jit.z + float2(31.0f, 17.0f)) >= keep)
            discard_fragment();
    }
    Surf S = newSurf(N, SNOWA);
    float ao = in.ao, soft = 0.0f;
    float3 q = in.q;
    float H = max(in.inst.z, 1.0f), hgt = sat(q.y / H);
    float3 crown = normalize(float3(q.x, 0.0f, q.z) / max(length(q.xz), 0.12f) + float3(0.0f, 0.55f, 0.0f));
    if (m == M_FAN || m == M_NEEDLE) {
        if (dot(N, rd) > 0.0f)
            N = -N;
        float far = m == M_NEEDLE ? 1.0f : ss(0.010f, 0.050f, fp);
        N = normalize(mix(N, crown, m == M_NEEDLE ? 0.60f : 0.50f));
        if (dot(N, rd) > 0.25f)
            N = normalize(N - rd * 0.6f);
        float k = in.var * 0.55f + 0.45f * u01(hashu(uint(in.inst.x * 65535.0f))),
              sh = m == M_FAN ? bg.x * (0.45f + 0.75f * bg.z) * 1.65f : 0.85f;
        S.alb = mix(float3(0.016f, 0.031f, 0.018f), float3(0.082f, 0.098f, 0.040f), k * k) * sh * 1.25f;
        float rime = m == M_FAN ? bg.y * ss(-0.35f, 0.5f, in.N.y) * 0.62f : 0.0f;
        S.alb = mix(S.alb, float3(0.60f, 0.66f, 0.74f), mix(rime, 0.12f, far * 0.7f));
        S.trans = 0.42f;
        S.wrap = 0.28f;
        S.spec = 0.03f * (1.0f - far);
        S.gloss = 24.0f;
        soft = 0.16f;
        S.snow = rime;
    } else if (m == M_SNOW) {
        S.snow = 1.0f;
        S.wrap = 0.12f;
        float grit = in.inst.z < 3.0f ? 0.5f : 1.0f; // on a boulder the full lumps read as a checker
        N = bump(NT, N, q, 7.0f, 0.42f * grit * ow(0.14f, fp), 95u);
        if (QL == 0)
            N = bump(NT, N, q, 34.0f, 0.22f * grit * ow(0.030f, fp), 96u);
        if (dot(N, rd) > 0.0f)
            N = normalize(N - 1.02f * dot(N, rd) * rd);
        if (fp > 0.03f && in.inst.z > 0.5f)
            N = normalize(mix(N, crown, 0.35f * ss(0.03f, 0.15f, fp)));
        soft = 0.04f;
        ao = (0.40f + 0.60f * ao) * (0.80f + 0.20f * N.y);
    } else if (m == M_ROCK) {
        if (in.inst.z < 0.5f) // a tower or a block of our own building, in metres: ten times the size of a boulder
            q = (q + 3.0f * float3(vn3(NT, q * 0.05f, 158u), vn3(NT, q * 0.06f, 159u), vn3(NT, q * 0.05f, 160u))) * 0.17f;
        float led = N.y + 0.13f * vn3(NT, q * 3.1f, 99u) + 0.12f * vn3(NT, q * 13.0f, 98u);
        N = bump(NT, bump(NT, N, q, 2.3f, 0.55f, 97u), q, 9.0f, 0.36f * ow(0.11f, fp), 98u);
        if (QL == 0)
            N = bump(NT, N, q, 40.0f, 0.26f * ow(0.025f, fp), 105u);
        S.N = N;
        rockMat(S, q, ss(0.52f, 0.80f, led), NT);
        if (in.inst.z < 0.5f) // a tower stands alone against the snow: the grey-brown of the cliffs, in beds, not the near black of a wet boulder
            S.alb = mix(S.alb * 1.55f + float3(0.030f, 0.027f, 0.024f), S.alb, S.snow) * (0.86f + 0.22f * vn3(NT, float3(q.x * 0.3f, q.y * 7.0f, q.z * 0.3f), 161u) * (1.0f - S.snow));
    } else if (m == M_BARK || m == M_DEAD) {
        float an = atan2(q.x, q.z);
        float3 bq = float3(an * 5.0f, q.y * 2.2f, 0.3f * q.y);
        float r1 = fabs(vn3(NT, bq + 0.8f * vn3(NT, bq * 2.0f, 100u), 101u)),
              r2 = vn3(NT, bq * float3(4.0f, 5.0f, 4.0f), 102u);
        S.alb = m == M_DEAD
                    ? mix(float3(0.13f, 0.11f, 0.095f), float3(0.36f, 0.31f, 0.265f), sat(0.5f + 0.5f * r2))
                    : mix(float3(0.030f, 0.023f, 0.018f), float3(0.155f, 0.115f, 0.085f), sat(r1 * 1.5f + 0.25f * r2));
        N = bump(NT, N, float3(q.x * 9.0f, q.y * 2.0f, q.z * 9.0f), 1.6f, 0.75f * ow(0.10f, fp), 103u);
        float pl = ss(0.34f, 0.58f,
                      0.75f * vn3(NT, q * float3(3.0f, 1.3f, 3.0f), 104u) + 0.35f * vn3(NT, q * 23.0f, 106u) +
                          0.55f * N.y - 0.25f * N.z);
        S.alb = mix(S.alb, SNOWA, 0.9f * pl);
        S.snow = pl;
    } else if (m == M_ICE) { // broken faces of old blue ice, paler where it is thin and along its cracks
        float3 fc = normalize(cross(dfdy(in.P), dfdx(in.P)));
        if (dot(fc, rd) > 0.0f)
            fc = -fc;
        if (dot(N, rd) > 0.0f)
            N = -N;
        N = normalize(mix(N, fc, 0.45f));
        N = bump(NT, bump(NT, N, in.P, 0.8f, 0.70f, 126u), in.P, 3.6f, 0.40f * ow(0.28f, fp), 127u);
        float big = vn3(NT, in.P * 0.30f, 128u), cloud = vn3(NT, in.P * 0.85f + 5.0f, 129u), crack = 0.0f;
        for (int i = 0; i < 3; i++) { // long clean breaks, each seen only for part of its way
            float3 d = i == 0 ? float3(0.80f, 0.25f, 0.55f) : i == 1 ? float3(-0.35f, 0.62f, 0.70f) : float3(0.15f, 0.93f, -0.33f);
            float c = dot(in.P, d) * (0.34f + 0.11f * float(i)) + 0.10f * big + 0.37f * float(i), l = fabs(fract(c) - 0.5f);
            float part = ss(0.05f, 0.35f, vn3(NT, in.P * 0.38f + 11.0f * float(i), 130u));
            crack = max(crack, part * (1.0f - ss(0.002f, 0.007f + 0.6f * fp, l)));
        }
        float air_ = ss(0.40f, 0.62f, vn3(NT, in.P * 9.0f, 133u)) * ss(0.05f, 0.40f, cloud) * ow(0.11f, fp); // trapped bubbles, in the cloudy parts
        S.alb = mix(float3(0.008f, 0.056f, 0.165f), float3(0.22f, 0.50f, 0.74f), sat(in.var + 0.22f * big - 0.04f));
        S.alb = mix(S.alb, float3(0.30f, 0.50f, 0.66f), 0.22f * ss(0.0f, 0.5f, cloud));
        S.alb = mix(S.alb, float3(0.46f, 0.66f, 0.80f), 0.20f * crack * ow(0.12f, fp) + 0.22f * air_);
        if (in.uv.y > 0.75f) { // out in the weather: rotten and white where it faces up, clear blue only in its deeper faces
            float rot = ss(0.02f, 0.55f, 0.30f + 0.55f * N.y + 0.75f * big + 0.35f * cloud);
            S.alb = mix(S.alb * float3(1.25f, 1.05f, 0.92f), float3(0.52f, 0.63f, 0.71f), 0.80f * rot);
        }
        S.trans = 0.25f;
        S.wrap = 0.35f;
        S.spec = 0.30f;
        S.gloss = 60.0f;
        if (in.uv.x > 0.75f) { // an icicle: nearly clear, white where it has air in it, the least blue
            N = normalize(mix(N, normalize(in.N + 1e-6f) * (dot(in.N, rd) > 0.0f ? -1.0f : 1.0f), 0.6f)); // round, not broken
            float thick = sat(dot(N, -rd));
            float vein = ss(-0.05f, 0.45f, vn3(NT, in.P * float3(13.0f, 1.6f, 13.0f), 134u) + 0.35f * cloud); // threads of air down its length; the rest is clear, and shows dim what is behind
            S.alb = mix(float3(0.115f, 0.155f, 0.195f), float3(0.50f, 0.61f, 0.72f), sat(0.75f * vein * (0.35f + 0.65f * thick) + 0.12f));
            S.trans = 0.50f;
            S.spec = 0.55f;
            S.gloss = 90.0f;
        }
    } else {
        if (dot(N, rd) > 0.0f)
            N = -N;
        ao = 1.0f;
        S.trans = m == M_POLE ? 0.0f : 0.55f;
        S.wrap = 0.2f;
        S.sheen = 0.04f;
        if (m == M_POLE) {
            S.alb = in.var > 0.1f ? float3(0.05f, 0.12f, 0.34f) : float3(0.035f, 0.045f, 0.065f);
            int dye = int(round(in.var * 255.0f)); // an easy run's marker pole: blue, its cap orange (Safety.h)
            if (dye == 36) S.alb = float3(0.020f, 0.14f, 0.62f);
            if (dye == 40) S.alb = float3(0.85f, 0.19f, 0.006f);
        if (m == M_POLE && in.var > 0.3f && in.var < 0.79f) { // the park: brushed steel, a painted deck, a big rusty pipe, timber
            float3 g = in.P;
            if (in.var < 0.46f) {
                S.alb = float3(0.30f, 0.32f, 0.35f) * (0.85f + 0.3f * vn3(NT, g * 9.0f, 120u));
                S.spec = 0.55f;
                S.gloss = 60.0f;
            } else if (in.var < 0.57f) {
                S.alb = mix(float3(0.62f, 0.045f, 0.020f), float3(0.75f, 0.72f, 0.66f), ss(0.30f, 0.33f, fabs(fract(g.z * 0.42f) - 0.5f)));
                S.spec = 0.25f;
                S.gloss = 50.0f;
            } else if (in.var < 0.66f) {
                float ru = vn3(NT, g * 1.3f, 121u) + 0.5f * vn3(NT, g * 6.0f, 122u);
                S.alb = mix(float3(0.055f, 0.20f, 0.19f), float3(0.24f, 0.085f, 0.030f), ss(0.05f, 0.45f, ru));
                S.spec = 0.16f;
                S.gloss = 30.0f;
            } else {
                float pl = fract(g.y * 3.6f), gr = vn3(NT, float3(g.x * 1.2f, g.y * 14.0f, g.z * 1.2f), 123u);
                S.alb = float3(0.20f, 0.105f, 0.050f) * (0.75f + 0.45f * gr) * (1.0f - 0.55f * ss(0.90f, 0.98f, pl) * ow(0.06f, fp));
            }
        } else if (m == M_POLE && in.var > 0.81f && in.var < 0.88f) { // whitewashed stone
            S.alb = float3(0.50f, 0.46f, 0.40f) * (0.80f + 0.25f * vn3(NT, in.P * 1.9f, 124u) + 0.15f * vn3(NT, in.P * 7.0f, 125u));
        }
        }
        else if (m == M_FLAG) {
            float code = round(in.var * 255.0f);
            bool alt = code >= 128.0f && code < 250.0f;
            float id = alt ? code - 128.0f : code, next = F.misc.x, act = 1.0f - ss(0.5f, 2.5f, id - next),
                  done = id < next - 0.5f && id < 250.0f ? 1.0f : 0.0f;
            if (id > 250.0f)
                act = 0.6f;
            float band = ss(0.10f, 0.12f, in.uv.y) * (1.0f - ss(0.88f, 0.90f, in.uv.y));
            float3 dye = alt ? mix(float3(0.64f, 0.14f, 0.005f), float3(1.0f, 0.39f, 0.012f), act)
                             : mix(float3(0.020f, 0.115f, 0.42f), float3(0.018f, 0.21f, 0.78f), act);
            S.alb = mix(float3(0.86f, 0.88f, 0.90f), dye, band);
            S.alb = mix(S.alb, S.alb * 0.45f + 0.10f, done);
            if (F.mood.w > 0.5f) { // high contrast: yellow and black stripes, mostly yellow on one side of the course, mostly black on the other
                float stripe = step(alt ? 0.72f : 0.28f, fract((in.uv.x + in.uv.y) * 2.0f));
                S.alb = mix(float3(0.95f, 0.66f, 0.0f) * (0.8f + 0.2f * act), float3(0.006f, 0.006f, 0.008f), alt ? stripe : 1.0f - stripe);
                S.alb = mix(S.alb, S.alb * 0.45f + 0.10f, done);
            }
            if (id == next - 1.0f)
                S.alb += float3(0.35f, 0.45f, 0.6f) * F.misc.y;
        } else {
            float tx = WM.sample(sLin, float2(in.uv.x, in.uv.y)).x;
            S.alb = mix(float3(0.016f, 0.030f, 0.062f), float3(0.90f), tx);
        }
        if (m == M_AD) {
            S.alb = in.ao < 0.5f ? float3(0.018f, 0.020f, 0.027f) : ad.xyz; // the back of a cut-out board: its shape, and dark
            S.trans = 0.0f;
            S.wrap = 0.25f;
        } else if (m == M_NET) {
            S.alb = float3(0.86f, 0.105f, 0.0f);
            S.trans = 0.25f;
            S.wrap = 0.25f;
        } else if (m == M_NATION) {
            S.alb = nationFlag(int(round(in.var * 255.0f)), in.uv);
            S.trans = 0.35f;
            S.wrap = 0.35f;
        } else if (m == M_CROWD || m == M_PAINT) {
            int c = int(round(in.var * 255.0f));
            S.alb = paintCol(c);
            S.trans = 0.0f;
            S.wrap = 0.35f;
            S.sheen = c == 14 ? 0.0f : 0.05f;
            if (c == 16) {
                S.spec = 0.5f;
                S.gloss = 40.0f;
            }
            if (c == 33) { // spilt oil (Items.h)
                S.spec = 0.6f;
                S.gloss = 140.0f;
                S.wrap = 0.1f;
            }
            ao = in.ao;
            if (c >= 64) { // boards and their grain, the joints of stonework, the mottle of render
                float3 g = in.P;
                if (c == 74 || c == 76) {
                    float course = g.y * 3.3f, along = (g.x + g.z) * 1.9f + 0.5f * floor(course);
                    float joint = max(ss(0.86f, 0.97f, fract(course)), ss(0.90f, 0.98f, fract(along))) * ow(0.05f, fp);
                    float stone = u01(hashu(uint(int(floor(course)) * 911 + int(floor(along)))));
                    S.alb *= (0.70f + 0.60f * stone) * (1.0f - 0.45f * joint);
                } else if (c == 71) {
                    S.alb *= 0.90f + 0.18f * vn3(NT, g * 2.3f, 126u);
                } else {
                    float gr = vn3(NT, float3(g.x * 1.2f, g.y * 14.0f, g.z * 1.2f), 123u);
                    S.alb *= 0.90f + 0.19f * gr * ow(0.05f, fp) + 0.06f * vn3(NT, g * 3.0f, 127u);
                    if (c != 64 && c != 75)
                        S.alb *= 1.0f - 0.5f * ss(0.90f, 0.98f, fract(g.y * 4.2f)) * ow(0.05f, fp);
                }
            }
        }
        N = bump(NT, N, in.P, 26.0f, 0.10f * ow(0.04f, fp), 109u);
    }
    S.N = N;
    float vis = dot(N, L) > -S.wrap || S.trans > 0.0f
                    ? sunStatic(in.P + L * (0.10f + soft * 1.8f) + N * 0.05f, F, SM, soft)
                    : 0.0f;
    if (vis > 0.0f && t < 24.0f)
        vis *= sunRider(in.P, F, RS, 0.37f, 0.05f) * exp(-0.6f * lightTau(in.P, F, Lt));
    float3 amb = skyFill(snowAmb(N, 0.42f + 0.25f * hgt), F);
    bool hang = m == M_ICE && in.uv.x > 0.75f;
    if (hang) // it passes on light from all round, so it is lit from the snow as much as from the blue above
        amb = mix(amb, float3(0.97f, 1.0f, 1.04f) * dot(amb, float3(0.25f, 0.62f, 0.13f)), 0.50f);
    float3 col = sunShade(S, rd, L) * vis * mix(1.0f, ao, 0.55f) * sunLeft(F) +
                 S.alb * amb * mix(float3(1.0f), float3(0.86f, 0.93f, 1.0f), S.snow) * (ao * 0.95f);
    col += F.fx.z * (S.alb * amb * 0.7f + float3(0.016f, 0.024f, 0.040f) * (0.4f + 0.6f * ao)); // dusk does not turn boughs to holes
    if (S.snow > 0.6f && vis > 0.0f && t < 22.0f && m == M_SNOW)
        col += SUNC * glitter(float3(in.P.x, 0.0f, in.P.z + in.P.y), N, normalize(L - rd), fp) * 3.0f * vis * (1.0f - F.wx.x);
    if (m == M_ICE) { // the day in it
        if (hang) { // no colour of its own: what it mirrors, most of all along its edges
            float3 rf = reflect(rd, N);
            float g = 1.0f - sat(dot(N, -rd)), l = dot(amb, float3(0.25f, 0.62f, 0.13f));
            float3 seen = mix(float3(0.80f, 0.84f, 0.90f), float3(0.50f, 0.62f, 0.82f), sat(rf.y)) * l * 1.6f;
            col = mix(col, seen, 0.12f + 0.60f * g * g * g) + float3(0.90f, 0.97f, 1.05f) * (l * g * g * (0.45f + 0.75f * vis));
        } else
            col += S.alb * amb * (in.uv.y > 0.75f ? float3(0.60f, 0.88f, 1.10f) * (0.20f + 1.1f * in.var * in.var) : float3(0.55f, 0.95f, 1.25f) * (0.35f + 5.0f * in.var * in.var));
    }
    if (F.night.x > 0.0f) {
        float3 to, e = spotLight(in.P, N, 0.25f + 0.4f * S.trans, F, to);
        col = underNight(col, e * S.alb * (1.9f * mix(1.0f, ao, 0.5f)), F);
    }
    if (m == M_POLE && in.var > 0.9f) // a lit window
        col = float3(2.6f, 1.35f, 0.42f) * (0.75f + 0.25f * in.uv.y) * max(F.mood.x, 1.0f);
    if (m == M_CROWD || m == M_PAINT) { // things on the move that shine for themselves
        int c = int(round(in.var * 255.0f));
        if (c == 23)
            col += float3(5.0f, 2.1f, 0.10f) * (max(1.0f, 0.6f * F.mood.x) * step(0.55f, fract(F.camP.w * 1.6f)));
        else if (c == 24 || c == 25 || c == 28 || c == 30)
            col += S.alb * (F.mood.x > 1.0f ? 3.5f * F.mood.x : 0.7f);
        else if (c == 40 && F.night.y > 0.0f) // a lamp's glass, burning
            col = underNight(float3(0.0f), float3(3.2f, 2.8f, 2.1f), F);
        else if (c == 31 || c == 32) // lit from within, not by the day
            col = S.alb * (1.25f + 1.1f * max(F.mood.x - 1.0f, 0.0f));
        else if (c == 33) // and the oil gives back the sky, most where it is seen edge on
            col += skyFill(float3(0.30f, 0.45f, 0.80f), F) * (0.008f + 0.22f * pow(1.0f - sat(abs(rd.y)), 4.0f));
    }
    if (m == M_PAINT && int(round(in.var * 255.0f)) >= 60 && int(round(in.var * 255.0f)) <= 63) { // a building's window or lantern
        int c = int(round(in.var * 255.0f));
        float lit = ss(1.05f, 1.85f, F.mood.x);
        if (c <= 61) { // glass shows the sky by day; some rooms are lit as the light goes
            float3 pane = normalize(in.N + 1e-6f); // glass is smooth: none of the grain of the walls
            float3 rf = reflect(rd, pane);
            float fres = 0.22f + 0.78f * pow(1.0f - sat(abs(dot(pane, rd))), 3.0f);
            float3 seenIn = mix(float3(0.62f, 0.70f, 0.80f), float3(0.20f, 0.36f, 0.72f), sat(rf.y * 2.0f + 0.35f * (in.P.y - floor(in.P.y))));
            seenIn = mix(seenIn, float3(0.09f, 0.11f, 0.11f), ss(0.14f, -0.30f, rf.y)); // and the dark of the wood below it
            col = col * 0.5f + seenIn * (fres * dot(amb, float3(0.25f, 0.62f, 0.13f)) * 1.7f);
            if (c == 60) { // lamp light behind it: no two walls quite alike, and no hard edges
                float tone = vn3(NT, in.P * 0.45f, 128u), low = vn3(NT, in.P * 1.7f, 129u);
                float3 warm = mix(float3(1.55f, 0.66f, 0.15f), float3(1.60f, 0.98f, 0.40f), tone);
                col = mix(col, warm * (0.72f + 0.22f * low) * min(0.85f + 0.14f * F.mood.x, 1.6f), lit);
            }
        } else
            col = mix(col, (c == 62 ? float3(3.0f, 1.45f, 0.36f) : float3(2.6f, 0.22f, 0.07f)) * min(0.6f + 0.22f * F.mood.x, 1.9f), max(lit, 0.12f));
    }
    PropO o;
    float3 seen = air(col, F.camP.xyz, rd, t, F, Fb);
    if (m == M_PAINT && int(round(in.var * 255.0f)) >= 31 && int(round(in.var * 255.0f)) < 60) // through fog too
        seen = mix(seen, col, 0.6f);
    o.color = float4(seen, 1.0f);
    o.mask = mask;
#ifdef TEMPORAL
    o.m = float4(0.0f);
    if (m == M_NATION || m == M_CROWD) {
        float w = max(dot(v, F.camF.xyz), 0.02f);
        float2 n = float2(dot(v, F.camR.xyz) / F.camR.w, dot(v, F.camU.xyz) / F.camU.w) / w;
        o.m = float4(motion(in.was - F.pP.xyz, n, F), in.pos.z, 1.0f);
    }
#endif
    return o;
}
// ---- life: chairs, animals, people, machines (Life.h). One vertex shader poses them all and treeF lights them
static float3 lifeTurn(float3 v, float yaw, float pitch, float roll) {
    float c = cos(roll), s = sin(roll);
    v = float3(v.x * c - v.y * s, v.x * s + v.y * c, v.z);
    c = cos(pitch);
    s = sin(pitch);
    v = float3(v.x, v.y * c + v.z * s, v.z * c - v.y * s);
    c = cos(yaw);
    s = sin(yaw);
    return float3(v.x * c + v.z * s, v.y, v.z * c - v.x * s);
}
static float3 lifeAbout(float3 v, float3 o, int axis, float an) { // turned about an axis through o: 0 x, 1 y, 2 z
    float3 d = v - o;
    float c = cos(an), s = sin(an);
    if (axis == 0)
        d = float3(d.x, d.y * c - d.z * s, d.y * s + d.z * c);
    else if (axis == 1)
        d = float3(d.x * c + d.z * s, d.y, d.z * c - d.x * s);
    else
        d = float3(d.x * c - d.y * s, d.x * s + d.y * c, d.z);
    return o + d;
}
static float3 lifeLimb(float3 p, uint kind, float2 pv, float phase, float amp, float pose) {
    float side = p.x < 0.0f ? -1.0f : 1.0f;
    if (kind == 1u || kind == 2u) { // wings; the hand (2) lags the arm
        if (kind == 2u)
            p = lifeAbout(p, float3(side * pv.y, pv.x, 0.0f), 2, side * sin(phase - 1.1f) * amp * 0.7f);
        return lifeAbout(p, float3(0.0f, pv.x, 0.0f), 2, side * (sin(phase) * amp + pose));
    }
    if (kind == 3u || kind == 4u)
        return lifeAbout(p, float3(0.0f, pv.x, pv.y), 0, sin(phase + (kind == 4u ? 3.14159f : 0.0f)) * amp);
    if (kind == 5u || kind == 6u)
        return lifeAbout(p, float3(0.0f, pv.x, pv.y), 0, pose);
    if (kind == 7u)
        return lifeAbout(p, float3(0.0f, pv.x, pv.y), 1, phase);
    if (kind == 8u)
        return lifeAbout(p, float3(0.0f, pv.x, pv.y), 0, phase);
    if (kind == 9u) { // a spectator's arm: in by phase, out and up by amp, forward by pose
        float3 o = float3(side * 0.21f, pv.x, pv.y);
        return lifeAbout(lifeAbout(lifeAbout(p, o, 1, -side * phase), o, 2, side * amp), o, 0, pose);
    }
    return p;
}
vertex TreO lifeV(uint vid [[vertex_id]], uint iid [[instance_id]], constant FrameU& F [[buffer(0)]],
                  const device Vtx* V [[buffer(1)]], const device LInst* I [[buffer(2)]]) {
    Vtx v = V[vid];
    LInst t = I[iid];
    float3 p = float3(v.p), n = octN(v.n);
    uint kind = v.m.w;
    float2 pv = float2(v.uv) / 65535.0f * 16.0f - 8.0f;
    float3 q = lifeLimb(p, kind, pv, t.r.w, t.a.x, t.a.y), qn = lifeLimb(p + n * 0.02f, kind, pv, t.r.w, t.a.x, t.a.y) - q;
    TreO o;
    bool moving = t.s.w >= 0.0f;
    bool art = uint(v.m.x) == uint(M_AD); // a sponsor's artwork, on anything still or moving as one piece
    o.mat = moving && !art ? uint(M_CROWD) : uint(v.m.x);
    o.N = normalize(lifeTurn(moving ? qn : n, t.r.x, t.r.y, t.r.z) + 1e-6f);
    float3 P = lifeTurn(q * t.p.w, t.r.x, t.r.y, t.r.z) + t.p.xyz;
#ifdef TEMPORAL
    o.was = lifeTurn(lifeLimb(p, kind, pv, t.s.z, t.a.w, t.a.z) * t.p.w, t.q.w, t.s.x, t.s.y) + t.q.xyz;
#endif
    uint code = uint(v.m.y);
    if (code >= 200u && !art) { // clothes and kit in whatever colours this one bought
        uint h = hashu(uint(max(t.s.w, 0.0f) * 60000.0f) * 31u + code);
        uint pick = h % 10u;
        uint col = code >= 220u ? (pick < 5u ? pick + 1u : pick + 5u) : code >= 210u ? (pick < 4u ? 12u : pick < 7u ? 13u : pick < 9u ? 9u : 11u) : pick < 8u ? pick : pick + 2u;
        o.var = float(col) / 255.0f;
    } else
        o.var = float(code) / 255.0f;
    o.P = P;
    o.q = q;
    o.uv = uint(v.m.x) == uint(M_ICE) || art ? float2(v.uv) / 65535.0f : float2(0.5f, 0.5f); // ice says there whether it is an icicle
    o.ao = float(v.m.z) / 255.0f;
    o.inst = float4(0.0f, 1.0f, 0.0f, 1.0f);
    o.pos = proj(P, F);
    return o;
}
// ---- portraits: every variety of tree, drawn at launch from its finest mesh on eight bearings. Beyond the first few rows the forest is
// made of these, relit per pixel from stored normals, occlusion and depth, so a fir at two hundred metres still has all its boughs
struct ImbO {
    float4 pos [[position]];
    float3 N, q;
    float2 uv;
    float ao, dp;
    float var [[flat]];
    uint mat [[flat]];
};
struct ImbF {
    float4 a [[color(0)]];
    float4 b [[color(1)]];
};
vertex ImbO impBakeV(uint vid [[vertex_id]], const device Vtx* V [[buffer(1)]], constant F4& A [[buffer(2)]],
                     constant F4& D [[buffer(3)]]) {
    Vtx v = V[vid];
    ImbO o;
    o.q = float3(v.p);
    o.N = octN(v.n);
    o.uv = float2(v.uv) / 65535.0f;
    o.ao = float(v.m.z) / 255.0f;
    o.var = float(v.m.y) / 255.0f;
    o.mat = v.m.x;
    o.dp = (o.q.x * A.y + o.q.z * A.x) / D.x;
    o.pos =
        float4((o.q.x * A.x - o.q.z * A.y) / D.x, (o.q.y - D.y) / (D.z - D.y) * 2.0f - 1.0f, 0.5f + 0.49f * o.dp, 1.0f);
    return o;
}
fragment ImbF impBakeF(ImbO in [[stage_in]], constant F4& A [[buffer(2)]], texture2d<float> BG [[texture(0)]],
                       texture3d<float> NT [[texture(1)]]) {
    float4 bg = BG.sample(sRep, in.uv);
    int m = int(in.mat);
    if (m == M_FAN && bg.w < 0.42f)
        discard_fragment();
    float3 r = float3(A.x, 0.0f, -A.y), c = float3(A.y, 0.0f, A.x), N = normalize(in.N + 1e-6f), q = in.q, alb = SNOWA;
    float ao = in.ao;
    if (m == M_FAN || m == M_NEEDLE) {
        if (dot(N, c) < 0.0f)
            N = -N;
        N = normalize(
            mix(N, normalize(float3(q.x, 0.0f, q.z) / max(length(q.xz), 0.12f) + float3(0.0f, 0.55f, 0.0f)), 0.45f));
        float k = in.var * 0.7f + 0.15f;
        alb = mix(float3(0.016f, 0.031f, 0.020f), float3(0.076f, 0.094f, 0.042f), k * k) *
              (m == M_FAN ? bg.x * (0.45f + 0.75f * bg.z) * 2.05f : 0.8f);
        if (m == M_FAN)
            alb = mix(alb, float3(0.60f, 0.67f, 0.76f), bg.y * ss(-0.35f, 0.5f, in.N.y) * 0.62f);
    } else if (m == M_SNOW) {
        N = bump(NT, N, q, 7.0f, 0.42f, 95u);
        ao = (0.40f + 0.60f * ao) * (0.80f + 0.20f * N.y);
    } else {
        float n = vn3(NT, q * float3(9.0f, 2.0f, 9.0f), 103u);
        alb = m == M_DEAD ? mix(float3(0.13f, 0.11f, 0.095f), float3(0.36f, 0.31f, 0.265f), 0.5f + 0.5f * n)
                          : mix(float3(0.030f, 0.023f, 0.018f), float3(0.12f, 0.09f, 0.07f), 0.5f + 0.5f * n);
    }
    if (dot(N, c) < 0.0f)
        N = normalize(N - 1.02f * dot(N, c) * c);
    ImbF o;
    o.a = float4(sqrt(alb), 1.0f);
    o.b = float4(dot(N, r) * 0.5f + 0.5f, N.y * 0.5f + 0.5f, ao, in.dp * 0.5f + 0.5f);
    return o;
}
struct ImpO {
    float4 pos [[position]];
    float3 P;
    float2 uv;
    float3 d [[flat]];
    float3 k [[flat]];
    float3 m [[flat]];
};
vertex ImpO impV(uint vid [[vertex_id]], uint iid [[instance_id]], constant FrameU& F [[buffer(0)]],
                 constant F4* D [[buffer(1)]], const device TInst* I [[buffer(2)]]) {
    TInst t = I[iid];
    int v = int(t.m.w + 0.5f);
    F4 b = D[v];
    float2 q = float2(vid & 1u ? 1.0f : -1.0f, float(vid >> 1)), e = F.camP.xz - t.p.xz;
    e /= max(length(e), 1e-3f);
    float a = fract(atan2(e.x * t.r.x + e.y * t.r.y, e.y * t.r.x - e.x * t.r.y) / TAU + 1.0f) * float(IMP_AZ),
          f = min(floor(a), float(IMP_AZ - 1)), l0 = float(v * IMP_AZ);
    ImpO o;
    o.d = float3(e.x, 0.0f, e.y);
    o.k = float3(l0 + f, l0 + fmod(f + 1.0f, float(IMP_AZ)), ss(0.30f, 0.70f, a - f));
    o.m = float3(t.m.x, t.m.y, b.x * t.p.w);
    o.uv = float2(q.x * 0.5f + 0.5f, 1.0f - q.y);
    o.P = t.p.xyz + float3(e.y, 0.0f, -e.x) * (q.x * b.x * t.p.w) + float3(0.0f, mix(b.y, b.z, q.y) * t.p.w, 0.0f);
    o.pos = proj(o.P, F);
    return o;
}
fragment CoverO impF(ImpO in [[stage_in]], constant FrameU& F [[buffer(0)]], texture2d_array<float> A [[texture(0)]],
                     texture2d_array<float> B [[texture(1)]], depth2d_array<float> SM [[texture(2)]],
                     texture2d<float> Fb [[texture(3)]]) {
    float4 a = float4(0.0f), b = float4(0.0f);
    if (in.k.z < 0.999f) {
        float w = 1.0f - in.k.z;
        a = w * A.sample(sTri, in.uv, uint(in.k.x), bias(-0.6f));
        b = w * B.sample(sTri, in.uv, uint(in.k.x), bias(-0.6f));
    }
    if (in.k.z > 0.001f) {
        a += in.k.z * A.sample(sTri, in.uv, uint(in.k.y), bias(-0.6f));
        b += in.k.z * B.sample(sTri, in.uv, uint(in.k.y), bias(-0.6f));
    }
    float cov = sat(a.w * 1.35f);
    uint mask = forestCoverage(in.m.y, cov, in.pos.xy + F.jit.z);
    if (!mask || a.w <= 0.0f)
        discard_fragment();
    a.xyz /= a.w;
    b = saturate(b / a.w); // colour was averaged with its cover, so edges never fringe
    float2 n = b.xy * 2.0f - 1.0f;
    float3 r = float3(in.d.z, 0.0f, -in.d.x),
           N = normalize(r * n.x + float3(0.0f, n.y, 0.0f) + in.d * sqrt(max(0.02f, 1.0f - dot(n, n)))), L = F.sun.xyz;
    float dp = b.w * 2.0f - 1.0f;
    float3 P = in.P + in.d * (dp * in.m.z), v = P - F.camP.xyz;
    float t = length(v);
    float3 rd = v / t;
    Surf S = newSurf(N, a.xyz * a.xyz);
    S.snow = ss(0.22f, 0.50f, S.alb.y);
    S.alb *= mix(0.80f + 0.45f * in.m.x, 1.0f, S.snow);
    S.wrap = mix(0.28f, 0.14f, S.snow);
    S.trans = 0.42f * (1.0f - S.snow);
    float hg = 1.0f - in.uv.y, rad = max(0.10f, 1.0f - hg),
          side = dot(r.xz * (in.uv.x * 2.0f - 1.0f) + in.d.xz * dp, normalize(L.xz)) / rad,
          vis = 0.30f + 0.70f * ss(-0.65f, 0.35f, side);
    if (t < 260.0f)
        vis *= sunFast(P + L * 0.40f, F, SM);
    float3 amb = skyFill(snowAmb(N, 0.42f + 0.25f * hg), F);
    float3 col = sunShade(S, rd, L) * vis * mix(1.0f, b.z, 0.55f) * sunLeft(F) +
                 S.alb * amb * mix(float3(1.0f), float3(0.86f, 0.93f, 1.0f), S.snow) * (b.z * 0.95f);
    col += F.fx.z * (S.alb * amb * 0.7f + float3(0.016f, 0.024f, 0.040f) * (0.4f + 0.6f * b.z));
    return CoverO{float4(air(col, F.camP.xyz, rd, t, F, Fb), 1.0f), mask};
}
struct ShaO {
    float4 pos [[position]];
    float2 uv;
    uint mat [[flat]];
};
static float4 shPos(float3 P, constant FrameU& F, constant F4& T) {
    return float4((dot(P, F.shA.xyz) - T.x) / F.shP.y * 2.0f, (dot(P, F.shB.xyz) - T.y) / F.shP.y * 2.0f,
                  0.5f - (dot(P, F.sun.xyz) - T.z) / F.shP.z, 1.0f);
}
vertex ShaO treeShV(uint vid [[vertex_id]], uint iid [[instance_id]], constant FrameU& F [[buffer(0)]],
                    const device Vtx* V [[buffer(1)]], const device TInst* I [[buffer(2)]],
                    constant F4& T [[buffer(3)]]) {
    Vtx v = V[vid];
    TInst t = I[iid];
    ShaO o;
    o.pos = shPos(toppled(v.m.x, t.m.w, orient(float3(v.p) * t.p.w, t.r) + t.p.xyz, F, 0.0f), F, T);
    o.uv = float2(v.uv) / 65535.0f;
    o.mat = v.m.x;
    if (uint(v.m.x) == uint(M_AD) && uint(v.m.y) >= 64u && uint(v.m.y) < 80u)
        o.pos = float4(2.0f, 2.0f, 2.0f, 1.0f); // a cut-out board would throw a square shadow: its posts throw the only one
    return o;
}
fragment void treeShF(ShaO in [[stage_in]], texture2d<float> BG [[texture(0)]]) {
    float a = BG.sample(sRep, in.uv).w;
    if (in.mat == uint(M_FAN) && a < 0.42f)
        discard_fragment();
}
vertex ShaO terShV(uint vid [[vertex_id]], constant FrameU& F [[buffer(0)]], constant Geo& G [[buffer(1)]],
                   constant F4& T [[buffer(3)]], texture2d<float> C [[texture(0)]], texture2d<float> W [[texture(1)]]) {
    uint q = vid / 6u, c = vid % 6u, nx = G.rnx > 0 ? 510u : 310u; // a surveyed line swings wider
    float2 o = float2(float(q % nx), float(q / nx)) +
               float2(c == 1u || c == 2u || c == 4u ? 1.0f : 0.0f, c == 2u || c == 4u || c == 5u ? 1.0f : 0.0f);
    float2 p = float2(-0.5f * float(nx), T.w - 170.0f) + o;
    if (T.w < -9000.0f) // laid round the middle of its own tile, wherever on the mountain that is
        p = floor((F.shA.xyz * T.x + F.shB.xyz * T.y + F.sun.xyz * T.z).xz) + o - float2(0.5f * float(nx), 170.0f);
    ShaO r;
    r.pos = shPos(float3(p.x, groundTex(p, G, C, W) - 0.06f, p.y), F, T);
    r.uv = float2(0.0f);
    r.mat = 0u;
    return r;
}

// ================================================================ the rider, as a distance field
static inline float smin(float a, float b, float k) {
    float h = max(k - fabs(a - b), 0.0f) / max(k, 1e-4f);
    return min(a, b) - h * h * k * 0.25f;
}
static float cloth(texture3d<float> NT, float3 q, float L,
                   uint sd) { // slow billow, slanted folds bunching at the joints, pinched creases
    float2 dr = q.xz / max(length(q.xz), 1e-4f);
    float t = clamp(q.y / L, 0.0f, 1.0f),
          jw = 0.42f + 0.58f * (1.0f - ss(0.0f, 0.42f, t) * (1.0f - ss(0.58f, 1.0f, t))),
          bl = vn3(NT, float3(dr * 1.1f, q.y * 6.0f), sd), wv = vn3(NT, float3(dr * 1.7f, q.y * 10.0f), sd + 1u);
    float f = 0.5f + 0.5f * sin(q.y * 45.0f + 5.4f * wv + 2.4f * bl + 2.6f * dr.x - 1.3f * dr.y),
          pat = ss(-0.45f, 0.35f, vn3(NT, float3(dr * 1.5f + 3.0f, q.y * 9.0f), sd + 2u)),
          cr = 1.0f - fabs(vn3(NT, float3(dr * 2.0f + 0.5f * wv, q.y * 12.0f - 2.6f * dr.x), sd + 3u));
    return 0.80f * bl + jw * (0.95f * pat * (f * f - 0.38f) + 0.75f * (cr * cr * cr - 0.45f));
}
static inline float hemY(texture3d<float> NT, float3 q, float amp, uint sd) {
    float2 dr = q.xz / max(length(q.xz), 1e-4f);
    return amp * (1.5f * vn3(NT, float3(dr * 1.5f, 1.7f), sd + 9u) + 0.6f * vn3(NT, float3(dr * 4.0f, 5.1f), sd + 10u));
}
static float primD(float3 p, DEV const Prim& b, thread float3& q, texture3d<float> NT, bool fine) {
    float3 d = p - b.o.xyz;
    q = float3(dot(d, b.X.xyz), dot(d, b.Y.xyz), dot(d, b.Z.xyz));
    int ty = int(b.m.x + 0.5f);
    float r;
    if (ty == 0) {
        float sx = b.X.w, sz = b.Z.w, L = b.o.w, r1 = b.Y.w, r2 = b.e.y;
        float2 c = float2(length(float2(q.x / sx, q.z / sz)), q.y);
        float bb = clamp((r1 - r2) / L, -0.98f, 0.98f), a = sqrt(1.0f - bb * bb), k = dot(c, float2(-bb, a));
        if (k < 0.0f)
            r = length(c) - r1;
        else if (k > a * L)
            r = length(c - float2(0.0f, L)) - r2;
        else
            r = dot(c, float2(a, bb)) - r1;
        r *= min(1.0f, min(sx, sz));
        if (fine && b.m.w > 0.0f && r < 0.06f) {
            r -= b.m.w * cloth(NT, q, L, uint(b.e.z)) * (1.0f - sat(r / 0.06f));
            r *= 0.70f;
        }
    } else if (ty == 4) {
        float sx = b.X.w, sz = b.Z.w, L = b.o.w,
              side = (length(float2(q.x / sx, q.z / sz)) - mix(b.Y.w, b.e.y, clamp(q.y / L, 0.0f, 1.0f))) *
                     min(1.0f, min(sx, sz)),
              hem = 0.0f;
        uint sd = uint(b.e.z);
        if (fine && side < 0.06f) {
            float fl = vn3(NT, float3(q.xz / max(length(q.xz), 1e-4f) * 3.0f, q.y * 3.0f), sd + 5u) *
                       (1.0f - 0.7f * clamp(q.y / L, 0.0f, 1.0f));
            side -= b.m.w * (cloth(NT, q, L, sd) + 0.7f * fl) * (1.0f - sat(side / 0.06f));
            hem = hemY(NT, q, b.m.w, sd);
        }
        float2 e = float2(side, max(hem - q.y, q.y - L));
        r = (min(max(e.x, e.y), 0.0f) + length(max(e, 0.0f)) - 0.003f) * 0.70f;
    } else if (ty == 1) {
        float3 a = abs(q) - float3(b.X.w, b.o.w, b.Z.w) + b.Y.w;
        r = length(max(a, 0.0f)) + min(max(a.x, max(a.y, a.z)), 0.0f) - b.Y.w;
        if (fine && b.m.w > 0.0f && r < 0.04f)
            r -= b.m.w *
                 (vn3(NT, q * float3(10.0f, 8.0f, 10.0f), uint(b.e.z)) +
                  0.45f * vn3(NT, q * float3(17.0f, 34.0f, 17.0f), uint(b.e.z) + 1u)) *
                 (1.0f - sat(r / 0.04f));
    } else if (ty == 2) { // snowboard: sidecut, rocker, rising tips
        float L = b.o.w, hw = b.X.w, ay = fabs(q.y), k = max(0.0f, ay - (L - 0.27f)),
              zz = q.z - 1.55f * k * k + 0.012f * (1.0f - (q.y * q.y) / (L * L)),
              hw2 = hw - 0.013f * (1.0f - ss(0.0f, L * 0.75f, ay));
        float2 a = float2(fabs(q.x), ay * 0.96f) - float2(hw2 - hw * 0.98f, L * 0.96f - hw * 0.98f);
        float o = length(max(a, 0.0f)) + min(max(a.x, a.y), 0.0f) - hw * 0.98f;
        float2 ww = float2(o, fabs(zz) - 0.0035f);
        r = (min(max(ww.x, ww.y), 0.0f) + length(max(ww, 0.0f)) - 0.002f) * 0.80f;
        q.z = zz;
    } else {
        float3 rad = float3(b.X.w, b.o.w, b.Z.w);
        float l = length(q / rad);
        r = (l - 1.0f) * min(rad.x, min(rad.y, rad.z));
        if (r < 0.05f) {
            uint sd = uint(b.e.z);
            if (fine)
                r += b.m.w * (1.0f - ss(0.90f, 1.40f, l)) *
                     (0.80f * vn3(NT, q * 24.0f, sd) + 0.80f * vn3(NT, q * 58.0f, sd + 1u) + 0.2f);
            r *= 0.42f;
        }
    }
    return r;
}
static inline float3 primC(DEV const Prim& b) {
    return b.o.xyz + ((b.m.x < 0.5f || b.m.x > 3.5f) ? b.Y.xyz * (0.5f * b.o.w) : float3(0.0f));
}
static int gather(float3 o, float3 d, DEV const Prim* P, DEV const RiderTile* tiles, uint2 pixel, uint width,
                  thread uchar* ls, float pad) {
    uint2 tile = pixel / RIDER_TILE;
    uint index = tile.y * ((width + RIDER_TILE - 1) / RIDER_TILE) + tile.x;
    int m = 0;
    // Ascending index order matters for the smooth distance-field unions.
    for (uint word = 0; word < RIDER_WORDS; word++) {
        uint bits = tiles[index].bits[word];
        while (bits) {
            uint i = word * 32 + ctz(bits);
            bits &= bits - 1;
            float3 v = primC(P[i]) - o;
            v -= d * max(dot(v, d), 0.0f);
            float R = P[i].e.w + P[i].m.z + pad;
            if (dot(v, v) < R * R)
                ls[m++] = uchar(i);
        }
    }
    return m;
}
static float riderD(float3 p, DEV const Prim* P, thread const uchar* ls, int n, thread int& id, texture3d<float> NT,
                    bool fine) {
    float best = 1e4f, cur = 1e4f, cm = 1e4f;
    int cid = 0, grp = -1;
    id = 0;
    for (int j = 0; j < n; j++) {
        int i = int(ls[j]);
        DEV const Prim& b = P[i];
        int gr = int(b.e.x + 0.5f);
        if (gr != grp) {
            if (cur < best) {
                best = cur;
                id = cid;
            }
            cur = 1e4f;
            cm = 1e4f;
            grp = gr;
        }
        float bound = length(p - primC(b)) - b.e.w;
        if (bound > min(best, cur) + b.m.z + 0.02f)
            continue;
        float3 q;
        float d = primD(p, b, q, NT, fine && bound < 0.10f);
        if (d < cm) {
            cm = d;
            cid = i;
        }
        cur = smin(cur, d, b.m.z);
    }
    if (cur < best) {
        best = cur;
        id = cid;
    }
    return best;
}
kernel void riderShadow(uint2 id [[thread_position_in_grid]], uint2 sz [[threads_per_grid]],
                        constant FrameU& F [[buffer(0)]], DEV const Prim* P [[buffer(1)]],
                        DEV const RiderTile* tiles [[buffer(2)]], texture2d<float, access::write> O [[texture(0)]],
                        texture3d<float> NT [[texture(1)]]) {
    float2 u = ((float2(id) + 0.5f) / float2(sz) * 2.0f - 1.0f) * F.rsO.w;
    float3 L = F.sun.xyz, o = F.rsO.xyz + F.rsR.xyz * u.x + F.rsU.xyz * u.y + L * 2.4f, d = -L;
    float hit = -1e5f, t0 = 0.0f, t1 = 4.8f;
    if (F.nPrim > 0 && boxHit(o, 1.0f / d, F.bb0.xyz, F.bb1.xyz, t0, t1)) {
        uchar ls[96];
        int m = gather(o, d, P, tiles, id, sz.x, ls, 0.02f), pid;
        if (m > 0) {
            float t = t0;
            for (int i = 0; i < 44 && t < t1; i++) {
                float r = riderD(o + d * t, P, ls, m, pid, NT, false);
                if (r < 0.004f) {
                    hit = 2.4f - t;
                    break;
                }
                t += r * 0.95f + 0.0008f;
            }
        }
    }
    O.write(float4(hit), id);
}
struct RidO {
    float4 pos [[position]];
    float2 n;
};
vertex RidO riderV(uint vid [[vertex_id]], constant F4& R [[buffer(1)]]) {
    RidO o;
    o.n = float2(vid & 1u ? R.z : R.x, vid & 2u ? R.w : R.y);
    o.pos = float4(o.n, 0.5f, 1.0f);
    return o;
}
// ================================================================ what is worn (Wardrobe.h packs it into FrameU wear)
// Parts of a garment, the same numbers as Wardrobe.h's
#define PT_CHEST 1
#define PT_TAIL 2
#define PT_SHOULDERS 3
#define PT_ARM 4
#define PT_ARM2 5
#define PT_FORE 6
#define PT_FORE2 7
#define PT_CUFF 8
#define PT_HOOD 9
#define PT_THIGH 10
#define PT_KNEE 11
#define PT_SHIN 12
#define PT_SEAT 13
#define PT_POCKET 14
#define PT_FACE 15
#define PT_PACK 16
#define PT_PACK_TOP 17
#define PT_PACK_FRONT 18
#define PT_BULGE 19
struct Garb {
    int top, pat, legs, legPat, head, glove, bag, boot, sponsor, sticker, graphic;
};
static inline Garb wearOf(constant FrameU& F) {
    uint a = uint(F.wear[0].w), b = uint(F.wear[1].w);
    Garb w;
    w.top = int(a & 7u), w.pat = int((a >> 3) & 7u), w.legs = int((a >> 6) & 3u), w.legPat = int((a >> 8) & 7u), w.head = int((a >> 11) & 7u);
    w.glove = int((a >> 14) & 3u), w.bag = int((a >> 16) & 7u), w.boot = int((a >> 19) & 3u);
    w.sponsor = int(b & 31u) - 1, w.sticker = int((b >> 5) & 31u) - 1, w.graphic = int((b >> 10) & 3u);
    return w;
}
static inline float3 wearCol(float packed) { // 0xRRGGBB as seen, to paint
    uint c = uint(packed);
    return pow(float3(float((c >> 16) & 255u), float((c >> 8) & 255u), float(c & 255u)) / 255.0f, 2.2f);
}
static inline float lumaOf(float3 c) { return dot(c, float3(0.2126f, 0.7152f, 0.0722f)); }
static inline float3 inkOn(float3 c) { return lumaOf(c) > 0.22f ? float3(0.012f, 0.012f, 0.016f) : float3(0.80f, 0.80f, 0.78f); }
// cloth patterns. arc: metres round the limb, y: metres along it
static float3 weave(int pat, float3 a, float3 b, float3 c, float3 q, float arc, float y, float h, float fp, texture3d<float> NT) {
    if (pat == 0)
        return a;
    if (pat == 1) { // camo
        float n = vn3(NT, q * 13.0f, 140u), m = vn3(NT, q * 19.0f + 3.7f, 141u);
        float3 col = mix(a, b, ss(0.10f, 0.14f, n));
        col = mix(col, c, ss(0.22f, 0.26f, m));
        return mix(mix(a, b, 0.4f), col, ow(0.07f, fp));
    }
    if (pat == 2) { // hoops
        float t = fract(y * 9.0f);
        float3 col = t < 0.55f ? a : t < 0.85f ? b : c;
        return mix(mix(a, b, 0.3f), col, ow(0.05f, fp));
    }
    if (pat == 3) { // plaid
        float u = fract(arc * 11.0f), v = fract(y * 11.0f);
        float3 col = a;
        col = mix(col, b, 0.62f * step(u, 0.40f));
        col = mix(col, b, 0.62f * step(v, 0.40f));
        float thin = max(step(fabs(u - 0.68f), 0.05f), step(fabs(v - 0.68f), 0.05f));
        col = mix(col, c, 0.85f * thin);
        return mix(mix(a, b, 0.45f), col, ow(0.045f, fp));
    }
    if (pat == 4) { // contour lines
        float t = vn3(NT, q * 6.5f, 142u) * 4.5f, line = 1.0f - ss(0.07f, 0.13f, fabs(fract(t) - 0.5f));
        return mix(a, b, line * ow(0.035f, fp) + 0.2f * (1.0f - ow(0.035f, fp)));
    }
    if (pat == 5) // a fade from the hem to the shoulders
        return mix(mix(c, b, ss(0.05f, 0.45f, h)), a, ss(0.42f, 0.85f, h));
    float n = vn3(NT, q * 8.5f, 143u), m = vn3(NT, q * 11.0f + 7.1f, 144u); // big patches
    float3 col = mix(a, b, ss(0.14f, 0.17f, n));
    return mix(col, c, ss(0.34f, 0.37f, m));
}
// a sponsor's mark or name over what is there. uv 0..1 across it, wide: how much of it a pixel covers
static float3 decal(float3 under, texture2d<float> AD, int code, float2 uv, float wide) {
    if (any(uv < 0.0f) || any(uv > 1.0f))
        return under;
    float4 t = adLevel(AD, code, uv, wide);
    return mix(under, t.xyz, t.w);
}
static float3 decalInk(float3 under, float3 ink, texture2d<float> AD, int code, float2 uv, float wide) { // stitched in one colour
    if (any(uv < 0.0f) || any(uv > 1.0f))
        return under;
    return mix(under, ink, sat(adLevel(AD, code, uv, wide).w * 1.25f));
}
static float3 badge(float3 under, texture2d<float> AD, int sp, float2 uv, float wide) { // a sewn patch: pale ground, a rim, the mark
    float2 d = fabs(uv - 0.5f) - 0.36f;
    float r = length(max(d, 0.0f)) + min(max(d.x, d.y), 0.0f) - 0.14f;
    if (r > 0.0f)
        return under;
    float3 ground = r > -0.05f ? float3(0.03f) : float3(0.82f, 0.80f, 0.74f);
    return decal(ground, AD, 16 + sp, uv, wide);
}
static inline float line1(float d, float half_, float fp) { return 1.0f - ss(half_, half_ + 0.002f + fp * 0.6f, fabs(d)); }

static float3 topCloth(Garb w, int part, float3 q, float an, float tq, float hand, float fp, texture3d<float> NT, texture2d<float> AD, float3 main_, constant FrameU& F) {
    float3 b = wearCol(F.wear[0].x), c = wearCol(F.wear[0].y);
    float radius = part == PT_CHEST ? 0.16f : part == PT_TAIL ? 0.19f : 0.075f, arc = an * radius;
    float h = part == PT_TAIL ? tq * 0.4f : part == PT_CHEST ? 0.4f + q.y * 1.9f : part == PT_ARM || part == PT_ARM2 ? 0.95f - tq * 0.45f : part == PT_FORE || part == PT_FORE2 ? 0.5f - tq * 0.35f : part == PT_CUFF ? 0.1f : 0.95f;
    bool torso = part == PT_CHEST || part == PT_TAIL, arm = part >= PT_ARM && part <= PT_FORE2;
    float3 col = main_;
    if (w.pat != 0 && !(w.top == 5 && part == PT_HOOD)) // the flannel is worn over a hoodie, whose hood is plain
        col = weave(w.pat, main_, b, c, q, arc, q.y, h, fp, NT);
    float near_ = ow(0.012f, fp);
    float front = step(0.05f, q.z);
    if (w.top == 0) { // shell: taped zips and a yoke seam
        if (part == PT_CHEST) {
            col = mix(col, b, line1(q.y - 0.175f - 0.25f * fabs(q.x), 0.006f, fp) * 0.8f);
            col = mix(col, c, front * line1(fabs(q.x) - 0.082f, 0.004f, fp) * step(0.06f, q.y) * step(q.y, 0.15f));
        }
        if (part == PT_TAIL)
            col = mix(col, c, front * line1(fabs(q.x) - 0.075f - (q.y - 0.10f) * 0.5f, 0.004f, fp) * step(0.07f, q.y) * step(q.y, 0.17f));
    } else if (w.top == 1) { // anorak: a half zip and a big pocket across the front
        if (torso) {
            float py = part == PT_TAIL ? q.y - 0.14f : q.y + 0.075f; // one pocket, over the join of the two
            float pocket = front * step(fabs(q.x), 0.115f - max(py, 0.0f) * 0.45f) * step(-0.075f, py) * step(py, 0.075f);
            col = mix(col, w.pat == 0 ? b : b * 0.9f, pocket);
            col *= 1.0f - 0.45f * front * line1(py - 0.043f, 0.004f, fp) * step(fabs(q.x), 0.10f);
            col = mix(col, c, front * line1(py - 0.030f, 0.008f, fp) * step(fabs(q.x), 0.016f));
        }
        if (part == PT_CHEST)
            col = mix(col, c, front * line1(q.x, 0.005f, fp) * step(0.085f, q.y));
        if (part == PT_TAIL)
            col = mix(col, b, 0.55f * (1.0f - ss(0.025f, 0.055f, q.y)));
    } else if (w.top == 2) { // colour blocks: a yoke and shoulders of one, hem and cuffs of another
        if (part == PT_SHOULDERS || part == PT_HOOD || part == PT_ARM || part == PT_ARM2)
            col = b;
        if (part == PT_ARM || part == PT_ARM2)
            col = mix(col, c, step(0.205f, q.y));
        if (part == PT_CHEST) {
            float seam = 0.150f - 0.16f * fabs(q.x);
            col = mix(col, b, step(seam, q.y));
            col = mix(col, c, line1(q.y - seam, 0.008f, fp));
        }
        if (part == PT_TAIL)
            col = mix(col, b, step(q.y, 0.085f));
    } else if (w.top == 3) { // puffer: stitched channels, a yoke in the second colour
        float t = fract((part == PT_SHOULDERS ? q.x : q.y) * 15.0f + 0.25f), seam = line1((t - 0.5f) / 15.0f, 0.0035f, fp);
        if (part == PT_SHOULDERS || part == PT_HOOD || (part == PT_CHEST && q.y > 0.168f))
            col = b;
        col *= 1.0f - 0.55f * seam * ow(0.05f, fp);
        col *= 1.0f + 0.16f * cos((t - 0.5f) * 6.283f) * -1.0f * ow(0.05f, fp);
    } else if (w.top == 4) { // long hoodie: a kangaroo pocket, drawstrings, ribbed hem and cuffs
        if (part == PT_TAIL) {
            float pocket = front * step(fabs(q.x), 0.125f - (q.y - 0.09f) * 0.5f) * step(0.075f, q.y) * step(q.y, 0.19f);
            col *= 1.0f - 0.22f * pocket;
            col = mix(col, c, front * line1(fabs(q.x) - 0.125f + (q.y - 0.09f) * 0.5f, 0.003f, fp) * step(0.085f, q.y) * step(q.y, 0.185f));
            col = mix(col, b * (0.8f + 0.2f * step(0.5f, fract(an * 11.0f))), step(q.y, 0.045f));
        }
        if (part == PT_CHEST)
            col = mix(col, c, front * line1(fabs(q.x) - 0.026f, 0.004f, fp) * step(0.075f, q.y) * step(q.y, 0.235f));
    } else { // flannel, buttoned down the front
        if (torso) {
            col = mix(col, col * 0.6f, front * line1(q.x, 0.012f, fp));
            col = mix(col, float3(0.62f, 0.58f, 0.48f), front * (1.0f - ss(0.006f, 0.006f + fp, length(float2(q.x, (fract(q.y * 14.0f) - 0.5f) / 14.0f)))));
        }
        if (part == PT_HOOD)
            col = b;
    }
    if (torso && (w.top == 0 || w.top == 2 || w.top == 3)) // a full zip
        col = mix(col, mix(c, float3(0.012f), 0.45f), front * line1(q.x, 0.0055f, fp));
    if (part == PT_CUFF) {
        col = w.top == 4 || w.top == 5 ? b * (0.8f + 0.2f * step(0.5f, fract(an * 9.0f))) : mix(col, c, 0.6f);
        if (w.top != 4 && w.top != 5 && fabs(an) > 1.1f && fabs(an) < 2.0f && q.y > 0.03f && q.y < 0.075f)
            col = float3(0.018f); // the tab
    }
    if (w.sponsor >= 0) {
        int sp = w.sponsor, lay = sp % 3; // no two firms lay it out quite alike
        float3 ink = inkOn(col);
        if (part == PT_CHEST && front > 0.0f) {
            if (lay == 0) // across the chest
                col = decalInk(col, ink, AD, 32 + sp, float2(0.5f - hand * q.x / 0.23f, 0.5f - (q.y - 0.135f) / 0.0575f), fp / 0.23f);
            else if (lay == 1) { // small, over the heart
                col = decalInk(col, ink, AD, 32 + sp, float2(0.5f - (hand * q.x + 0.068f) / 0.11f, 0.5f - (q.y - 0.150f) / 0.0275f), fp / 0.11f);
                col = decal(col, AD, 16 + sp, float2(0.5f - (hand * q.x + 0.068f) / 0.042f, 0.5f - (q.y - 0.188f) / 0.042f), fp / 0.042f);
            } else
                col = badge(col, AD, sp, float2(0.5f - hand * q.x / 0.095f, 0.5f - (q.y - 0.135f) / 0.095f), fp / 0.095f);
        }
        if (part == PT_CHEST && q.z < -0.05f) { // big across the back, seen when there is no pack over it
            col = decal(col, AD, 16 + sp, float2(0.5f + hand * q.x / 0.13f, 0.5f - (q.y - 0.135f) / 0.13f), fp / 0.13f);
            col = decalInk(col, ink, AD, 32 + sp, float2(0.5f + hand * q.x / 0.24f, 0.5f - (q.y - 0.042f) / 0.06f), fp / 0.24f);
        }
        if (arm) {
            float out_ = part == PT_ARM || part == PT_FORE ? 1.0f : -1.0f; // which side of the sleeve faces out
            if (part == PT_ARM && q.x * out_ > 0.035f)
                col = badge(col, AD, sp, float2(0.5f - out_ * hand * q.z / 0.085f, 0.5f + (q.y - 0.135f) / 0.085f), fp / 0.085f);
            if (part == PT_ARM2 && q.x * out_ > 0.03f) // the name run down the other sleeve
                col = decalInk(col, inkOn(col), AD, 32 + sp, float2((q.y - 0.012f) / 0.215f, 0.5f + out_ * hand * q.z / 0.054f), fp / 0.215f);
        }
    }
    // a bib goes over the top: its front, and the braces
    if (w.legs == 1 && (torso || part == PT_SHOULDERS)) {
        float3 bib = F.suit[1].xyz;
        float brace = 0.0f, flap = 0.0f;
        if (part == PT_CHEST) {
            brace = line1(fabs(q.x) - 0.082f, 0.017f, fp);
            flap = front * step(fabs(q.x), 0.105f) * step(q.y, 0.085f);
        } else if (part == PT_SHOULDERS)
            brace = line1(fabs(q.y - 0.165f) - 0.082f, 0.017f, fp);
        else
            flap = step(0.13f - 0.05f * front, q.y) * step(fabs(q.x), 0.135f);
        col = mix(col, bib, max(brace, flap));
        if (flap > 0.0f && part == PT_CHEST) {
            col = mix(col, b, line1(q.y - 0.080f, 0.004f, fp));
            col = mix(col, bib * 0.55f, line1(max(fabs(q.x) - 0.055f, fabs(q.y - 0.035f) - 0.025f), 0.003f, fp));
        }
        if (part == PT_CHEST && front > 0.0f && brace > 0.5f)
            col = mix(col, float3(0.30f, 0.31f, 0.33f), step(fabs(q.y - 0.092f), 0.014f)); // buckles
    }
    return col;
}
static float3 legCloth(Garb w, int part, float3 q, float an, float tq, float hand, float fp, texture3d<float> NT, texture2d<float> AD, float3 main_, constant FrameU& F) {
    float3 b = wearCol(F.wear[0].z), col = main_;
    if (w.legPat != 0)
        col = weave(w.legPat, main_, b, mix(b, float3(0.02f), 0.5f), q, an * 0.09f, q.y, tq, fp, NT);
    if (part == PT_POCKET) { // q.y along the thigh, q.z out
        col = col * 0.68f;
        col = mix(col, b, line1(q.y + 0.040f, 0.011f, fp));
        col *= 1.0f - 0.4f * line1(q.y + 0.026f, 0.004f, fp);
        return col;
    }
    // one line round the leg, a little above the knee: each shape that meets there has its own idea of where that is
    if (w.legs == 3 && (part == PT_KNEE || part == PT_SHIN || (part == PT_BULGE && tq > 0.2f) || (part == PT_THIGH && tq > 0.76f)))
        col = b;
    if (w.legs == 2 && (part == PT_THIGH || part == PT_KNEE || part == PT_BULGE))
        col = mix(col, b, line1(fabs(an) - 1.57f, 0.07f, fp)); // a racing stripe down the side
    else
        col *= 1.0f - 0.25f * line1((fabs(an) - 1.57f) * 0.09f, 0.0025f, fp);
    if (part == PT_SEAT)
        col = mix(col, float3(0.020f), line1(q.y - 0.045f, 0.012f, fp) * 0.7f);
    if (w.sponsor >= 0 && part == PT_THIGH && q.z > 0.04f && w.legs != 2)
        col = decalInk(col, inkOn(col), AD, 32 + w.sponsor, float2(0.5f + hand * q.x / 0.11f, 0.5f + (q.y - 0.14f) / 0.0275f), fp / 0.11f);
    return col;
}
// the other faces a board can have: contour lines, splatter, geometry, each in the board's own pair of colours
static float3 boardAlt(int g, int d, float x, float y, bool base, float fp, texture3d<float> NT) {
    float3 a, b;
    if (d == 0) a = float3(0.80f, 0.42f, 0.03f), b = float3(0.015f, 0.018f, 0.03f);
    else if (d == 1) a = float3(0.010f, 0.030f, 0.17f), b = float3(0.70f, 0.72f, 0.76f);
    else if (d == 2) a = float3(0.85f, 0.30f, 0.42f), b = float3(0.86f, 0.72f, 0.55f);
    else if (d == 3) a = float3(0.012f, 0.17f, 0.22f), b = float3(0.55f, 0.82f, 0.80f);
    else if (d == 4) a = float3(0.012f, 0.012f, 0.016f), b = float3(0.82f, 0.52f, 0.010f);
    else if (d == 5) a = float3(0.055f, 0.070f, 0.030f), b = float3(0.78f, 0.70f, 0.50f);
    else if (d == 6) a = float3(0.24f, 0.60f, 0.030f), b = float3(0.012f, 0.016f, 0.012f);
    else a = float3(0.85f, 0.62f, 0.008f), b = float3(0.30f, 0.012f, 0.012f);
    if (base) {
        float3 t = a;
        a = b, b = t;
    }
    float2 m = float2(x * 0.15f, y * 0.785f); // metres
    if (g == 1) {
        float t = vn3(NT, float3(m * 6.0f, 0.5f), 150u + uint(d)) * 6.0f, line_ = 1.0f - ss(0.08f, 0.16f + fp * 20.0f, fabs(fract(t) - 0.5f));
        return mix(a, b, line_);
    }
    if (g == 2) { // thrown paint: round spots of three sizes, their edges broken up
        float3 c = a, third = mix(b, float3(0.02f, 0.30f, 0.50f), 0.7f);
        float ragged = 0.11f * vn3(NT, float3(m * 70.0f, 0.5f), 151u);
        for (int k = 0; k < 3; k++) {
            float scale = k == 0 ? 8.0f : k == 1 ? 13.0f : 29.0f;
            float2 p = m * scale + float2(0.37f, 0.61f) * float(k), i = floor(p), f = p - i;
            uint h = hashu(uint(int(i.x) + 512) * 977u + uint(int(i.y) + 512) * 31u + uint(d * 8 + k));
            float2 at = 0.34f + 0.32f * float2(float(h & 255u), float((h >> 8) & 255u)) / 255.0f;
            float r = 0.12f + 0.22f * float((h >> 16) & 255u) / 255.0f, near_ = length(f - at) + ragged;
            c = mix(c, k == 0 ? b : k == 1 ? third : float3(0.80f, 0.80f, 0.78f), 1.0f - ss(r - 0.02f, r + 0.02f + fp * scale, near_));
        }
        return c;
    }
    float2 cell = float2(m.x * 9.0f, m.y * 9.0f), i = floor(cell), f = fract(cell);
    bool upper = (int(i.x + i.y + 40.0f) & 1) == 0 ? f.x + f.y > 1.0f : f.x > f.y;
    uint h = hashu(uint(int(i.x) + 64) * 977u + uint(int(i.y) + 64) * 31u + (upper ? 7u : 0u) + uint(d));
    uint k = h % 5u;
    return k < 2u ? a : k < 4u ? b : mix(a, float3(0.80f, 0.79f, 0.74f), 0.85f);
}
// one sticker: at `at` metres from the board's middle, seen from its own side, turned by `turn`, size across and up
static float3 sticker(float3 under, texture2d<float> AD, int code, float2 v, float2 at, float turn, float2 size, bool disc, float fp) {
    float2 d = v - at;
    float c = cos(turn), s = sin(turn);
    float2 r = float2(c * d.x + s * d.y, c * d.y - s * d.x), uv = float2(0.5f + r.x / size.x, 0.5f - r.y / size.y);
    if (disc) {
        float o = length(r) - size.x * 0.56f;
        if (o < 0.0f)
            under = o > -0.004f ? float3(0.03f) : float3(0.84f, 0.83f, 0.80f);
    }
    return decal(under, AD, code, uv, fp / size.x);
}
static float3 boardStickers(float3 col, texture2d<float> AD, int sp, float2 v, bool base, float fp) {
    if (fabs(v.x) > 0.16f)
        return col;
    int sp2 = (sp + 5) % 16, sp3 = (sp + 11) % 16;
    if (base) { // one big one along it, and a friend
        col = sticker(col, AD, 64 + sp, v, float2(0.0f, 0.20f), 1.45f, float2(0.50f, 0.125f), false, fp);
        col = sticker(col, AD, 80 + sp2, v, float2(0.025f, -0.40f), -0.30f, float2(0.125f, 0.125f), false, fp);
        col = sticker(col, AD, 16 + sp3, v, float2(-0.04f, 0.58f), 0.45f, float2(0.085f, 0.085f), true, fp);
    } else {
        col = sticker(col, AD, 80 + sp, v, float2(-0.015f, 0.555f), 0.22f, float2(0.135f, 0.135f), false, fp);
        col = sticker(col, AD, 16 + sp2, v, float2(0.045f, 0.425f), -0.40f, float2(0.070f, 0.070f), true, fp);
        col = sticker(col, AD, 64 + sp3, v, float2(0.012f, 0.010f), 1.75f, float2(0.25f, 0.0625f), false, fp);
        col = sticker(col, AD, 64 + sp, v, float2(0.0f, -0.545f), -0.20f, float2(0.245f, 0.061f), false, fp);
        col = sticker(col, AD, 16 + sp3, v, float2(-0.05f, -0.43f), 0.55f, float2(0.062f, 0.062f), true, fp);
    }
    return col;
}
static Surf surfRider(float3 P, int pid, float fp, DEV const Prim* prims, int n, thread const uchar* ls, int m0,
                      texture3d<float> NT, texture2d<float> AD, constant FrameU& F) {
    float e = clamp(fp * 0.6f, 0.0022f, 0.02f);
    float2 k = float2(1.0f, -1.0f);
    int id;
    float3 N = normalize(k.xyy * riderD(P + k.xyy * e, prims, ls, m0, id, NT, true) +
                         k.yyx * riderD(P + k.yyx * e, prims, ls, m0, id, NT, true) +
                         k.yxy * riderD(P + k.yxy * e, prims, ls, m0, id, NT, true) +
                         k.xxx * riderD(P + k.xxx * e, prims, ls, m0, id, NT, true) + 1e-9f);
    Surf S = newSurf(N, SNOWA);
    S.spec = 0.02f;
    S.gloss = 14.0f;
    DEV const Prim& b = prims[pid];
    float3 q;
    primD(P, b, q, NT, false);
    int m = int(b.m.y + 0.5f), part = int((b.m.y - float(m)) * 64.0f + 0.5f);
    bool on = F.wear[3].w > 0.5f; // nothing packed: the kit as it was first made
    Garb w = wearOf(F);
    float hand = dot(cross(b.X.xyz, b.Y.xyz), b.Z.xyz) > 0.0f ? 1.0f : -1.0f; // a goofy rider is a mirror image: keep lettering the right way round
    float L = max(b.o.w, 0.01f), an = atan2(q.x, q.z), dust = vn3(NT, q * 19.0f + b.e.z, 7u), cling = 0.0f;
    uint sd = uint(b.e.z);
    float tq = clamp(q.y / L, 0.0f, 1.0f), mid = ss(0.0f, 0.18f, tq) * (1.0f - ss(0.82f, 1.0f, tq));
    if (m == M_JACKET) {
        bool shell = b.Y.w < 0.10f;
        float hy = b.m.x > 3.5f ? q.y - hemY(NT, q, b.m.w, sd) : q.y;
        float3 col = F.suit[0].w > 0.0f ? F.suit[0].xyz : float3(0.70f, 0.130f, 0.022f);
        if (on)
            col = topCloth(w, part, q, an, tq, hand, fp, NT, AD, col, F);
        S.alb = col *
                (0.90f + 0.12f * vn3(NT, q * 14.0f, 111u) + 0.10f * vn3(NT, q * 3.7f, 109u));
        S.alb *= mix(1.0f, 0.80f + 0.28f * ss(-0.6f, 0.7f, cloth(NT, q, L, sd)), mid);
        if (!shell) {
            float sm = fabs(fabs(an) - 1.55f + 0.05f * vn3(NT, q * 9.0f, 105u)) * 0.13f;
            S.alb *= 1.0f - 0.32f * (1.0f - ss(0.0018f + fp * 0.4f, 0.0045f + fp * 0.7f, sm));
        }
        if (b.m.x > 3.5f) {
            S.alb *= 1.0f - 0.28f * (1.0f - ss(0.0015f, 0.0040f + fp * 0.5f, fabs(hy - 0.022f)));
            if (dot(N, b.Y.xyz) < -0.55f && hy < 0.012f)
                S.alb = float3(0.035f, 0.030f, 0.030f);
        }
        S.N = bump(NT, S.N, q, shell ? 34.0f : 42.0f, (shell ? 0.15f : 0.11f) * ow(0.030f, fp), 112u);
        S.N = bump(NT, S.N, q, 105.0f, 0.08f * ow(0.0095f, fp), 110u);
        S.wrap = 0.16f;
        S.sheen = 0.13f;
        S.spec = shell ? 0.070f : 0.028f;
        S.gloss = shell ? 20.0f : 8.0f;
        if (on && w.top == 3) // nylon catches the light, and each channel stands proud
            S.N = normalize(S.N + b.Y.xyz * (0.38f * sin(fract(q.y * 15.0f + 0.25f) * 6.283f) * ow(0.05f, fp))), S.spec = 0.11f, S.gloss = 26.0f;
        if (on && w.top >= 4)
            S.spec = 0.012f, S.sheen = 0.16f;
        cling = 0.12f;
    } else if (m == M_PANTS) {
        float3 col = F.suit[0].w > 0.0f ? F.suit[1].xyz : float3(0.040f, 0.041f, 0.046f);
        if (on)
            col = legCloth(w, part, q, an, tq, hand, fp, NT, AD, col, F);
        S.alb = col * (0.85f + 0.30f * vn3(NT, q * 11.0f, 113u)) *
                mix(1.0f, 0.72f + 0.46f * ss(-0.6f, 0.7f, cloth(NT, q, L, sd)), mid);
        S.N = bump(NT, S.N, q, 38.0f, 0.12f * ow(0.026f, fp), 109u);
        S.wrap = 0.08f;
        S.spec = 0.040f;
        S.gloss = 10.0f;
        S.sheen = 0.085f;
        cling = b.m.x > 3.5f ? 0.36f : 0.20f;
    } else if (m == M_GLOVE) {
        S.alb = float3(0.035f, 0.034f, 0.036f) * (0.85f + 0.35f * vn3(NT, q * 23.0f, 107u));
        S.spec = 0.065f;
        S.gloss = 18.0f;
        S.sheen = 0.060f;
        cling = 0.24f;
        S.N = bump(NT, S.N, q, 70.0f, 0.12f * ow(0.014f, fp), 115u);
        if (on) {
            float wob = 0.85f + 0.3f * vn3(NT, q * 23.0f, 107u);
            if (part == PT_FACE)
                S.alb = float3(0.015f, 0.015f, 0.018f) * wob;
            else {
                float3 col = wearCol(F.wear[2].z), palm = wearCol(F.wear[2].w);
                if (w.glove == 1 && (b.m.x < 0.5f && b.Y.w < 0.03f || q.z > 0.012f && b.m.x < 3.5f))
                    col = palm; // leather palms and fingers
                if (w.glove == 2 && b.m.x > 3.5f && fabs(q.y - 0.065f) < 0.018f)
                    col = palm;
                if (b.m.x > 3.5f && w.glove != 2 && q.y > 0.085f)
                    col = mix(col, float3(0.02f), 0.6f);
                S.alb = col * wob;
            }
        }
    } else if (m == M_HELMET) {
        if (on && (w.head == 4 || w.head == 5)) { // knitted: ribs up it, a turned band, the firm's tab on one side
            float3 main_ = F.suit[2].xyz, two = wearCol(F.wear[1].z);
            bool bobble = b.e.y < 0.05f;
            float rib = sin(an * 34.0f) * ow(0.022f, fp);
            float3 col = bobble ? mix(main_, two, step(0.1f, vn3(NT, q * 60.0f, 160u)) * 0.5f + 0.5f) : main_;
            if (!bobble && q.y < 0.022f)
                col = w.head == 5 ? two : main_ * 0.72f;
            if (!bobble && w.head == 5 && q.y > 0.040f && q.y < 0.062f)
                col = two;
            col *= 0.88f + 0.12f * rib + 0.20f * vn3(NT, q * 120.0f, 161u) * ow(0.012f, fp);
            if (!bobble && fabs(q.y - 0.018f) < 0.011f && fabs(an) > 0.95f) // the goggle strap over the fold
                col = wearCol(F.wear[1].y);
            if (w.sponsor >= 0 && !bobble && fabs(q.x) > 0.06f)
                col = badge(col, AD, w.sponsor, float2(0.5f + sign(q.x) * hand * q.z / 0.058f, 0.5f - (q.y - 0.040f) / 0.058f), fp / 0.058f);
            S.alb = col;
            S.N = normalize(S.N + (b.X.xyz * cos(an) - b.Z.xyz * sin(an)) * (0.30f * cos(an * 34.0f) * ow(0.022f, fp)));
            S.spec = 0.008f;
            S.gloss = 6.0f;
            S.sheen = 0.20f;
            S.fres = 0.0f;
            S.wrap = 0.2f;
            cling = 0.14f;
        } else {
            S.alb = F.suit[0].w > 0.0f ? F.suit[2].xyz : float3(0.030f, 0.031f, 0.034f);
            S.spec = 0.10f;
            S.gloss = 34.0f;
            S.fres = 0.04f;
            cling = 0.10f;
            if (fabs(q.y - 0.018f) < 0.020f) {
                S.alb = float3(0.055f, 0.055f, 0.060f);
                S.fres = 0.0f;
                S.spec = 0.03f;
            }
            S.alb *= 1.0f - 0.8f * max(1.0f - ss(0.008f, 0.012f, fabs(fabs(q.x) - 0.045f)), 0.0f) *
                                ss(0.075f, 0.085f, q.y) * (1.0f - ss(0.045f, 0.055f, fabs(q.z)));
            if (on) { // q.x across, q.y up, q.z forward; the box is the peak, whose own q.y runs forward
                float3 two = wearCol(F.wear[1].z), col = F.suit[2].xyz;
                bool peak = b.m.x > 0.5f;
                if (peak)
                    col = w.head == 2 || w.head == 1 ? two : col;
                else {
                    if (w.head == 1)
                        col = mix(col, two, ss(0.050f, 0.056f, q.y + 0.10f * q.z));
                    if (w.head == 3 && q.y > 0.03f)
                        col = mix(col, two, max(line1(q.x, 0.015f, fp), line1(fabs(q.x) - 0.034f, 0.005f, fp)));
                    if (w.head == 0 && fabs(q.y - 0.044f) < 0.005f)
                        col = two;
                    if (fabs(q.y - 0.018f) < 0.020f) // the goggle strap round it
                        col = mix(wearCol(F.wear[1].y), float3(0.55f), line1(fabs(q.y - 0.018f) - 0.012f, 0.002f, fp));
                    else if (w.head != 3) // vents
                        col *= 1.0f - 0.8f * (1.0f - ss(0.008f, 0.012f, fabs(fabs(q.x) - 0.045f))) * ss(0.085f, 0.095f, q.y) * (1.0f - ss(0.045f, 0.055f, fabs(q.z)));
                    if (w.sponsor >= 0 && fabs(q.x) > 0.075f)
                        col = badge(col, AD, w.sponsor, float2(0.5f + sign(q.x) * hand * (q.z + 0.012f) / 0.068f, 0.5f - (q.y - 0.068f) / 0.068f), fp / 0.068f);
                }
                S.alb = col;
            }
        }
    } else if (m == M_PACK) {
        S.alb = float3(0.036f, 0.037f, 0.042f) * (0.8f + 0.4f * vn3(NT, q * 17.0f, 116u));
        S.spec = 0.040f;
        S.gloss = 14.0f;
        S.sheen = 0.070f;
        cling = 0.20f;
        S.N = bump(NT, S.N, q, 36.0f, 0.16f * ow(0.028f, fp), 113u);
        float wear = ss(0.10f, 0.55f, vn3(NT, q * 21.0f, 114u) + 0.5f * vn3(NT, q * 75.0f, 111u)) *
                     ss(0.70f, 0.98f, max(fabs(q.x) / b.X.w, fabs(q.y) / L));
        S.alb = mix(S.alb, float3(0.105f, 0.100f, 0.095f), 0.55f * wear);
        S.alb = mix(S.alb, float3(0.056f, 0.056f, 0.060f),
                    0.7f * (1.0f - ss(0.009f, 0.011f + fp * 0.4f, fabs(q.x + 0.004f))));
        S.alb = mix(S.alb, float3(0.13f, 0.13f, 0.135f),
                    0.6f * (1.0f - ss(0.0025f, 0.004f + fp * 0.5f, fabs(q.y - 0.075f - 0.25f * q.x * q.x))));
        if (on) {
            float3 main_ = wearCol(F.wear[3].x), two = wearCol(F.wear[3].y);
            float3 col = part == PT_PACK_FRONT ? two : main_;
            col = mix(col, float3(0.02f), line1(q.x + 0.004f, 0.009f, fp) * 0.6f * step(float(PT_PACK) - 0.5f, float(part)) * step(float(part), float(PT_PACK) + 0.5f));
            if (part == PT_PACK_TOP)
                col = mix(col, two, line1(q.y + 0.028f, 0.008f, fp));
            if (w.sponsor >= 0 && q.z > 0.02f) { // the pack's back faces whoever is following
                if (part == PT_PACK_TOP)
                    col = decalInk(col, inkOn(col), AD, 32 + w.sponsor, float2(0.5f - hand * q.x / 0.205f, 0.5f - (q.y - 0.006f) / 0.052f), fp / 0.205f);
                if (part == PT_PACK_FRONT || part == PT_PACK)
                    col = badge(col, AD, w.sponsor, float2(0.5f - hand * q.x / 0.11f, 0.5f - (q.y - 0.005f) / 0.11f), fp / 0.11f);
            }
            col = mix(col, float3(0.105f, 0.100f, 0.095f), 0.35f * wear);
            S.alb = col * (0.85f + 0.3f * vn3(NT, q * 17.0f, 116u));
        }
    } else if (m == M_STRAP) {
        S.alb = float3(0.046f, 0.046f, 0.050f);
        S.spec = 0.05f;
        S.gloss = 24.0f;
        cling = 0.10f;
    } else if (m == M_BUCKLE) {
        S.alb = float3(0.060f, 0.061f, 0.066f);
        S.spec = 0.30f;
        S.gloss = 60.0f;
        S.fres = 0.045f;
        cling = 0.06f;
    } else if (m == M_BOOT) {
        S.alb = float3(0.050f, 0.050f, 0.056f) * (0.85f + 0.3f * vn3(NT, q * 27.0f, 107u));
        S.spec = 0.06f;
        S.gloss = 24.0f;
        S.sheen = 0.03f;
        cling = 0.60f;
        if (on) {
            cling = 0.34f; // enough snow to look ridden in, not so much that the colours go
            float3 main_ = wearCol(F.wear[2].x), trim = wearCol(F.wear[2].y), col = main_;
            if (b.m.x > 0.5f)
                col = trim; // sole and toe cap
            else if (b.Y.w > b.e.y) { // the foot: q.y towards the toe, q.z up
                if (w.boot != 1 && q.z > 0.030f && fabs(q.x) < 0.024f && fract(q.y * 42.0f) < 0.38f)
                    col = trim;
                if (w.boot == 1) {
                    float r = length(float2(q.x, q.y - 0.085f));
                    col = r < 0.021f ? (r < 0.009f ? float3(0.35f) : trim) : col;
                }
                if (w.boot == 2 && fabs(q.x) > 0.028f && fract((q.y - q.z * 1.4f) * 17.0f) < 0.36f && q.y > 0.04f && q.y < 0.16f)
                    col = trim;
                col = mix(col, trim, line1(q.z + 0.030f, 0.006f, fp));
            } else { // the ankle: q.y up, q.z forward
                if (w.boot != 1 && q.z > 0.040f && fabs(q.x) < 0.028f && fract(q.y * 36.0f + 0.5f * step(0.0f, q.x)) < 0.34f)
                    col = trim;
                if (w.boot == 1 && length(float2(q.x, q.y - 0.11f)) < 0.022f && q.z > 0.03f)
                    col = trim;
                if (w.boot == 2 && fabs(q.x) > 0.04f)
                    col = mix(col, trim, line1(q.y - 0.085f + q.z * 0.6f, 0.008f, fp));
                col = mix(col, main_ * 0.35f, line1(q.y - 0.158f, 0.014f, fp));
            }
            S.alb = col * (0.85f + 0.3f * vn3(NT, q * 27.0f, 107u));
        }
    } else if (m == M_GOLD) {
        int art = int(F.suit[1].w + 0.5f); // the board: 0 the plain one
        if (q.z < 0.0f) { // waxed golden base, brushed and scratched
            S.alb =
                float3(0.66f, 0.39f, 0.085f) * (0.86f + 0.10f * vn3(NT, float3(q.x * 120.0f, q.y * 1.6f, 0.0f), 118u) +
                                                0.14f * vn3(NT, float3(q.x * 9.0f, q.y * 5.0f, 1.0f), 119u));
            S.alb = mix(S.alb, float3(0.40f, 0.29f, 0.13f),
                        0.55f * ss(0.62f, 0.72f,
                                   vn3(NT, float3(q.x * 210.0f + 3.0f * q.y, q.y * 3.1f, 2.0f), 125u) +
                                       0.35f * vn3(NT, float3(q.x * 5.0f, q.y * 4.0f, 3.0f), 126u)));
            S.alb = mix(S.alb, float3(0.36f),
                        ss(b.X.w - 0.012f, b.X.w - 0.007f, fabs(q.x)) * (1.0f - ss(L - 0.30f, L - 0.24f, fabs(q.y))));
            if (F.suit[0].w > 0.0f && !(on && (int(F.wear[3].z) & 1) != 0))
                S.alb = S.alb.y * 2.3f * F.suit[2].xyz + 0.02f;
            if (art > 0)
                S.alb = boardArt(art, q.x / b.X.w, q.y / L, true, fp) * (0.90f + 0.16f * vn3(NT, float3(q.x * 120.0f, q.y * 1.6f, 0.0f), 118u));
            S.spec = 0.20f;
            S.gloss = 46.0f;
            S.fres = 0.045f;
        } else {
            S.alb = art > 0 ? boardArt(art, q.x / b.X.w, q.y / L, false, fp) : float3(0.055f, 0.050f, 0.046f);
            S.fres = 0.04f;
            S.spec = 0.10f;
            S.gloss = 60.0f;
            cling = 0.95f;
        }
        if (on) {
            bool base = q.z < 0.0f;
            float x = q.x / b.X.w, y = q.y / L;
            if (w.graphic > 0)
                S.alb = boardAlt(w.graphic, art, x, y, base, fp, NT) * (base ? 0.92f : 1.0f);
            if (w.sticker >= 0) // seen from its own side, in metres on a board of the usual size
                S.alb = boardStickers(S.alb, AD, w.sticker, float2((base ? 1.0f : -1.0f) * hand * x * 0.150f, y * 0.785f), base, fp * 0.150f / b.X.w);
            if ((int(F.wear[3].z) & 2) != 0) // stood up to be looked at: brushed clean
                cling = min(cling, 0.10f);
            else if (!base)
                cling = 0.72f;
        }
    } else if (m == M_GOGGLE) {
        S.alb = float3(0.02f, 0.015f, 0.01f);
        S.fres = 0.12f;
        S.spec = 1.2f;
        S.gloss = 220.0f;
        if (on) { // a mirrored lens in its frame: q.x across, q.y up
            float3 lens = wearCol(F.wear[1].x);
            float rim = max(fabs(q.x) / b.X.w, fabs(q.y) / b.o.w);
            if (rim > 0.80f) {
                S.alb = wearCol(F.wear[1].y);
                S.fres = 0.02f;
                S.spec = 0.08f;
                S.gloss = 30.0f;
            } else { // sky over snow, in the tint of it
                float t = q.y / b.o.w + 0.35f * q.x / b.X.w;
                S.alb = lens * (0.16f + 0.95f * ss(-0.55f, 0.75f, t)) + 0.16f * line1(t - 0.18f, 0.02f, 0.20f);
                S.fres = 0.07f;
            }
        }
    } else {
        S.snow = 1.0f;
        S.wrap = 0.12f;
        S.spec = 0.0f;
    }
    if (cling > 0.0f) { // blown powder lodged in cloth, thickest on boots and cuffs
        float patchy = 0.5f + 0.5f * dust + 0.35f * S.N.y + (m == M_PANTS || m == M_BOOT ? 0.22f * (1.0f - tq) : 0.0f);
        if (m != M_BOOT && m != M_GOLD && !(m == M_PANTS && b.m.x > 3.5f))
            cling *=
                0.40f * ss(-0.10f, 0.45f, vn3(NT, q * 8.0f + b.e.z, 129u)) * ss(-0.10f, 0.65f, S.N.y + 0.3f * dust);
        float cov = cling * patchy * 1.25f,
              c = ss(0.62f - 0.95f * cov, 0.74f - 0.90f * cov,
                     0.44f * vn3(NT, q * 42.0f, 130u) + 0.36f * vn3(NT, q * 120.0f, 123u));
        c = mix(0.45f * sat(cov) * sat(cov), c, ow(0.016f, fp));
        S.alb = mix(S.alb, SNOWA, 0.80f * c);
        S.snow = c;
        S.spec *= 1.0f - c;
        S.fres *= 1.0f - c;
        S.sheen *= 1.0f - c;
    }
    return S;
}
struct RidF {
    float4 c [[color(0)]];
#ifdef TEMPORAL
    float4 m [[color(1)]]; // motion in pixels, the depth it belongs to, 1
#endif
    float d [[depth(any)]];
};
fragment RidF riderF(RidO in [[stage_in]], DEV const RiderTile* tiles [[buffer(2)]], constant FrameU& F [[buffer(0)]],
                     DEV const Prim* P [[buffer(1)]], texture3d<float> NT [[texture(0)]],
                     depth2d_array<float> SM [[texture(1)]], texture2d<float> RS [[texture(2)]],
                     texture3d<float> Lt [[texture(3)]], texture2d<float> AD [[texture(4)]]
#ifdef TEMPORAL
                     , DEV const Prim* PP [[buffer(3)]]
#endif
) {
    float2 rn = in.n - F.jit.xy;
    float3 o = F.camP.xyz,
           d = normalize(F.camF.xyz + F.camR.xyz * (rn.x * F.camR.w) + F.camU.xyz * (rn.y * F.camU.w)),
           L = F.sun.xyz;
    float t0 = 0.05f, t1 = 900.0f, px = F.camF.w;
    if (F.own.w > 1.5f) { // a ghost is half there: every other pixel, moving on each frame
        uint2 g = uint2(in.pos.xy);
        if (((g.x + g.y * 3u + uint(F.frame) * 3u) % 5u) > 1u)
            discard_fragment();
    }
    if (!boxHit(o, 1.0f / d, F.bb0.xyz, F.bb1.xyz, t0, t1))
        discard_fragment();
    uchar ls[96];
    int m = gather(o, d, P, tiles, uint2(in.pos.xy - F.own.xy), uint(F.own.z), ls, 0.03f), id = 0, bid = 0;
    if (m == 0)
        discard_fragment();
    float t = t0, best = 1e9f, bt = 0.0f;
    bool hit = false;
    for (int i = 0; i < 80 && t < t1; i++) {
        float r = riderD(o + d * t, P, ls, m, id, NT, true), c = r / (t * px);
        if (c < best) {
            best = c;
            bt = t;
            bid = id;
        }
        if (c < 0.12f) {
            hit = true;
            break;
        }
        t += r * 0.90f;
    }
    float cov = 1.0f;
    if (!hit) {
        cov = sat(1.0f - best);
        if (cov < 0.06f)
            discard_fragment();
#ifdef TEMPORAL
        if (cov < 0.5f)
            discard_fragment();
        cov = 1.0f;
#endif
        t = bt;
        id = bid;
    }
    float3 Q = o + d * t;
    float fp = t * px;
    Surf S = surfRider(Q, id, fp, P, F.nPrim, ls, m, NT, AD, F);
    if (F.own.w > 1.5f) {
        S.alb = mix(S.alb, float3(0.45f, 0.75f, 1.0f), 0.75f);
        S.spec = 0.0f;
        S.fres = 0.0f;
    }
    if (dot(S.N, d) > 0.0f)
        S.N = normalize(S.N - d * (1.02f * dot(S.N, d)));
    int k;
    float ao = sat(0.30f + 0.35f * riderD(Q + S.N * 0.045f, P, ls, m, k, NT, false) / 0.045f +
                   0.35f * riderD(Q + S.N * 0.13f, P, ls, m, k, NT, false) / 0.13f),
          vis = 0.0f;
    if (dot(S.N, L) > -S.wrap) {
        vis = sunStatic(Q + L * 0.2f, F, SM, 0.15f);
        if (vis > 0.0f)
            vis *= sunRider(Q + S.N * 0.024f, F, RS, 0.37f, 0.028f) * exp(-0.75f * lightTau(Q, F, Lt));
    }
    float3 c = sunShade(S, d, L) * vis * sunLeft(F), alb = S.alb;
    if (S.fres > 0.0f) {
        float u = sat(1.0f + dot(d, S.N)), f = S.fres + (1.0f - S.fres) * u * u * u * u * u;
        float3 r = reflect(d, S.N);
        c += (r.y > 0.0f ? min(skyBase(r, L), float3(3.0f)) : float3(0.95f, 0.98f, 1.02f) * (0.5f + 0.5f * F.rider.w)) *
             (f * 0.8f * ao);
        alb *= 1.0f - f;
    }
    c += alb * skyFill(snowAmb(S.N, F.rider.w * 0.85f), F) * ao * (1.0f + 0.6f * F.fx.z);
    if (F.fx.z > 0.0f) { // a thin cold rim, so that nobody is ever a silhouette against the dark
        float u = sat(1.0f + dot(d, S.N));
        c += float3(0.42f, 0.56f, 0.90f) * (F.fx.z * u * u * u * ao * 0.9f);
    }
    if (F.slope.z > 0.0f) { // bands of it climbing him and the board, brightest round the edges
        float u = sat(1.0f + dot(d, S.N));
        float3 hue = auroraHue(0.5f + 0.7f * sin((Q.y - F.rider.y) * 4.5f - (F.slope.w > 0.5f ? 0.0f : F.camP.w * 3.5f)));
        c = mix(c, hue * 1.7f, F.slope.z * sat(0.06f + 1.5f * u * u)); // the edges, so the rider and jacket still read
    }
    if (F.night.x > 0.0f) {
        float3 to, e = spotLight(Q, S.N, 0.2f, F, to);
        c = underNight(c, e * alb * (1.7f * ao), F);
    }
    c = weatherFog(c, t, d, F);
    RidF q;
    q.c = float4(min(c, float3(7.0f)), cov);
    q.d = NEARZ / max(NEARZ, t * dot(d, F.camF.xyz));
#ifdef TEMPORAL
    // The same spot on the same limb, one frame ago.
    float3 u = Q - P[id].o.xyz;
    float3 was = PP[id].o.xyz + PP[id].X.xyz * dot(u, P[id].X.xyz) + PP[id].Y.xyz * dot(u, P[id].Y.xyz) +
                 PP[id].Z.xyz * dot(u, P[id].Z.xyz);
    q.m = float4(motion(was - F.pP.xyz, rn, F), q.d, 1.0f);
#endif
    return q;
}

// The glow standing off the player and his board: how near each ray comes to him. A pass of its own, blended over the
// picture once the sky is in, testing depth and writing none, so that it shows on white snow and leaves the motion alone
struct HaloF {
    float4 c [[color(0)]];
    float d [[depth(any)]];
};
fragment HaloF haloF(RidO in [[stage_in]], DEV const RiderTile* tiles [[buffer(2)]], constant FrameU& F [[buffer(0)]],
                     DEV const Prim* P [[buffer(1)]], texture3d<float> NT [[texture(0)]]) {
    float2 rn = in.n - F.jit.xy;
    float3 o = F.camP.xyz, d = normalize(F.camF.xyz + F.camR.xyz * (rn.x * F.camR.w) + F.camU.xyz * (rn.y * F.camU.w));
    float t0 = 0.05f, t1 = 900.0f;
    if (!boxHit(o, 1.0f / d, F.bb0.xyz, F.bb1.xyz, t0, t1))
        discard_fragment();
    uchar ls[96];
    int m = gather(o, d, P, tiles, uint2(in.pos.xy - F.own.xy), uint(F.own.z), ls, HALO), k;
    if (m == 0)
        discard_fragment();
    float t = t0, dm = HALO, at = t0;
    for (int i = 0; i < 30 && t < t1; i++) {
        float r = riderD(o + d * t, P, ls, m, k, NT, false);
        if (r < dm) {
            dm = r;
            at = t;
        }
        if (r < 0.004f)
            discard_fragment(); // on him
        t += max(r * 0.9f, 0.012f);
    }
    float a = 1.0f - sat(dm / HALO);
    if (a * F.slope.z < 0.04f)
        discard_fragment();
    float3 W = o + d * at;
    float3 hue = auroraHue(0.5f + 0.7f * sin((W.y - F.rider.y) * 3.0f - (F.slope.w > 0.5f ? 0.0f : F.camP.w * 2.5f)));
    float cover = F.slope.z * min(0.85f, 1.25f * a * a);
    HaloF g;
    g.c = float4(hue * (1.15f + 1.5f * a * a * a) * cover, cover);
    g.d = NEARZ / max(NEARZ, at * dot(d, F.camF.xyz));
    return g;
}

// ================================================================ finishing
kernel void bloomDown(uint2 id [[thread_position_in_grid]], texture2d<float> A [[texture(0)]],
                      texture2d<float, access::write> O [[texture(1)]]) {
    float2 s = 1.0f / float2(A.get_width(), A.get_height()), c = (float2(id) * 4.0f + 2.0f) * s;
    float3 v = float3(0.0f);
    for (int y = -1; y <= 1; y += 2)
        for (int x = -1; x <= 1; x += 2)
            v += min(A.sample(sLin, c + float2(float(x), float(y)) * s).xyz, 60.0f);
    O.write(float4(v * 0.25f, 1.0f), id);
}
kernel void blurK(uint2 id [[thread_position_in_grid]], constant F4& U [[buffer(0)]], texture2d<float> A [[texture(0)]],
                  texture2d<float, access::write> O [[texture(1)]]) {
    float2 s = 1.0f / float2(A.get_width(), A.get_height()), c = (float2(id) + 0.5f) * s, d = U.xy * s;
    int R = int(ceil(U.z * 2.6f));
    float3 v = float3(0.0f);
    float w = 0.0f;
    for (int i = -R; i <= R; i++) {
        float k = exp(-0.5f * float(i * i) / (U.z * U.z));
        v += A.sample(sLin, c + d * float(i)).xyz * k;
        w += k;
    }
    O.write(float4(v / w, 1.0f), id);
}
#ifdef TEMPORAL
// What the upscaler reads: colour with the powder already in it, and a motion vector for every pixel. Only the rider moves by
// himself. Everything else follows from depth and the two cameras.
kernel void compose(uint2 id [[thread_position_in_grid]], constant FrameU& F [[buffer(0)]],
                    texture2d<float> H [[texture(0)]], texture2d<float> PW [[texture(1)]], depth2d<float> D [[texture(2)]],
                    texture2d<float> RM [[texture(3)]], texture2d<float, access::write> O [[texture(4)]],
                    texture2d<float, access::write> MV [[texture(5)]]) {
    float2 sz = float2(float(F.W), float(F.Hh)), uv = (float2(id) + 0.5f) / sz;
    float3 v = H.read(id).xyz;
    if (any(PW.gather(sLin, uv, int2(0), component::w) < 0.998f)) {
        float2 hs = float2(PW.get_width(), PW.get_height()), q = uv * hs, i0 = floor(q);
        float dz = min(NEARZ / max(D.sample(sNear, uv), 1e-6f), 40.0f), ws = 0.0f;
        float4 pw = float4(0.0f);
        for (int k = 0; k < 9; k++) {
            float2 p = clamp(i0 + float2(float(k % 3 - 1), float(k / 3 - 1)), float2(0.0f), hs - 1.0f),
                   o = max(1.5f - fabs(p + 0.5f - q), 0.0f);
            float zd = min(NEARZ / max(D.sample(sNear, (p * 2.0f + 1.5f) / sz), 1e-6f), 40.0f),
                  w = o.x * o.y / (0.05f + min(fabs(zd - dz), 4.0f)) + 1e-5f;
            pw += PW.read(uint2(p)) * w;
            ws += w;
        }
        pw /= ws;
        v = v * pw.w + pw.xyz;
    }
    O.write(float4(clamp(v, 0.0f, 400.0f), 1.0f), id);
    float dp = D.read(id);
    float2 n = uv * 2.0f - 1.0f;
    n.y = -n.y;
    n -= F.jit.xy;
    float3 ray = F.camF.xyz + F.camR.xyz * (n.x * F.camR.w) + F.camU.xyz * (n.y * F.camU.w);
    float3 q = dp > 1e-7f ? (F.camP.xyz - F.pP.xyz) + ray * (NEARZ / dp) : ray;
    float4 own = RM.read(id);
    float2 mv = own.w > 1.5f || (own.w > 0.5f && fabs(own.z - dp) <= dp * 1e-5f) ? own.xy : motion(q, n, F); // 2: a flake
    MV.write(float4(mv, 0.0f, 0.0f), id);
}
#endif
// light from the sky round the sun, dragged outwards in smooth steps at a quarter of the size
kernel void shafts(uint2 id [[thread_position_in_grid]], constant PostU& U [[buffer(0)]],
                   texture2d<float> A [[texture(0)]], texture2d<float, access::write> O [[texture(1)]]) {
    if (U.b.z <= 0.0f) {
        O.write(float4(0.0f), id);
        return;
    }
    float2 sz = float2(A.get_width(), A.get_height()), as = float2(1.0f, sz.y / sz.x), uv = (float2(id) + 0.5f) / sz,
           su = U.b.xy * float2(0.5f, -0.5f) + 0.5f;
    const int NS = QL > 0 ? 20 : 32;
    float2 dl = (su - uv) / float(NS), p = uv + dl * 0.5f;
    float3 s = float3(0.0f);
    float w = 1.0f, ws = 0.0f;
    const float k = QL > 0 ? 0.92f : 0.95f;
    for (int i = 0; i < NS; i++) {
        s += min(max(A.sample(sLin, p).xyz - 1.6f, 0.0f), 8.0f) * (w * ss(0.34f, 0.02f, length((p - su) * as)));
        ws += w;
        p += dl;
        w *= k;
    }
    O.write(
        float4(s * (0.30f / ws * ss(0.80f, 0.05f, length((uv - su) * as)) * U.b.z) * float3(1.0f, 0.90f, 0.74f), 1.0f),
        id);
}
static float3 film(float3 c) {
    float3 x = max(c, float3(0.0f)), a = (x * (2.51f * x + 0.03f)) / (x * (2.43f * x + 0.59f) + 0.14f);
    float l = dot(x, float3(0.2126f, 0.7152f, 0.0722f)),
          al = (l * (2.51f * l + 0.03f)) / (l * (2.43f * l + 0.59f) + 0.14f);
    return saturate(1.08f * mix(a, min(x * (al / max(l, 1e-4f)), float3(1.0f)), 0.30f));
}
static inline float3 sq(float3 c) {
    return c / (1.0f + max(c.x, max(c.y, c.z)));
}
static inline float3 usq(float3 c) {
    return c / max(1e-3f, 1.0f - max(c.x, max(c.y, c.z)));
}
struct FinO {
    float4 pos [[position]];
    float2 n;
    float sun [[flat]];
};
vertex FinO finalV(uint vid [[vertex_id]], constant PostU& U [[buffer(0)]], depth2d<float> D [[texture(0)]]) {
    FinO o;
    o.n = float2(vid == 1 ? 3.0f : -1.0f, vid == 2 ? 3.0f : -1.0f);
    o.pos = float4(o.n, 0.0f, 1.0f);
    float2 c = U.b.xy;
    o.sun = 0.0f;
    if (U.b.z <= 0.0f || any(fabs(c) > 1.1f))
        return o;
    float s = 0.0f, n = 0.0f;
    for (int y = -2; y <= 2; y++)
        for (int x = -2; x <= 2; x++) {
            float2 u = (c + float2(float(x), float(y) * 1.7f) * 0.004f) * float2(0.5f, -0.5f) + 0.5f;
            n += 1.0f;
            if (all(u > 0.0f) && all(u < 1.0f))
                s += D.sample(sNear, u, level(0.0f)) < 1e-6f ? 1.0f : 0.0f;
        }
    o.sun = s / n;
    return o;
}
fragment float4 finalF(FinO in [[stage_in]], constant PostU& U [[buffer(0)]], texture2d<float> H [[texture(0)]],
                       texture2d<float> B1 [[texture(1)]], texture2d<float> B2 [[texture(2)]],
                       texture2d<float> PW [[texture(3)]], depth2d<float> D [[texture(4)]],
                       texture2d<float> SH [[texture(5)]]
#ifdef TEMPORAL
                       ,
                       texture2d<float> MV [[texture(6)]]
#endif
                       ) {
    float2 uv = in.n * float2(0.5f, -0.5f) + 0.5f, sz = float2(H.get_width(), H.get_height()), px = 1.0f / sz,
           r = float2(in.n.x, in.n.y * sz.y / sz.x);
    float r2 = dot(r, r);
    const float3 lw = float3(0.299f, 0.587f, 0.114f);
    float3 M = sq(H.sample(sLin, uv).xyz);
#ifndef TEMPORAL // the upscaler has already resolved the edges
    float3 a = sq(H.sample(sLin, uv + px * float2(-1, -1)).xyz), b = sq(H.sample(sLin, uv + px * float2(1, -1)).xyz),
           c = sq(H.sample(sLin, uv + px * float2(-1, 1)).xyz), e = sq(H.sample(sLin, uv + px * float2(1, 1)).xyz);
    float la = dot(a, lw), lb = dot(b, lw), lc = dot(c, lw), le = dot(e, lw), lm = dot(M, lw),
          lo = min(lm, min(min(la, lb), min(lc, le))), hi = max(lm, max(max(la, lb), max(lc, le)));
    if (hi - lo > max(0.060f, hi * 0.24f)) { // residual edges the multisampler cannot see
        float2 d = float2(-((la + lb) - (lc + le)), (la + lc) - (lb + le));
        float rm = 1.0f / (min(fabs(d.x), fabs(d.y)) + max((la + lb + lc + le) * 0.03125f, 0.0078f));
        d = clamp(d * rm, -6.0f, 6.0f) * px;
        float3 A = 0.5f * (sq(H.sample(sLin, uv - d / 6.0f).xyz) + sq(H.sample(sLin, uv + d / 6.0f).xyz)),
               B = A * 0.5f + 0.25f * (sq(H.sample(sLin, uv - d * 0.5f).xyz) + sq(H.sample(sLin, uv + d * 0.5f).xyz));
        float l2 = dot(B, lw);
        M = mix(M, (l2 < lo || l2 > hi) ? A : B, 0.45f);
    } else
        M = max(M + 0.22f * (M - 0.25f * (a + b + c + e)), 0.25f * M);
#endif
#ifdef TEMPORAL
    if (U.s.w > 0.0f) { // the shutter stays open: what rushes past is drawn out along its way, and the rider, who does not, stays sharp
        float2 m = MV.sample(sNear, uv).xy * U.s.xy;
        float l = length(m * float2(1.0f, sz.y / sz.x));
        if (l > 0.0012f) {
            m *= min(1.0f, U.s.z / l);
            float j = u01(hash2(int(in.pos.x), int(in.pos.y), uint(U.a.y) * 31u + 7u)) - 0.5f, ws = 1.0f;
            float3 sum = M;
            for (int i = 0; i < 10; i++) {
                float2 q = uv + m * ((float(i) + 0.5f + j) / 10.0f - 0.5f);
                if (any(q < 0.0f) || any(q > 1.0f))
                    continue;
                float2 o = MV.sample(sNear, q).xy * U.s.xy;
                float w = sat(length(o * float2(1.0f, sz.y / sz.x)) / min(l, U.s.z) * 2.5f - 0.35f); // nothing is taken from what stands still in the picture
                sum += sq(H.sample(sLin, q).xyz) * w;
                ws += w;
            }
            M = sum / ws;
        }
    }
#endif
    float3 v = usq(min(M, 0.995f));
    float3 b1 = B1.sample(sLin, uv).xyz;
    v *= clamp(pow((dot(v, lw) + 0.06f) / (dot(b1, lw) + 0.06f), 0.13f), 0.84f,
               1.20f); // local contrast against the neighbourhood
#ifndef TEMPORAL
    if (any(PW.gather(sLin, uv, int2(0), component::w) <
            0.998f)) { // powder: three by three exactly cancels the march's own dither, and depth keeps it off the rider's edge
        float2 hs = float2(PW.get_width(), PW.get_height()), q = uv * hs, i0 = floor(q);
        float dz = min(NEARZ / max(D.sample(sNear, uv), 1e-6f), 40.0f), ws = 0.0f;
        float4 pw = float4(0.0f);
        for (int k = 0; k < 9; k++) {
            float2 p = clamp(i0 + float2(float(k % 3 - 1), float(k / 3 - 1)), float2(0.0f), hs - 1.0f),
                   o = max(1.5f - fabs(p + 0.5f - q), 0.0f);
            float zd = min(NEARZ / max(D.sample(sNear, (p * 2.0f + 1.5f) / sz), 1e-6f), 40.0f),
                  w = o.x * o.y / (0.05f + min(fabs(zd - dz), 4.0f)) + 1e-5f;
            pw += PW.read(uint2(p)) * w;
            ws += w;
        }
        pw /= ws;
        v = v * pw.w + pw.xyz;
    }
#endif
    v = v * 0.965f + 0.030f * b1 + float3(0.040f, 0.035f, 0.030f) * B2.sample(sLin, uv).xyz;
    if (U.b.z > 0.0f) { // the sun in the lens: shafts, and a small star when it is clear of the timber
        v += SH.sample(sLin, uv).xyz;
        float2 g = (in.n - U.b.xy) * float2(1.0f, sz.y / sz.x);
        float gl = length(g) + 1e-4f, an = atan2(g.y, g.x),
              st = pow(fabs(cos(an * 4.0f + 0.35f)), 60.0f) + 0.45f * pow(fabs(cos(an * 4.0f + 1.1f)), 90.0f);
        v += float3(1.0f, 0.86f, 0.64f) * in.sun *
             (st * 0.055f / (gl + 0.010f) * exp(-gl * 8.0f) + 0.10f * exp(-gl * 6.0f));
    }
    v *= 1.0f - U.a.z * r2;
    if (U.f.z > 0.0f) { // Focus: the colour drains and the corners close, all but round the rider
        float2 g = (in.n - U.f.xy) * float2(1.0f, sz.y / sz.x);
        float kept = 1.0f - ss(0.08f, 0.34f, length(g * float2(1.7f, 1.0f))), y = dot(v, float3(0.2126f, 0.7152f, 0.0722f));
        v = mix(v, float3(y) * float3(0.90f, 0.97f, 1.10f), 0.62f * U.f.z * (1.0f - kept));
        v *= 1.0f - 0.34f * U.f.z * r2 * (1.0f - kept);
    }
    if (U.n.w > 0.0f) { // golden hour, dusk or moonlight
        float y = dot(v, float3(0.2126f, 0.7152f, 0.0722f));
        float3 g = mix(U.n.xyz, U.m.xyz, ss(0.10f, 1.10f, y));
        v = mix(v, mix(v, float3(y), U.m.w) * g, U.n.w);
    }
    float3 o = film(v * U.a.x);
    float lo2 = 1.0f - dot(o, float3(0.2126f, 0.7152f, 0.0722f));
    o *= mix(float3(1.0f), float3(0.93f, 0.99f, 1.07f), lo2 * lo2);
    o = saturate(mix(float3(dot(o, float3(0.2126f, 0.7152f, 0.0722f))), o, U.a.w));
    o = select(1.055f * pow(max(o, float3(1e-6f)), float3(1.0f / 2.4f)) - 0.055f, o * 12.92f, o < 0.0031308f);
    o = mix(o, o * o * (3.0f - 2.0f * o), 0.16f);
    int2 gp = int2(in.pos.xy);
    float g1 = u01(hash2(gp.x, gp.y, uint(U.a.y) * 31u + 1u)) + u01(hash2(gp.x, gp.y, uint(U.a.y) * 31u + 2u)) - 1.0f;
    o += g1 * (0.0045f * (1.0f - 0.65f * dot(o, float3(0.3f, 0.6f, 0.1f))));
    return float4(saturate(o) * U.b.w, 1.0f);
}

// the finished picture, carried up to the window's own pixels: five-tap Catmull-Rom, so a smaller frame stays crisp
fragment float4 upF(SkyO in [[stage_in]], texture2d<float> A [[texture(0)]]) {
    float2 sz = float2(A.get_width(), A.get_height()), p = (in.n * float2(0.5f, -0.5f) + 0.5f) * sz,
           c = floor(p - 0.5f) + 0.5f, f = p - c;
    float2 w0 = f * (-0.5f + f * (1.0f - 0.5f * f)), w1 = 1.0f + f * f * (-2.5f + 1.5f * f),
           w2 = f * (0.5f + f * (2.0f - 1.5f * f)), w3 = f * f * (-0.5f + 0.5f * f), wm = w1 + w2, a = (c - 1.0f) / sz,
           m = (c + w2 / wm) / sz, b = (c + 2.0f) / sz;
    float k0 = wm.x * w0.y, k1 = w0.x * wm.y, k2 = wm.x * wm.y, k3 = w3.x * wm.y, k4 = wm.x * w3.y;
    float3 v = A.sample(sLin, float2(m.x, a.y)).xyz * k0 + A.sample(sLin, float2(a.x, m.y)).xyz * k1 +
               A.sample(sLin, m).xyz * k2 + A.sample(sLin, float2(b.x, m.y)).xyz * k3 +
               A.sample(sLin, float2(m.x, b.y)).xyz * k4;
    v /= k0 + k1 + k2 + k3 + k4;
    float3 p0 = A.sample(sNear, c / sz).xyz, p1 = A.sample(sNear, (c + float2(1, 0)) / sz).xyz,
           p2 = A.sample(sNear, (c + float2(0, 1)) / sz).xyz,
           p3 = A.sample(sNear, (c + 1.0f) / sz).xyz; // then an edge-bounded sharpen: crisp, with no halo
    v += 0.45f * (v - 0.25f * (p0 + p1 + p2 + p3));
    return float4(saturate(clamp(v, min(min(p0, p1), min(p2, p3)) - 0.02f, max(max(p0, p1), max(p2, p3)) + 0.02f)),
                  1.0f);
}

// ================================================================ interface
struct UiO {
    float4 pos [[position]];
    float2 uv, p;
    float2 hs [[flat]];
    float4 c [[flat]];
    float4 k [[flat]];
    float4 t [[flat]];
};
vertex UiO uiV(uint vid [[vertex_id]], uint iid [[instance_id]], const device UIQ* Q [[buffer(0)]],
               constant F4& S [[buffer(1)]]) {
    UIQ q = Q[iid];
    float2 u = float2(float(vid & 1u), float(vid >> 1));
    UiO o;
    float2 l = (u - 0.5f) * q.r.zw, m = float2(l.x - q.t.y * l.y, l.y);
    float cs = cos(q.t.x), sn = sin(q.t.x);
    float2 p = q.r.xy + q.r.zw * 0.5f + float2(cs * m.x - sn * m.y, sn * m.x + cs * m.y);
    o.pos = float4(p.x / S.x * 2.0f - 1.0f, 1.0f - p.y / S.y * 2.0f, 0.0f, 1.0f);
    o.uv = mix(q.uv.xy, q.uv.zw, u);
    o.hs = q.r.zw * 0.5f;
    o.p = l;
    o.c = q.c;
    o.k = q.k;
    o.t = q.t;
    return o;
}
static float uiNoise(float2 p) { // soft lumps, 0..1
    float2 i = floor(p), f = p - i;
    f = f * f * (3.0f - 2.0f * f);
    float a = fract(sin(dot(i, float2(12.9898f, 78.233f))) * 43758.5453f), b = fract(sin(dot(i + float2(1, 0), float2(12.9898f, 78.233f))) * 43758.5453f);
    float c = fract(sin(dot(i + float2(0, 1), float2(12.9898f, 78.233f))) * 43758.5453f), d = fract(sin(dot(i + float2(1, 1), float2(12.9898f, 78.233f))) * 43758.5453f);
    return mix(mix(a, b, f.x), mix(c, d, f.x), f.y);
}
fragment float4 uiF(UiO in [[stage_in]], texture2d<float> A [[texture(0)]], texture2d<float> AD [[texture(1)]]) {
    float a = in.c.w;
    int ty = int(in.k.x + 0.5f);
    float2 u = in.p / (in.hs * 2.0f) + 0.5f;
    if (ty == 6) { // a piece of the sponsors' artwork: k.y says which, uv runs across it
        float4 b = adBox(int(in.k.y + 0.5f)), t = AD.sample(sLin, b.xy + b.zw * clamp(in.uv, 0.004f, 0.996f), level(max(log2(b.z * 4096.0f / max(in.hs.x * 2.0f, 1.0f)), 0.0f)));
        a *= t.w;
        return float4(t.xyz * in.c.xyz * a, a);
    }
    if (ty == 7) { // big lettering, from distances (Loud.h): k.y the picture's span from nought to one in pixels, k.z how far the edge is pushed out
        float v = A.sample(sLin, in.uv).x, d = (0.5f - v) * in.k.y - in.k.z;
        a *= sat(0.5f - d) * (u.y >= in.t.w ? 1.0f : 0.0f);
        if (a <= 0.0f)
            return float4(0.0f);
        float3 col = in.c.xyz;
        if (in.t.z > 0.0f) { // lighter at the head, deeper at the foot, and a rim of light under the top edges
            col = mix(col, float3(1.0f), in.t.z * 0.55f * (1.0f - ss(0.22f, 0.54f, u.y)));
            col *= 1.0f - in.t.z * 0.26f * ss(0.52f, 0.78f, u.y);
            float above = (0.5f - A.sample(sLin, in.uv - float2(0.0f, in.k.w)).x) * in.k.y;
            col = mix(col, float3(1.0f), in.t.z * sat(above + 0.5f) * sat(-d - in.k.y * 0.045f));
        }
        if (in.t.w > 0.0f && in.t.w < 1.0f) // the surface of what has filled it
            col = mix(col, float3(1.0f), 0.8f * (1.0f - ss(0.0f, 0.045f, u.y - in.t.w)));
        return float4(col * a, a);
    }
    if (ty == 8) { // a torn sticker: k.w how torn, k.z the halftone's pitch, t.z its strength, t.w the ink round it
        float r = in.k.y;
        float2 q = fabs(in.p) - in.hs + r;
        float d = length(max(q, 0.0f)) + min(max(q.x, q.y), 0.0f) - r;
        float along = fabs(in.p.x) / in.hs.x > fabs(in.p.y) / in.hs.y ? in.p.y * 1.7f + 31.0f : in.p.x;
        float side = (in.p.x > 0.0f ? 1.0f : 0.0f) + (in.p.y > 0.0f ? 17.0f : 0.0f);
        d += in.k.w * (uiNoise(float2(along / 38.0f, side)) * 0.8f + uiNoise(float2(along / 6.0f, side + 5.0f)) * 0.45f);
        a *= sat(0.5f - d);
        if (a <= 0.0f)
            return float4(0.0f);
        float3 col = in.c.xyz;
        if (in.k.z > 0.0f) {
            float2 g = float2(in.p.x + in.p.y, in.p.y - in.p.x) * 0.7071f / in.k.z;
            float dot_ = length(g - floor(g) - 0.5f) * in.k.z, rad = in.k.z * 0.52f * ss(0.35f, 1.05f, u.x) * in.t.z;
            col = mix(col, col * 0.62f, sat(rad - dot_ + 0.5f));
        }
        if (in.t.w > 0.0f)
            col = mix(col, float3(0.04f, 0.03f, 0.08f), sat(d + in.t.w + 0.5f));
        return float4(col * a, a);
    }
    if (ty == 9) { // a puff of spray paint, with its spatter
        float2 q = in.p / in.hs;
        float r = length(q), n = uiNoise(in.p / 7.0f + in.t.z * 13.0f), m = uiNoise(in.p / 34.0f + in.t.z * 7.0f);
        float body = 1.0f - ss(0.42f, 0.92f, r + (m - 0.5f) * 0.55f), mist = 1.0f - ss(0.55f, 1.0f, r);
        a *= sat(body * (0.82f + 0.3f * n) + mist * ss(0.66f, 0.80f, n));
        return float4(in.c.xyz * a, a);
    }
    if (ty == 10) { // flames: t.z the time, t.w how long for its height
        float x = u.x * in.t.w * 2.2f, up = 1.0f - u.y;
        float n = uiNoise(float2(x + in.t.z * 3.0f, up * 2.0f - in.t.z * 7.0f)) * 0.65f + uiNoise(float2(x * 2.3f + 9.0f, up * 4.0f - in.t.z * 11.0f)) * 0.35f;
        float heat = n * 1.5f - up + 0.02f - 0.6f * ss(0.8f, 1.0f, fabs(u.x - 0.5f) * 2.0f);
        a *= ss(0.0f, 0.16f, heat);
        float3 col = mix(float3(1.0f, 0.22f, 0.06f), float3(1.0f, 0.62f, 0.04f), ss(0.1f, 0.4f, heat));
        col = mix(col, float3(1.0f, 0.96f, 0.6f), ss(0.45f, 0.85f, heat));
        return float4(col * a, a);
    }
    if (ty == 11) { // a star burst: k.y its points
        float r = length(in.p) / in.hs.x, turn = atan2(in.p.y, in.p.x) * in.k.y / 6.2831853f;
        float tip = 0.56f + 0.44f * (1.0f - fabs(fract(turn) - 0.5f) * 2.0f);
        a *= sat((tip - r) * in.hs.x + 0.5f);
        return float4(in.c.xyz * a, a);
    }
    if (ty == 1)
        a *= A.sample(sLin, in.uv).x;
    else if (ty == 0 || ty == 5) {
        float r = in.k.y;
        float2 q = fabs(in.p) - in.hs + r;
        float d = length(max(q, 0.0f)) + min(max(q.x, q.y), 0.0f) - r;
        a *= ty == 0 ? sat(0.5f - d) : sat(0.5f + in.k.z * 0.5f - fabs(d + in.k.z * 0.5f));
    } else if (ty == 2)
        a *= 1.0f - ss(0.0f, 1.0f, u.y);
    else if (ty == 3)
        a *= ss(0.0f, 1.0f, u.y);
    else if (ty == 4)
        a *= 1.0f - ss(0.0f, 1.0f, u.x);
    return float4(in.c.xyz * a, a);
}
