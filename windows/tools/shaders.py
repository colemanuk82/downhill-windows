#!/usr/bin/env python3
"""Translate src/Shared.metal + src/Shaders.metal to Slang, compile every entry point to SPIR-V, and write windows/Shaders.inc.

    python3 windows/tools/shaders.py --slangc path/to/slangc

Only needed after a change to the .metal files. The generated table is committed, so an ordinary build needs no shader compiler.
"""
import argparse, os, re, subprocess, sys, tempfile
from concurrent.futures import ThreadPoolExecutor

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
# Metal numbers vertex and fragment arguments separately. Here they share one descriptor set. Gpu.h uses the same offsets.
VB, VT, FB, FT = 0, 8, 32, 40
TWO = {"impV", "impF", "shafts", "riderV", "riderF", "haloF", "treeV", "treeF", "lifeV", "terrainV", "terrainF", "farV", "farF", "skyV",
       "skyF", "grainV", "grainF", "flakeV", "fallV", "fallF", "windV", "windF", "puffV", "puffF", "glowV", "sparkV", "glowF", "finalV", "finalF", "powder", "lightVol"}  # built full and lite

PRELUDE = r'''
#define F4 float4
#define SAMP(n, t, name) [[vk::binding(n, 1)]] t name;
SAMP(0, SamplerState, sLin) SAMP(1, SamplerState, sRepL) SAMP(2, SamplerState, sRep) SAMP(3, SamplerState, sAni)
SAMP(4, SamplerState, sZero) SAMP(5, SamplerState, sNear) SAMP(6, SamplerState, sTri) SAMP(7, SamplerState, sPan)
SAMP(8, SamplerComparisonState, sCmp)
struct Push { uint3 grid; uint pad; };
[[vk::push_constant]] ConstantBuffer<Push> gPush;
struct Level { float v; }; struct Bias { float v; }; struct Grad { float2 x, y; };
Level level(float v) { Level l; l.v = v; return l; }
Bias bias(float v) { Bias l; l.v = v; return l; }
Grad gradient2d(float2 x, float2 y) { Grad g; g.x = x; g.y = y; return g; }
#ifdef COMPUTE // no derivatives, and only samplers without mips are used this way
float4 smp(Texture2D<float4> t, SamplerState s, float2 p) { return t.SampleLevel(s, p, 0); }
#else
float4 smp(Texture2D<float4> t, SamplerState s, float2 p) { return t.Sample(s, p); }
#endif
float4 smp(Texture2D<float4> t, SamplerState s, float2 p, Level l) { return t.SampleLevel(s, p, l.v); }
float4 smp(Texture2D<float4> t, SamplerState s, float2 p, Grad g) { return t.SampleGrad(s, p, g.x, g.y); }
float smp(Texture2D<float> t, SamplerState s, float2 p) { return t.SampleLevel(s, p, 0); }
float smp(Texture2D<float> t, SamplerState s, float2 p, Level l) { return t.SampleLevel(s, p, l.v); }
float smp(Texture2DArray<float> t, SamplerState s, float2 p, uint k, Level l) { return t.SampleLevel(s, float3(p, float(k)), l.v); }
float4 smp(Texture2DArray<float4> t, SamplerState s, float2 p, uint k, Bias b) { return t.SampleBias(s, float3(p, float(k)), b.v); }
float4 smp(Texture3D<float4> t, SamplerState s, float3 p, Level l) { return t.SampleLevel(s, p, l.v); }
float smpc(Texture2DArray<float> t, SamplerComparisonState s, float2 p, uint k, float z, Level l) { return t.SampleCmpLevelZero(s, float3(p, float(k)), z); }
float4 tload(Texture2D<float4> t, uint2 p) { return t.Load(int3(int2(p), 0)); }
float tload(Texture2D<float> t, uint2 p) { return t.Load(int3(int2(p), 0)); }
float4 tload(RWTexture2D<float4> t, uint2 p) { return t[p]; }
float4 tload(Texture3D<float4> t, uint3 p) { return t.Load(int4(int3(p), 0)); }
uint texW(Texture2D<float4> t) { uint w, h; t.GetDimensions(w, h); return w; }
uint texH(Texture2D<float4> t) { uint w, h; t.GetDimensions(w, h); return h; }
uint texW(RWTexture2D<float4> t) { uint w, h; t.GetDimensions(w, h); return w; }
uint texH(RWTexture2D<float4> t) { uint w, h; t.GetDimensions(w, h); return h; }
float msel(float a, float b, bool c) { return c ? b : a; }
float2 msel(float2 a, float2 b, bool2 c) { return select(c, b, a); }
float3 msel(float3 a, float3 b, bool3 c) { return select(c, b, a); }
float short16(uint a) { return float(int(a << 16) >> 16); }
#define FLT_F(x) (x)
'''

# One SIMD group per brick on Apple hardware; here, one ordinary workgroup with a shared maximum.
OCC = r'''
#ifdef ENTRY_occupancy
[[vk::binding(8, 0)]] Texture3D<float4> D;
[[vk::binding(9, 0)]] RWTexture3D<float4> O;
groupshared uint gMax;
[shader("compute")] [numthreads(50, 1, 1)]
void occupancy(uint3 id : SV_GroupID, uint lane : SV_GroupIndex) {
    const int side = BRICK + 2;
    int3 start = int3(id) * BRICK - 1;
    float m = 0.0f;
    if (lane == 0) gMax = 0u;
    GroupMemoryBarrierWithGroupSync();
    for (int i = int(lane); i < side * side * side; i += 50) {
        int3 v = start + int3(i % side, (i / side) % side, i / (side * side));
        m = max(m, tload(D, uint3(clamp(v, int3(0, 0, 0), int3(GX - 1, GY - 1, GZ - 1)))).x);
    }
    InterlockedMax(gMax, asuint(m)); // densities are never negative, so their bit patterns sort like the values
    GroupMemoryBarrierWithGroupSync();
    if (lane == 0) O[id] = float4(asfloat(gMax));
}
#endif
'''


def close(s, i, a="(", b=")"):
    d = 0
    while True:
        if s[i] == a: d += 1
        elif s[i] == b:
            d -= 1
            if not d: return i
        i += 1


def split(s):
    out, d, cur = [], 0, ""
    for c in s:
        if c in "(<[{": d += 1
        if c in ")>]}": d -= 1
        if c == "," and d == 0: out.append(cur.strip()); cur = ""
        else: cur += c
    if cur.strip(): out.append(cur.strip())
    return out


TEX = [(r"texture2d_array<float>", "Texture2DArray<float4>"), (r"depth2d_array<float>", "Texture2DArray<float>"),
       (r"depth2d<float>", "Texture2D<float>"), (r"texture2d<float>", "Texture2D<float4>"),
       (r"texture3d<float>", "Texture3D<float4>"), (r"texture(\dd)<float,\s*access::read>", r"Texture\1<float4>"),
       (r"texture(\dd)<float,\s*access::(?:write|read_write)>", r"RWTexture\1<float4>")]


def types(s):
    for a, b in TEX: s = re.sub(a, b, s)
    return s.replace("Texture2d<", "Texture2D<").replace("Texture3d<", "Texture3D<")


def common(s):
    s = re.sub(r"\b(\w+)\.sample_compare\(", r"smpc(\1, ", s)
    s = re.sub(r"\b(\w+)\.sample\(", r"smp(\1, ", s)
    s = re.sub(r"\b(\w+)\.read\(", r"tload(\1, ", s)
    s = re.sub(r"\b(\w+)\.get_width\(\)", r"texW(\1)", s)
    s = re.sub(r"\b(\w+)\.get_height\(\)", r"texH(\1)", s)
    while True:  # O.write(value, at) -> O[at] = value
        m = re.search(r"\b(\w+)\.write\(", s)
        if not m: break
        e = close(s, m.end() - 1)
        v, at = split(s[m.end():e])
        s = s[:m.start()] + f"{m.group(1)}[{at}] = {v}" + s[e + 1:]
    s = re.sub(r"PW\.gather\(sLin, uv, int2\(0\), component::w\)", "PW.GatherAlpha(sLin, uv)", s)
    for a, b in [("mix", "lerp"), ("fract", "frac"), ("fabs", "abs"), ("dfdx", "ddx"), ("dfdy", "ddy"),
                 ("select", "msel"), ("ctz", "firstbitlow")]:
        s = re.sub(rf"\b{a}\(", b + "(", s)
    s = s.replace("discard_fragment()", "discard").replace("fmod(", "fmod(")
    s = s.replace("done = id < next - 0.5f && id < 250.0f ?", "done = ((id) < (next - 0.5f)) && ((id) < 250.0f) ?")  # otherwise read as a generic
    s = re.sub(r"\bin\.", "vin.", s)
    s = re.sub(r"\.var\b", ".vary", s).replace("float var ", "float vary ")
    s = re.sub(r"\bgather\(", "gatherP(", s).replace("GatherAlphaP(", "GatherAlpha(")
    s = re.sub(r"float\(short\(a & 0xffffu\)\)", "short16(a)", s)
    s = re.sub(r"float\(short\(a >> 16\)\)", "short16(a >> 16)", s)
    s = re.sub(r"\bCoverO\{", "coverO({", s)
    s = re.sub(r"coverO\(\{(.*?)\};", r"coverO(\1);", s, flags=re.S)
    s = re.sub(r"atomic_fetch_add_explicit\(&(G\[.*?\]), (uint\(.*?\)), memory_order_relaxed\)", r"InterlockedAdd(\1, \2)", s, flags=re.S)
    s = re.sub(r"\buchar\b", "uint", s)
    s = re.sub(r"constexpr int\b", "const int", s)
    return s


def helper_params(p):
    """A resource argument stays a resource; Slang specialises the callee."""
    p = re.sub(r"\bGEOREF (\w+)", r"ConstantBuffer<Geo> \1", p)
    p = re.sub(r"constant F4& (\w+)", r"float4 \1", p)
    p = re.sub(r"constant (\w+)& (\w+)", r"ConstantBuffer<\1> \2", p)
    p = re.sub(r"(?:DEV|device|constant) const (\w+)& (\w+)", r"\1 \2", p)
    p = re.sub(r"(?:DEV|device) const (\w+)\* (\w+)", r"StructuredBuffer<\1> \2", p)
    p = re.sub(r"thread const (\w+)& (\w+)", r"\1 \2", p)
    p = re.sub(r"thread (\w+)& (\w+)", r"inout \1 \2", p)
    p = re.sub(r",?\s*thread (?:const )?uint\* ls\b", "", p)  # the candidate list is a per-thread global
    return types(p)


def entry(kind, ret, name, params, body):
    base = {"kernel": (VB, VT), "vertex": (VB, VT), "fragment": (FB, FT)}[kind]
    glob, args = [], []
    boxed = []
    for p in split(params):
        m = re.match(r"(.*?)\s*\[\[(.+?)\]\]$", p, re.S)
        decl, attr = m.group(1), m.group(2)
        decl = types(re.sub(r"\s+", " ", decl))
        a = re.match(r"(\w+)(?:\((\d+)\))?", attr)
        k, n = a.group(1), a.group(2)
        if k == "buffer":
            at = f"[[vk::binding({base[0] + int(n)}, 0)]] "
            var = re.search(r"(\w+)$", decl).group(1)
            if "atomic_uint" in decl: glob.append(at + f"RWStructuredBuffer<uint> {var};")
            elif "packed_float3" in decl: glob.append(at + (f"StructuredBuffer<float> {var};" if "const" in decl else f"RWStructuredBuffer<float> {var};"))
            elif re.match(r"constant (F4|uint4)\*? ?", decl) and "&" in decl:
                ty = re.match(r"constant (\w+)", decl).group(1)
                glob.append(f"struct Box{var} {{ {ty} v; }}; " + at + f"ConstantBuffer<Box{var}> {var}_;")
                boxed.append((var, ty))
            elif decl.startswith("constant") and "&" in decl:
                glob.append(at + "ConstantBuffer<%s> %s;" % re.match(r"constant (\w+)& (\w+)", decl).groups())
            else:
                ty = re.search(r"(\w+) ?\* ?\w+$", decl).group(1)
                ro = "const" in decl
                glob.append(at + f"{'StructuredBuffer' if ro else 'RWStructuredBuffer'}<{ty}> {var};")
        elif k == "texture":
            ty, var = decl.rsplit(" ", 1)
            f = '[format("rgba16f")] ' if name == "trailStamp" else ""
            glob.append(f"{f}[[vk::binding({base[1] + int(n)}, 0)]] {ty} {var};")
        elif k == "stage_in": args.append(re.sub(r"\bin$", "vin", decl))
        elif k == "front_facing": pass
        elif k == "threads_per_grid":
            ty, var = decl.split(" ")
            body = f"\n    {ty} {var} = {ty}(gPush.grid{'.xy' if ty == 'uint2' else ''});" + body
        else:
            sem = {"thread_position_in_grid": "SV_DispatchThreadID", "vertex_id": "SV_VulkanVertexID",
                   "instance_id": "SV_VulkanInstanceID"}[k]
            args.append(f"{decl} : {sem}")
            if k == "thread_position_in_grid":
                ty, var = decl.split(" ")
                size = {"uint": "[numthreads(64, 1, 1)]", "uint2": "[numthreads(8, 8, 1)]", "uint3": "[numthreads(8, 4, 4)]"}[ty]
                guard = {"uint": ".x", "uint2": ".xy", "uint3": ""}[ty]
                body = f"\n    if (any({var} >= gPush.grid{guard})) return;" + body
    for v, ty in boxed: body = f"\n    {ty} {v} = {v}_.v;" + body
    stage = {"kernel": "compute", "vertex": "vertex", "fragment": "fragment"}[kind]
    head = f'[shader("{stage}")] ' + (size + "\n" if kind == "kernel" else "\n")
    out = " : SV_Target" if ret == "float4" and kind == "fragment" else ""
    return f"#ifdef ENTRY_{name}\n" + "\n".join(glob) + f"\n{head}{ret} {name}({', '.join(args)}){out} {{{body}}}\n#endif\n"


def structs(s):
    """Give every stage-in / stage-out field a semantic."""
    def fix(m):
        name, body = m.group(1), m.group(2)
        if "[[" not in body: return m.group(0)
        body = re.sub(r"//.*", "", body)
        out, n = [], 0
        for line in body.strip().split(";"):
            line = " ".join(line.split())
            if not line: continue
            a = re.match(r"(\w+) (.*?)(?: \[\[(.*?)\]\])?$", line)
            ty, names, attr = a.groups()
            for v in names.split(","):
                v = v.strip()
                if attr == "position": out.append(f"{ty} {v} : SV_Position;")
                elif attr and attr.startswith("color"): out.append(f"{ty} {v} : SV_Target{attr[6]};")
                elif attr == "sample_mask": out.append(f"{ty} {v} : SV_Coverage;")
                elif attr and attr.startswith("depth"): out.append(f"{ty} {v} : SV_Depth;")
                else:
                    out.append(f"{'nointerpolation ' if attr == 'flat' else ''}{ty} {v} : V{n};"); n += 1
        return f"struct {name} {{\n    " + "\n    ".join(out) + "\n};"
    return re.sub(r"struct (\w+) \{(.*?)\};", fix, s, flags=re.S)


def resolve(s, on):
    """Settle #ifdef TEMPORAL here: it cuts through argument lists and structs."""
    out, keep = [], [True]
    for line in s.split("\n"):
        if line.startswith("#ifdef TEMPORAL"): keep.append(on)
        elif line.startswith("#ifndef TEMPORAL"): keep.append(not on)
        elif line.startswith("#endif") and len(keep) > 1: keep.pop()
        elif keep[-1]: out.append(line)
    return "\n".join(out)


def translate(temporal):
    shared = open(os.path.join(ROOT, "src/Shared.metal")).read()
    shaders = resolve(open(os.path.join(ROOT, "src/Shaders.metal")).read(), temporal)
    a = shared.index("#ifdef __METAL_VERSION__"); b = shared.index("#define FN static inline")
    shared = shared[:a] + "#define FN static\n" + shared[b + len("#define FN static inline"):]
    # Pointer arithmetic on the second plane of the range map becomes an explicit offset.
    shared = shared.replace("FN float bsp(DEV const float* M, int nx, int nz, float u, float v);\n", "").replace("bsp(T + g.rofs, g.rnx", "bsp(T, g.rofs, g.rnx")
    shared = shared.replace("FN float bsp(DEV const float* M, int nx", "FN float bsp(DEV const float* M, int off, int nx")
    shared = shared.replace("int k = j * nx + i;", "int k = off + j * nx + i;")
    shared = shared.replace("FN float mapS(float x, float z, DEV const float* M, GEOREF g) {\n    return bsp(M, g.fn",
                            "FN float mapS(float x, float z, DEV const float* M, int off, GEOREF g) {\n    return bsp(M, off, g.fn")
    shared = shared.replace("M + g.fn * g.fn, g)", "M, g.fn * g.fn, g)").replace("float h = mapS(x + wx, z + wz, M, g);", "float h = mapS(x + wx, z + wz, M, 0, g);")
    shared = re.sub(r"F4 snow = \{(.*?)\};", r"F4 snow = float4(\1);", shared)
    shaders = re.sub(r"constexpr sampler \w+\(.*?\);\n", "", shaders, flags=re.S)
    shaders = re.sub(r"constant int QL \[\[function_constant\(0\)\]\];.*\n", "", shaders)
    shaders = re.sub(r"^constant (float\d?) ", r"static const \1 ", shaders, flags=re.M)
    shaders = shaders.replace("static inline", "static")
    shaders = re.sub(r"struct Vtx \{.*?\};", "struct Vtx { float px, py, pz; uint n, uvp, mp; };", shaders, flags=re.S)
    s = shared + "\n" + shaders
    i = s.index("kernel void occupancy("); j = s.index("kernel void lightVol(")
    s = s[:i] + "@@OCC@@\n" + s[j:]
    s = common(s)
    # unpacked vertex fields
    s = s.replace("Vtx v = V[vid];", "Vtx v = V[vid];\n    float3 vp = float3(v.px, v.py, v.pz);\n    uint4 vm = uint4(v.mp & 255u, (v.mp >> 8) & 255u, (v.mp >> 16) & 255u, v.mp >> 24);")
    s = s.replace("float3(v.p)", "vp").replace("float2(v.uv) / 65535.0f", "float2(float(v.uvp & 0xffffu), float(v.uvp >> 16)) / 65535.0f")
    s = re.sub(r"\bv\.m\.([xyzw])", r"vm.\1", s)
    s = s.replace("V[id.y * n.x + id.x] = packed_float3(float3(x, groundW(x, z, r * 0.0032f, T, M, g), z));",
                  "uint at = (id.y * n.x + id.x) * 3u;\n    V[at] = x;\n    V[at + 1u] = groundW(x, z, r * 0.0032f, T, M, g);\n    V[at + 2u] = z;")
    s = s.replace("float3 p = float3(V[vid]);", "float3 p = float3(V[vid * 3u], V[vid * 3u + 1u], V[vid * 3u + 2u]);")
    # the rider's candidate list
    s = re.sub(r"\n\s*uint ls\[96\];", "", s)
    s = re.sub(r"\n(\s*)uint ls\[96\];", "\n", s)
    s = re.sub(r"\bls\[", "gLs[", s)
    s = re.sub(r", ls\b(?=[,)])", "", s)
    s = re.sub(r"DEV const Prim& b = ", "Prim b = ", s)
    s = structs(s)
    out, i = "", 0
    fn = re.compile(r"^(kernel|vertex|fragment) (\w+) (\w+)\(|^((?:static|FN)[ \n]+(?!const)\w+[ \n]+)(\w+)\(|^float4 (\w+)\(", re.M)
    while True:
        m = fn.search(s, i)
        if not m: out += s[i:]; break
        out += s[i:m.start()]
        p1 = close(s, m.end() - 1)
        params = re.sub(r"//.*", "", s[m.end():p1])
        b0 = s.index("{", p1); b1 = close(s, b0, "{", "}")
        body = s[b0 + 1:b1]
        if m.group(1): out += entry(m.group(1), m.group(2), m.group(3), params, body)
        else: out += f"{m.group(4)}{m.group(5)}({helper_params(params)}) {{{body}}}"
        i = b1 + 1
    out = out.replace("@@OCC@@", OCC)
    out = re.sub(r"(struct CoverO \{.*?\};)", r"\1\nstatic CoverO coverO(float4 c, uint m) { CoverO o; o.color = c; o.mask = m; return o; }", out, flags=re.S)
    return PRELUDE + "static uint gLs[96];\n" + out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--slangc", default="slangc"); ap.add_argument("--keep")
    ap.add_argument("--only")
    o = ap.parse_args()
    src = translate(True)
    tmp = o.keep or tempfile.mkdtemp()
    os.makedirs(tmp, exist_ok=True)
    f = os.path.join(tmp, "Downhill.slang")
    open(f, "w").write(translate(False))
    ft = os.path.join(tmp, "DownhillTemporal.slang")
    open(ft, "w").write(src)
    names = re.findall(r"#ifdef ENTRY_(\w+)", src)
    kernels = set(re.findall(r"\[shader\(\"compute\"\)\].*\n\w+ (\w+)\(", src)) | {"occupancy"}
    if o.only: names = o.only.split(",")
    jobs = [(n, q) for n in names if n != "compose" for q in ([0, 1, 2] if n in TWO else [0])]  # 2: full detail, temporal
    if "compose" in names: jobs.append(("compose", 0))

    def run(j):
        n, q = j
        spv = os.path.join(tmp, f"{n}_{q}.spv")
        r = subprocess.run([o.slangc, ft if q == 2 or n == "compose" else f, "-target", "spirv", "-profile", "spirv_1_5", "-emit-spirv-directly", "-O2", "-entry", n,
                            f"-DENTRY_{n}", f"-DQL={q % 2}", *(["-DCOMPUTE"] if n in kernels else []), "-fvk-use-entrypoint-name", "-matrix-layout-column-major",
                            "-o", spv], capture_output=True, text=True)
        return n, q, spv, r.returncode, r.stderr
    bad = 0
    with ThreadPoolExecutor(os.cpu_count()) as ex: res = list(ex.map(run, jobs))
    for n, q, spv, rc, err in res:
        if rc or not os.path.exists(spv):
            bad += 1
            e = [l for l in err.splitlines() if "error" in l or "^" in l] or err.splitlines()
            print(f"--- {n} {q}\n" + "\n".join(e[:9]))
    print(f"{len(res) - bad} of {len(res)} compiled")
    if bad or o.only: sys.exit(bool(bad))
    with open(os.path.join(ROOT, "windows/Shaders.inc"), "w") as h:
        h.write("// Generated by windows/tools/shaders.py from src/Shared.metal and src/Shaders.metal. Do not edit.\n")
        tab = []
        for n, q, spv, *_ in res:
            d = open(spv, "rb").read()
            w = [int.from_bytes(d[i:i + 4], "little") for i in range(0, len(d), 4)]
            h.write(f"static const uint32_t spv_{n}_{q}[] = {{" + ",".join(f"{x:#x}" if x > 9 else str(x) for x in w) + "};\n")
            tab.append(f'    {{"{n}", {q}, spv_{n}_{q}, sizeof spv_{n}_{q}}},')
        h.write("struct ShaderBlob {\n    const char* name;\n    int lite;\n    const uint32_t* code;\n    size_t bytes;\n};\n")
        h.write("static const ShaderBlob SHADERS[] = {\n" + "\n".join(tab) + "\n};\n")


main()
