#!/usr/bin/env python3
"""Bake a winding map based on a real place anywhere in the world, from the Copernicus GLO-30 elevation model alone.

    python3 windows/tools/make_world.py windows/courses/src/ID.toml --terrain DIR --out windows/courses [--review DIR]
    python3 windows/tools/make_world.py --probe LAT LON --terrain DIR [--length 2400]      # which way does the hill fall?

The mountain's shape is GLO-30 (30 m), upsampled with a cubic spline. Everything finer (ribs, gullies, rolls, rock bands,
trees, boulders) is invented from noise, and so is the run: a banked line of linked bends that the mountain is regraded to meet.
Writes ID.dhc, ID.course, ID.json and prints a rule table with pass or FAIL. TRACKS.md has the how-to.
"""
import argparse, glob, json, os, struct, sys, tomllib
import numpy as np
import rasterio
from rasterio.enums import Resampling
from rasterio.merge import merge
from pyproj import Transformer
from scipy import ndimage as ndi
from scipy.spatial import cKDTree

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bake_course as B
import make_park as P

ss = B.ss
NOTE = "Mountain shape: Copernicus GLO-30. The line and the detail are invented."


# ------------------------------------------------------------------ terrain
class Globe:
    """GLO-30 round one place, in local metres: x to the rider's right, z down the run. No data reads as sea level."""

    def __init__(self, tdir, pattern, lat, lon, heading):
        deg_lat = .45
        deg_lon = .45 / max(.2, np.cos(np.radians(lat)))
        want = (lon - deg_lon, lat - deg_lat, lon + deg_lon, lat + deg_lat)
        src = []
        for f in sorted(glob.glob(os.path.join(tdir, pattern))):
            d = rasterio.open(f)
            b = d.bounds
            if b.right > want[0] and b.left < want[2] and b.top > want[1] and b.bottom < want[3]:
                src.append(d)
        if not any(d.bounds.left <= lon <= d.bounds.right and d.bounds.bottom <= lat <= d.bounds.top for d in src):
            raise SystemExit(f"no tile in {tdir} covers {lat}, {lon}")
        # tiles are narrower in pixels towards the poles: everything goes on the finest spacing among them
        res = (min(abs(d.res[0]) for d in src), min(abs(d.res[1]) for d in src))
        a, t = merge(src, bounds=want, res=res, nodata=0, resampling=Resampling.bilinear)
        a = np.nan_to_num(a[0].astype(np.float32))
        a[(a < -500) | (a > 9000)] = 0
        self.a = ndi.spline_filter(a, order=3, output=np.float32)
        self.t = t
        self.th = np.radians(heading)
        self.tr = Transformer.from_crs(f"+proj=aeqd +lat_0={lat} +lon_0={lon} +datum=WGS84", "EPSG:4326", always_xy=True)

    def __call__(self, x, z):
        x, z = np.broadcast_arrays(np.asarray(x, float), np.asarray(z, float))
        E = z * np.sin(self.th) + x * np.cos(self.th)
        N = z * np.cos(self.th) - x * np.sin(self.th)
        lon, lat = self.tr.transform(E, N)
        col, row = ~self.t * (np.asarray(lon), np.asarray(lat))
        return ndi.map_coordinates(self.a, [row - .5, col - .5], order=3, mode="nearest", prefilter=False)


class Noise:
    """Smooth repeatable noise, about -1..1, one value per unit."""

    def __init__(self, seed):
        g = np.random.default_rng(seed).uniform(-1, 1, (512, 512)).astype(np.float32)
        self.a = ndi.spline_filter(g, order=3, mode="grid-wrap", output=np.float32)

    def __call__(self, u, v):
        return ndi.map_coordinates(self.a, [v, u], order=3, mode="grid-wrap", prefilter=False, output=np.float32)


def invent(cfg, ground, WX, WZ, seed):
    """The detail 30 m data cannot hold: rolls everywhere, ribs and gullies down the steeper faces, ledges on the steepest."""
    t = cfg.get("terrain", {})
    soft = ndi.gaussian_filter(ground, 20)
    gz, gx = np.gradient(soft)
    slope = np.hypot(gx, gz).astype(np.float32)
    rolls, spines, ledges = float(t.get("detail", 1.0)), float(t.get("spines", 2.0)), float(t.get("ledges", 1.5))
    n = [Noise(seed + i) for i in range(5)]
    out = 1.7 * n[0](WX / 60, WZ / 60) + .7 * n[1](WX / 25, WZ / 25) + .16 * n[2](WX / 9, WZ / 9) + .05 * n[3](WX / 4.5, WZ / 4.5)
    out = (rolls * out * (.45 + .9 * ss(.1, .6, slope))).astype(np.float32)
    # ribs run down the fall line of the whole face (the run heads down z), wandering as they go
    across = WX + 14 * n[4](WX / 90, WZ / 90)
    rib = (1 - np.abs(n[0](across / 34 + 17, WZ / 170))) ** 2 + .35 * (1 - np.abs(n[1](across / 15, WZ / 80 + 9))) ** 2
    out += (spines * 2.2 * (rib - .6) * ss(.32, .7, slope)).astype(np.float32)
    step = np.clip(n[2](WX / 28 + 40, WZ / 9) * 2.5, -1, 1)
    out += (ledges * step * ss(.62, .95, slope) * ss(-.1, .5, n[3](WX / 70, WZ / 70 + 31))).astype(np.float32)
    return out * ss(.5, 8, ground)                 # water and shore stay flat


# ------------------------------------------------------------------ line
class Line:
    """Linked bends: [line] bends = [[z, x], ...], each pair joined by half a cosine, so every listed point is the widest
    part of a bend and a pair with the same x is a straight down the hill (for jumps)."""

    def __init__(self, cfg):
        ln = cfg["line"]
        self.zf = float(ln["length"])
        B.NEAR["nz"], B.LN = 1401, 5900
        B.size_for(self.zf, {})
        self.z = B.ZL
        d = B.LDZ
        self.pts = np.array(ln["bends"], float)
        x = np.full(len(self.z), self.pts[0, 1])
        for (z0, x0), (z1, x1) in zip(self.pts, self.pts[1:]):
            q = (self.z >= z0) & (self.z <= z1)
            x[q] = x0 + (x1 - x0) * (.5 - .5 * np.cos(np.pi * (self.z[q] - z0) / (z1 - z0)))
        x[self.z > self.pts[-1, 0]] = self.pts[-1, 1]
        x = ndi.gaussian_filter1d(x, float(ln.get("round", 6.0)) / d, mode="nearest")
        self.xc = x - np.interp(0, self.z, x) * (1 - ss(0, 80, self.z))
        self.d1 = np.gradient(self.xc, d)
        self.sec = np.sqrt(1 + self.d1 ** 2)
        d2 = ndi.gaussian_filter1d(np.gradient(self.d1, d), 4 / d)
        self.curv = d2 / self.sec ** 3                      # + turns to the right
        k = np.array(ln["half_width"], float)
        self.hwp = ndi.gaussian_filter1d(np.interp(self.z, k[:, 0], k[:, 1]), 8 / d, mode="nearest")   # across the run
        self.hw = np.minimum(24.0, self.hwp * ndi.gaussian_filter1d(self.sec, 5 / d))                  # across x, as the game has it
        k = np.array(ln.get("grades", [[0, -float(ln.get("grade", .3))]]), float)
        g = ndi.gaussian_filter1d(np.interp(self.z, k[:, 0], k[:, 1]), float(ln.get("smooth", 6.0)) / d, mode="nearest")
        pad = ss(-25, -12, self.z) * (1 - ss(9, 30, self.z))
        self.grade = g + (-.08 - g) * pad                   # per metre of run, not of z
        y = np.cumsum(self.grade * d * self.sec)
        self.y = y - np.interp(0, self.z, y)
        gain, most = ln.get("bank", [9.0, .3])
        self.tilt = np.clip(gain * self.curv, -most, most)
        bh, bw = ln.get("berm", [3.0, 6.0])                 # the wall round the outside of a bend: height, width
        self.bw = float(bw)
        self.berm = ndi.gaussian_filter1d(bh * ss(1 / 220, 1 / 55, np.abs(self.curv)), 10 / d)
        self.side = np.clip(ndi.gaussian_filter1d(self.curv, 8 / d) * 250, -1, 1)
        walls = np.zeros(len(self.z))
        for w in cfg.get("walls", []):
            walls = np.where((self.z > w["z0"] - 10) & (self.z < w["z1"] + 10), np.maximum(walls, w["w"]), walls)
        core = self.hwp + 1.5 + np.maximum(walls, self.bw * ss(.3, 1.2, self.berm))
        self.core = ndi.gaussian_filter1d(ndi.maximum_filter1d(core, 31), 8 / d)

    def at(self, a, z):
        return np.interp(z, self.z, a)

    def xcf(self, z):
        return np.interp(z, self.z, self.xc)

    def point(self, z, u):
        """World x, z of a spot u metres right of the line, square to it."""
        d1 = self.at(self.d1, z)
        n = np.sqrt(1 + d1 ** 2)
        return self.xcf(z) + u / n, z - u * d1 / n


def make_gates(cfg, L, rails, kickers):
    """At the widest point of each bend, on the way out and on the way in; a few on the straights. None on a jump."""
    ln, zf = cfg["line"], L.zf
    jumps = [k["z"] for k in kickers if k["h"] >= P.BIG]
    last = float(zf - 14)

    def ok(z):
        if not 45 <= z <= last - 22 or any(-22 < z - l < 68 for l in jumps):
            return False
        x = L.xcf(z)
        for r in rails:
            if r["z0"] - 8 < z < r["z1"] + 4:
                t = np.clip((z - r["z0"]) / (r["z1"] - r["z0"]), 0, 1)
                a, b = L.xcf(r["z0"]) + r["dx0"], L.xcf(r["z1"]) + r["dx1"]
                if abs(a + (b - a) * t - x) < 2.0:
                    return False
        return True

    want = []                                        # (rank, z): apexes first, then exits, entries, straights
    for (z0, x0), (z1, x1) in zip(L.pts, L.pts[1:]):
        if abs(x1 - x0) > 6:
            want += [(0, z0), (0, z1), (1, z0 + .34 * (z1 - z0)), (2, z0 + .68 * (z1 - z0))]
        else:
            want += [(3, float(q)) for q in np.arange(z0, z1, 45.0)]
    most, gap = int(ln.get("gates", 52)), float(ln.get("gate_gap", 27))
    zs = []
    for rank, z in sorted(want):
        near = [c for c in (z, z - 6, z + 6) if ok(c)]
        if near and all(abs(near[0] - o) >= gap for o in zs) and len(zs) < most - 1:
            zs.append(float(near[0]))
    zs = sorted(zs) + [last]
    out = []
    for i, z in enumerate(zs):
        inside = 1.8 * float(np.clip(L.at(L.curv, z) * 40, -1, 1))
        out.append(dict(z=round(z, 1), dx=0.0 if i == len(zs) - 1 else round(inside, 2)))
    return out


# ------------------------------------------------------------------ switchbacks
class Zigzag(Line):
    """A road of legs across the hill: [line] legs = [x, ...] are the hairpins' outer points in turn. The path is straight
    legs at `angle` degrees off the fall line joined by arcs of `radius`, so it always gains a little down the hill and
    x stays a function of z, which is all the game needs."""

    def __init__(self, cfg):
        ln = cfg["line"]
        R, ds = float(ln.get("radius", 27.0)), .25
        angles = np.atleast_1d(np.array(ln.get("angle", 68.0), float))
        h = x = z = 0.0
        path = [(0.0, 0.0, 0.0)]

        def step():
            nonlocal x, z
            x, z = x + ds * np.sin(h), z + ds * np.cos(h)
            path.append((z, x, h))

        for _ in range(int(float(ln.get("start", 30.0)) / ds)):
            step()
        for i, target in enumerate(ln["legs"]):
            way, th = np.sign(target - x), np.radians(angles[i % len(angles)])
            while way * (target - x) > R * (1 - np.cos(max(0.0, way * h))):
                if way * h < th:
                    h += way * ds / R
                step()
        while abs(h) > ds / R:
            h -= np.sign(h) * ds / R
            step()
        h = 0.0
        for _ in range(int(float(ln.get("run_in", 170.0)) / ds)):
            step()
        pz, px, ph = np.array(path).T
        self.zf = float(round(pz[-1]))
        B.NEAR["nz"], B.LN = 1401, 5900
        B.size_for(self.zf, {})
        self.z = B.ZL
        d = B.LDZ
        self.pz, self.px, self.ph = pz, px, ph
        self.ps = np.arange(len(pz)) * ds
        self.pts = np.array([[0, 0]] + [[0, v] for v in ln["legs"]], float)
        self.xc = ndi.gaussian_filter1d(np.interp(self.z, pz, px), 1.5 / d, mode="nearest")
        self.d1 = np.gradient(self.xc, d)
        self.sec = np.sqrt(1 + self.d1 ** 2)
        d2 = ndi.gaussian_filter1d(np.gradient(self.d1, d), 2 / d)
        self.curv = d2 / self.sec ** 3
        # half width along the road: it comes and goes, and opens for the hairpins
        lo, hi = ln.get("width", [9.0, 14.0])
        noise = Noise(int(cfg.get("seed", 30)) + 5)
        k = np.gradient(ph, ds)
        hwp = .5 * (lo + hi) + .5 * (hi - lo) * np.clip(1.7 * noise(self.ps / 130.0, 0 * self.ps + 3), -1, 1)
        pin = ndi.gaussian_filter1d(ndi.maximum_filter1d((np.abs(k) > .5 / R).astype(float), int(30 / ds)), 12 / ds)
        hwp = hwp + pin * np.maximum(0, 13.0 - hwp)
        self.hwp = np.interp(self.z, pz, hwp)
        edge = []
        for side in (1, -1):
            ex, ez = px + side * hwp * np.cos(ph), pz - side * hwp * np.sin(ph)
            o = np.argsort(ez, kind="stable")
            edge.append(np.interp(self.z, ez[o], ex[o]))
        self.hw = ndi.gaussian_filter1d(np.maximum((edge[0] - edge[1]) / 2, self.hwp), 1.5 / d)
        g = -float(ln.get("grade", .27)) + .025 * noise(self.ps / 170.0, 0 * self.ps + 40) + .03 * pin
        g = np.where(self.ps < 18, -.08, g)
        g = ndi.gaussian_filter1d(g, 9 / ds)
        py = np.cumsum(g * ds)
        self.py = py - py[0]
        self.grade = np.interp(self.z, pz, g)
        self.y = np.interp(self.z, pz, self.py)
        below = self.z < 0
        self.y[below] = -.08 * self.z[below]
        above = self.z > pz[-1]
        self.y[above] = self.py[-1] + g[-1] * (self.z[above] - pz[-1])
        gain, most = ln.get("bank", [8.0, .25])
        self.tilt = np.clip(gain * self.curv, -most, most)
        bh, bw = ln.get("berm", [4.5, 7.0])
        self.bw = float(bw)
        self.berm = ndi.gaussian_filter1d(bh * ss(1 / 200, 1 / 45, np.abs(self.curv)), 4 / d)
        self.side = np.clip(ndi.gaussian_filter1d(self.curv, 3 / d) * 200, -1, 1)
        self.core = ndi.gaussian_filter1d(ndi.maximum_filter1d(self.hwp + 1.5 + self.bw * ss(.3, 1.2, self.berm), 21), 6 / d)
        # hairpins: where the road swings from one way across the hill to the other
        way, self.pins, last = 0, [], 0
        for i, a in enumerate(ph):
            now = 1 if a > .96 else -1 if a < -.96 else 0
            if now and now != way:
                if way:
                    j = last + int(np.argmin(np.abs(ph[last:i])))
                    self.pins.append(j)
                way = now
            if now:
                last = i

    def at_s(self, z):
        return np.interp(z, self.pz, self.ps)

    def z_s(self, s):
        return np.interp(s, self.ps, self.pz)

    def straights(self):
        """(s from, s to) of every straight, longest first."""
        flat = np.abs(np.gradient(self.ph, .25)) < 1e-3
        flat &= (self.ps > 60) & (self.ps < self.ps[-1] - 60)
        lab, n = ndi.label(flat)
        out = [(float(self.ps[lab == i][0]), float(self.ps[lab == i][-1])) for i in range(1, n + 1)]
        return sorted(out, key=lambda q: q[0] - q[1])


def zig_furniture(cfg, L):
    """Jumps and rails go on the longest legs, spread down the run."""
    ln = cfg["line"]
    hs, nr = ln.get("kickers", []), int(ln.get("rails", 2))
    runs = L.straights()
    jump = sorted([q for q in runs if q[1] - q[0] >= 120][:len(hs)])
    kickers = [dict(z=round(float(L.z_s(a + .5 * (b - a) - 10)), 1), dx=0.0, h=h, L=int(9 + 2 * h), hw=3.2)
               for (a, b), h in zip(jump, hs)]
    rails = []
    for i, (a, b) in enumerate(sorted([q for q in runs if q not in jump and q[1] - q[0] >= 90][:nr])):
        z0, z1 = float(L.z_s(a + 30)), float(L.z_s(a + 62))
        side = 3.5 if i % 2 else -3.5
        rails.append(dict(type=ln.get("rail", "log"), w=.6, z0=round(z0, 1), h0=.32, z1=round(z1, 1), h1=.32,
                          dx0=round(side * float(L.at(L.sec, z0)), 2), dx1=round(side * float(L.at(L.sec, z1)), 2)))
    return rails, [], kickers


def zig_gates(L, kickers):
    """Every hairpin's apex, and the legs shared out evenly between them, by distance ridden. None on a jump."""
    total = L.ps[-1]
    marks = [45.0] + [float(L.ps[j]) for j in L.pins] + [float(total - 16)]
    step = 55.0
    while True:
        s = []
        for a, b in zip(marks, marks[1:]):
            n = max(1, int(np.ceil((b - a) / step - .15)))
            s += [a + (b - a) * i / n for i in range(n)]
        s.append(marks[-1])
        for k in kickers:
            sk = float(L.at_s(k["z"]))
            out = []                       # one that falls on the jump moves to its near side
            for q in s:
                if -22 < q - sk < 62:
                    q = sk - 22 if q - sk < 20 else sk + 62
                if not out or q - out[-1] > 25:
                    out.append(q)
            s = out
        if len(s) <= 59:
            break
        step *= 1.03
    return [dict(z=round(float(L.z_s(q)), 1), dx=0.0) for q in s]


def zig_bench(cfg, L, snow, off_y, xr, zr):
    """Cut the road into the face leg by leg: level across (square to the road), banked and walled round the hairpins,
    cut bank above, drop below. Where two legs both reach a spot the nearer one has it."""
    num = np.zeros(snow.shape, np.float64)
    den = np.zeros(snow.shape, np.float64)
    most = np.zeros(snow.shape, np.float32)
    wnz, wnx = snow.shape
    ends = [0] + L.pins + [len(L.ps) - 1]
    ext = 45 * 4
    for n, (i0, i1) in enumerate(zip(ends, ends[1:])):
        i = np.arange(max(0, i0 - ext), min(len(L.ps), i1 + ext + 1), 3)
        px, pz = L.px[i], L.pz[i]
        if n == 0:
            q = np.arange(-80.0, 0, .75)
            px, pz = np.concatenate((0 * q, px)), np.concatenate((q, pz))
        if n == len(ends) - 2:
            q = np.arange(.75, 300.0, .75)
            px, pz = np.concatenate((px, px[-1] + 0 * q)), np.concatenate((pz, pz[-1] + q))
        x0, x1 = np.searchsorted(xr, [px.min() - 75, px.max() + 75])
        z0, z1 = np.searchsorted(zr, [pz.min() - 75, pz.max() + 75])
        X, Z = np.meshgrid(xr[x0:x1], zr[z0:z1])
        tree = cKDTree(np.stack((px, pz), 1))
        dist, k = tree.query(np.stack((X.ravel(), Z.ravel()), 1), workers=-1, distance_upper_bound=75)
        ok = np.isfinite(dist)
        dist = np.where(ok, dist, 1e4).reshape(X.shape)
        k = np.minimum(k, len(px) - 1).reshape(X.shape)
        zn = pz[k]
        d1 = L.at(L.d1, zn)
        u = ((X - L.xcf(zn)) - (Z - zn) * d1) / np.sqrt(1 + d1 ** 2)
        core, hwp = L.at(L.core, zn), L.at(L.hwp, zn)
        side = L.at(L.side, zn)
        h = np.interp(zn, L.z, L.y) + off_y - L.at(L.tilt, zn) * np.clip(u, -core, core)
        outside = ss(-3.0, 5.0, -u * np.sign(side)) * np.abs(side)
        h += L.at(L.berm, zn) * np.clip((np.abs(u) - hwp + 1.5) / L.bw, 0, 1) ** 1.7 * outside
        cut = snow[z0:z1, x0:x1]
        width = np.clip(float(cfg["line"].get("shoulder", 1.6)) * np.abs(h - cut), 8, 42)
        # a leg's cut-off ends must not claim the road beyond them: the next leg has that
        a = (1 - ss(core, core + width, dist)).astype(np.float32)
        a[((k == 0) & (n > 0)) | ((k == len(px) - 1) & (n < len(ends) - 2))] = 0
        w = a / (np.maximum(dist - core, 0) + .7) ** 2
        num[z0:z1, x0:x1] += w * h
        den[z0:z1, x0:x1] += w
        most[z0:z1, x0:x1] = np.maximum(most[z0:z1, x0:x1], a)
    d = np.where(den > 0, num / np.maximum(den, 1e-12) - snow, 0) * most
    return (snow + ndi.gaussian_filter(d.astype(np.float32), 1.1)).astype(np.float32)


def validate_zig(r):
    L, near, rails, kickers, gates, trees = (r[k] for k in ("L", "near", "rails", "kickers", "gates", "trees"))
    zf = L.zf
    nd = near.astype(np.float64)
    H = lambda x, z: P.height(nd, x, z)
    z = L.z_s(np.arange(0, L.ps[-1], 1.0))               # every metre ridden
    x = L.xcf(z)
    y = H(x, z)
    g4 = (y[4:] - y[:-4]) / 4
    curv = np.abs(L.at(L.curv, z))
    heading = np.degrees(np.arctan(np.abs(L.at(L.d1, z))))
    land, jumpy = -9.0, np.zeros(len(z), bool)
    for k in kickers:
        sk = float(L.at_s(k["z"]))
        jumpy |= (np.arange(len(z)) > sk - 30) & (np.arange(len(z)) < sk + 45)
        a, b = L.z_s(sk + 1), L.z_s(sk + 45)
        land = max(land, float((H(L.xcf(b), b) - H(L.xcf(a), a)) / 44))
    U = np.linspace(-.7, .7, 9)[None, :] * L.at(L.hwp, z)[:, None]
    zz = z[:, None] + 0 * U
    ax, az = L.point(zz, U + 1)
    bx, bz = L.point(zz, U - 1)
    cross = np.abs(H(ax, az) - H(bx, bz)) / 2
    flat = (ndi.maximum_filter1d(curv, 41) < .004) & ~jumpy & (z > 30)
    cr = float(np.percentile(cross[flat], 99))
    gs = L.at_s(np.array([g["z"] for g in gates]))
    spacing = np.diff(gs)
    flying = sum(-14 < g - float(L.at_s(k["z"])) < 60 for g in gs for k in kickers)
    # how near two different parts of the road come
    p = np.stack((L.px[::8], L.pz[::8]), 1)
    s = L.ps[::8]
    apart = min((float(np.hypot(*(p[j] - p[i]))) for i, lst in enumerate(cKDTree(p).query_ball_point(p, 60))
                 for j in lst if abs(s[j] - s[i]) > 160), default=60.0)
    tx, tz = trees[:, 0].astype(float), trees[:, 1].astype(float)
    q = (tz > -30) & (tz < zf + 100)
    d_, n_ = r["near_of"](tx[q], tz[q]) if len(tx) else (tx, tz)
    inside = int((d_ < L.at(L.hwp, n_) + 1.5).sum())
    rmin = float(1 / max(1e-9, curv.max()))
    mean = float((y[-1] - y[0]) / len(z))
    c = [("z of finish (m)", zf, "380..7000", 380 <= zf <= 7000),
         ("length ridden (m)", float(L.ps[-1]), "3500..6500", 3500 <= L.ps[-1] <= 6500),
         ("hairpins turning more than 110 deg", len(L.pins), ">= 8", len(L.pins) >= 8),
         ("max |xc| (m)", float(np.abs(x).max()), "<= 250", np.abs(x).max() <= 250),
         ("max heading off the fall line (deg)", float(heading.max()), "<= 73", heading.max() <= 73),
         ("tightest bend radius (m)", rmin, ">= 20", rmin >= 20),
         ("nearest two legs come (m)", apart, ">= 40", apart >= 40),
         ("half width square to the road (m)", f"{L.hwp.min():.1f}..{L.hwp.max():.1f}", "8..16", L.hwp.min() >= 8 and L.hwp.max() <= 16),
         ("grade along the road over 4 m, after 40 m", f"{g4[40:].min():.2f}..{g4[40:].max():.2f}", "-0.45..-0.12", g4[40:].min() >= -.45 and g4[40:].max() <= -.12),
         ("mean grade along the road", mean, "-0.31..-0.23", -.31 <= mean <= -.23),
         ("cross slope on straights, 99th percentile", cr, "< 0.15", cr < .15),
         ("flattest landing of a jump", land if land > -9 else "none", "<= -0.22", land <= -.22),
         ("gates", len(gates), "30..60", 30 <= len(gates) <= 60),
         ("gate spacing ridden (m)", f"{np.median(spacing):.0f} median, {spacing.max():.0f} most", "<= 180", spacing.max() <= 180),
         ("gates in the air or on a landing", flying, "0", flying == 0),
         ("trees in the corridor", inside, "0", inside == 0),
         ("trees", len(trees), f"<= {B.tree_cap(zf)}", len(trees) <= B.tree_cap(zf))]
    stats = dict(length_m=round(float(L.ps[-1])), drop_m=round(float(y[0] - y[-1])), kickers=len(kickers), grindables=len(rails),
                 gates=len(gates), hairpins=len(L.pins), tightest_radius_m=round(rmin), max_heading_deg=round(float(heading.max())),
                 fails=[n for n, _, _, good in c if not good])
    return c, stats


# ------------------------------------------------------------------ bake
def bake(cfg, tdir, odir):
    seed = int(cfg.get("seed", 30))
    rng = np.random.default_rng(seed)
    os.makedirs(odir, exist_ok=True)
    cid, ln, wh = cfg["id"], cfg["line"], cfg["where"]
    zig = "legs" in ln
    L = Zigzag(cfg) if zig else Line(cfg)
    zf, xc = L.zf, L.xc
    G = Globe(tdir, cfg.get("source", {}).get("tiles", "Copernicus_DSM_COG_10_*.tif"), wh["lat"], wh["lon"], wh["heading"])
    NEAR, FAR, LDZ = B.NEAR, B.FAR, B.LDZ
    near_end = B.near_end()

    n = FAR["n"]
    fx = FAR["x0"] + FAR["cell"] * np.arange(n)
    fz = FAR["z0"] + FAR["cell"] * np.arange(n)
    far = G(*np.meshgrid(fx, fz)).astype(np.float32)

    # ---- regrade: the mountain under the run is moved to fall as the design does, the same right across
    zz = np.arange(-1200.0, near_end + 1, 4.0)
    across = 210 if zig else 90
    X, Z = np.meshgrid(np.arange(-across, across + 1, 15), zz)
    R = ndi.gaussian_filter1d(np.median(G(X, Z), axis=1), 30 / 4, mode="nearest")
    run = (zz >= 0) & (zz <= zf)
    off_y = float(np.median((R - L.at(L.y, zz))[run]))
    real_grade = float((np.interp(zf, zz, R) - np.interp(0, zz, R)) / zf)
    face = L.at(L.y, zz)
    if zig:                        # the face falls steadily; the road's steps on legs and hairpins are cut into it
        face = ndi.gaussian_filter1d(face, 100 / 4, mode="nearest")
    D = face + off_y - R
    D = np.where(zz > zf + 130, np.interp(zf + 130, zz, D), D)
    D = np.where(zz < -200, np.interp(-200, zz, D), D)
    D = ndi.gaussian_filter1d(D, 70 / 4, mode="nearest")
    print(f"regrade: real grade along the heading {real_grade:.2f} per z, design {L.at(L.y, zf) / zf:.2f}; "
          f"mountain moved {D[run].min():.0f} .. {D[run].max():.0f} m")
    delta = B.shift_of(zz, D, zf)
    far += delta(*np.meshgrid(fx, fz))

    # ---- 1 m work grid
    wx0, wz0, wnx, wnz = NEAR["x0"], NEAR["z0"], 2 * NEAR["nx"] - 1, 2 * NEAR["nz"] - 1
    xr, zr = wx0 + np.arange(wnx), wz0 + np.arange(wnz)
    WX, WZ = np.meshgrid(xr.astype(np.float32), zr.astype(np.float32))
    ground = G(WX, WZ).astype(np.float32)
    detail = invent(cfg, ground, WX, WZ, seed)
    ground += delta(WX, WZ)
    snow = ground + ndi.gaussian_filter(detail, 1.0)
    far_w = B.sample(far, WX, WZ, FAR["x0"], FAR["z0"], FAR["cell"]).astype(np.float32)
    smooth9 = ndi.gaussian_filter(snow, 9)

    # ---- the run: the designed height, then rejoin the mountain below the finish
    yd = L.y + off_y
    y0 = B.sample(smooth9.astype(np.float64), xc, L.z, wx0, wz0, 1.0)
    g0 = np.gradient(y0, LDZ)
    i1 = int(np.searchsorted(L.z, zf + 130))
    prev = (yd[i1] - yd[i1 - 1]) / LDZ
    for i in range(i1 + 1, len(L.z)):
        want = np.clip(g0[i] - .03 * (yd[i - 1] - y0[i]), -.6, -.04)
        prev = min(max(want, prev - LDZ / 60), prev + LDZ / 60)
        yd[i] = yd[i - 1] + prev * LDZ

    pz = L.z[(L.z > -350) & (L.z < zf + 550)]
    tree = cKDTree(np.stack((L.xcf(pz), pz), 1))
    if zig:
        surf = zig_bench(cfg, L, snow, off_y, xr, zr)
        del detail, smooth9
    else:
        # ---- every spot near the line knows its nearest point on it: level and bank are square to the run, not to the hill
        sel = (np.abs(WX - L.xcf(zr)[:, None]) < 230) & (WZ > -170) & (WZ < zf + 360)
        px, qz = WX[sel].astype(float), WZ[sel].astype(float)
        dist, idx = tree.query(np.stack((px, qz), 1), workers=-1)
        zn = pz[idx]
        d1 = L.at(L.d1, zn)
        u = ((px - L.xcf(zn)) - (qz - zn) * d1) / np.sqrt(1 + d1 ** 2)
        core = L.at(L.core, zn)
        k = 1 - ss(core, core + 22, dist)
        here = np.interp(qz, L.z, yd)
        des = here + (np.interp(zn, L.z, yd) - here) * k - L.at(L.tilt, zn) * np.clip(u, -core, core) * k
        hwp = L.at(L.hwp, zn)
        side = L.at(L.side, zn)
        outside = ss(-3.0, 5.0, -u * np.sign(side)) * np.abs(side)
        wall = L.at(L.berm, zn) * np.clip((np.abs(u) - hwp + 1.5) / L.bw, 0, 1) ** 1.7 * outside
        for w in cfg.get("walls", []):
            along = ss(w["z0"], w["z0"] + w.get("ease", 25), zn) * (1 - ss(w["z1"] - w.get("ease", 25), w["z1"], zn))
            wall = np.maximum(wall, w["h"] * np.clip((np.abs(u) - hwp + 1.0) / w["w"], 0, 1) ** 1.7 * along)
        des += wall
        design = np.repeat(np.interp(zr, L.z, yd).astype(np.float32)[:, None], wnx, 1)
        design[sel] = des
        design = ndi.gaussian_filter(design, 1.6)
        design += .05 * np.clip(snow - smooth9, -1.5, 1.5)
        D2 = np.full((wnz, wnx), 1e4, np.float32)
        D2[sel] = dist
        C2 = np.zeros((wnz, wnx), np.float32)
        C2[sel] = core
        step = ndi.gaussian_filter(np.where(sel, np.abs(design - snow), 0).astype(np.float32)[::4, ::4], 4)
        step = ndi.zoom(step, 4, order=1)
        step = np.pad(step, ((0, max(0, wnz - step.shape[0])), (0, max(0, wnx - step.shape[1]))), mode="edge")[:wnz, :wnx]
        width = np.clip(float(ln.get("shoulder", 2.8)) * step, 18, 75)
        on_run = (ss(-150, -60, zr) * (1 - ss(zf + 200, zf + 340, zr)))[:, None]
        w = ((1 - ss(C2, C2 + width, D2)) * on_run).astype(np.float32)
        surf = snow + w * (design - snow)
        del design, w, width, step, detail, smooth9, D2, C2, sel

    bd = np.minimum(np.minimum(WX - wx0, wx0 + wnx - 1 - WX), np.minimum(WZ - wz0, wz0 + wnz - 1 - WZ))
    surf = (far_w + (surf - far_w) * ss(0, 140, bd)).astype(np.float32)
    surf = ndi.gaussian_filter(surf, .7)
    ref = float(B.sample(surf, np.array([0.]), np.array([0.]), wx0, wz0, 1.0)[0])
    near = surf[::2, ::2] - ref
    far_rel = far - ref
    assert near.shape == (NEAR["nz"], NEAR["nx"])
    nd = near.astype(np.float64)

    def H(x, z):
        return P.height(nd, x, z)

    if zig:                                             # legs run across: the road's own points, evenly spaced
        nz_ = np.concatenate((np.arange(-200.0, 0, .5), L.pz[::2], zf + np.arange(1.0, 500)))
        tree = cKDTree(np.stack((L.xcf(nz_), nz_), 1))
        pz = nz_

    def near_of(x, z):
        """Distance from the line, square to it, and the z of the nearest point of it."""
        d, i = tree.query(np.stack((x, z), 1), workers=-1)
        return d, pz[i]

    def perp(x, z):
        return near_of(x, z)[0]

    if zig:
        rails, houses, kickers = zig_furniture(cfg, L)
        gates = zig_gates(L, kickers)
    else:
        rails, houses, kickers = P.furnish(cfg, L, H)
        gates = make_gates(cfg, L, rails, kickers)

    # ---- trees: a wood below the tree line, thinning as it nears it, with clearings, gone from the steepest ground
    tc = cfg.get("trees", {})
    treeline = float(cfg["snow"]["treeline"])
    gap = float(tc.get("spacing", 6.5))
    TX, TZ = np.meshgrid(np.arange(-480.0, 481, gap), np.arange(-350.0, min(near_end - 20, zf + 650), gap))
    tx = (TX + rng.uniform(-.45, .45, TX.shape) * gap).ravel()
    tz = (TZ + rng.uniform(-.45, .45, TZ.shape) * gap).ravel()
    soft = ndi.gaussian_filter(surf, 4)
    gz_, gx_ = np.gradient(soft)
    alt = B.sample(soft, tx, tz, wx0, wz0, 1.0)
    steep = B.sample(np.hypot(gx_, gz_).astype(np.float32), tx, tz, wx0, wz0, 1.0)
    del gz_, gx_
    size = float(tc.get("clearing", 90.0))
    nz_ = Noise(seed + 77)
    wood = ss(-.35, .25, nz_(tx / size, tz / size) + float(tc.get("cover", .25)))
    p = float(tc.get("density", .5)) * wood * (1 - ss(treeline - 130, treeline, alt + 35 * nz_(tx / 40 + 9, tz / 40)))
    p *= (1 - ss(.75, 1.05, steep)) * ss(2, 8, alt)
    keep = rng.random(len(tx)) < p
    tx, tz, alt = tx[keep], tz[keep], alt[keep]
    lo, hi = tc.get("height", [6.0, 14.0])
    Th = rng.uniform(lo, hi, len(tx)) * (1 - .4 * ss(treeline - 150, treeline, alt))
    lat, tn = near_of(tx, tz)
    if not zig:
        tn = tz
    clear = L.at(L.hwp, tn) + 2.5 + L.bw * .7 * ss(.3, 1.2, L.at(L.berm, tn))
    for w_ in cfg.get("walls", []):
        clear = np.where((tz > w_["z0"]) & (tz < w_["z1"]), np.maximum(clear, L.at(L.hwp, tz) + w_["w"] * .7), clear)
    on = (tz > -30) & (tz < zf + 140)
    bad = (on & (lat < clear)) | (np.abs(tx - L.xcf(tz)) < L.at(L.hw, tz) * (1.05 if zig else .8))
    for r in rails:
        for t in np.linspace(0, 1, 12):
            z = r["z0"] + (r["z1"] - r["z0"] + 25) * t
            x = L.xcf(r["z0"]) + r["dx0"] + (r["dx1"] - r["dx0"]) * min(1, t * 1.6) + L.xcf(z) - L.xcf(r["z0"])
            bad |= np.hypot(tx - x, tz - z) < 4.5
    for h in houses:
        bad |= np.hypot(tx - (L.xcf(h["z"]) + h["dx"]), tz - h["z"]) < np.hypot(h["w"], h["d"]) / 2 + 3
    for kk in kickers:
        if kk["h"] >= P.BIG:
            bad |= (np.hypot(tx - L.xcf(kk["z"]), tz - kk["z"]) < 60 if zig else (tz > kk["z"] - 25) & (tz < kk["z"] + 70)) & (lat < clear + 4)
    tx, tz, Th, lat = tx[~bad], tz[~bad], Th[~bad], lat[~bad]
    if len(tx) > B.tree_cap(zf):
        pick = np.argsort(lat, kind="stable")[:B.tree_cap(zf)]
        tx, tz, Th = tx[pick], tz[pick], Th[pick]
    o = np.argsort(tz, kind="stable")
    trees = np.stack((tx[o], tz[o], Th[o]), 1).astype(np.float32).reshape(-1, 3)

    # ---- boulders on the steeper ground and the odd one elsewhere, never on the run
    amount = float(cfg.get("terrain", {}).get("rocks", 1.0))
    RX, RZ = np.meshgrid(np.arange(-300.0, 301, 11), np.arange(-100.0, zf + 400, 11))
    rx = (RX + rng.uniform(-5, 5, RX.shape)).ravel()
    rz = (RZ + rng.uniform(-5, 5, RZ.shape)).ravel()
    rs = np.hypot(*[B.sample(g.astype(np.float32), rx, rz, wx0, wz0, 1.0) for g in np.gradient(soft)])
    keep = rng.random(len(rx)) < amount * (.01 + .25 * ss(.55, 1.0, rs))
    d_, n_ = near_of(rx, rz)
    keep &= (d_ > L.at(L.core, n_ if zig else rz) + 6) & (np.abs(rx - L.xcf(rz)) > L.at(L.hw, rz) + 4) & (B.sample(soft, rx, rz, wx0, wz0, 1.0) > 8)
    rx, rz = rx[keep], rz[keep]
    if len(rx) > 1200:
        pick = np.argsort(perp(rx, rz), kind="stable")[:1200]
        rx, rz = rx[pick], rz[pick]
    o = np.argsort(rz, kind="stable")
    rocks = np.stack((rx[o], rz[o], rng.uniform(.5, 2.3, len(rx))[o]), 1).astype(np.float32).reshape(-1, 3)

    # ---- bare rock on the far mountains, as bake_course.py does it
    rel_tree = treeline - ref
    rib = far_rel - ndi.gaussian_filter(far_rel, 3.2)
    gzf, gxf = np.gradient(ndi.gaussian_filter(far_rel, 1.0), FAR["cell"])

    def speck(freq, s):
        g = np.random.default_rng(s).uniform(-1, 1, (int(n * freq) + 4,) * 2).astype(np.float32)
        ij = np.arange(n) * freq
        return ndi.map_coordinates(g, np.meshgrid(ij, ij, indexing="ij"), order=3, mode="nearest") * 1.3

    m = np.hypot(gxf, gzf) + .009 * rib + .20 * speck(.11, 314) + .13 * speck(.31, 315) + .28 * speck(.021, 317)
    pool = m.ravel()[::37][(far.ravel()[::37] > 5) & (far_rel.ravel()[::37] > rel_tree)]
    th = max(.45, float(np.quantile(pool, .66))) if len(pool) else .7
    cliff = (ss(th - .17, th + .17, m) * (far > 5) * 255 + .5).astype(np.uint8)
    del rib, gzf, gxf, m

    # ---- write
    def quant(a):
        lo, hi = float(np.floor(a.min())), float(np.ceil(a.max()))
        lo, step = float(np.float32(lo)), float(np.float32((hi - lo) / 65535.0))
        return lo, step, np.clip(np.rint((a.astype(np.float64) - lo) / step), 0, 65535).astype("<u2")

    nlo, nstep, nq = quant(near)
    flo, fstep, fq = quant(far_rel)
    with open(os.path.join(odir, f"{cid}.dhc"), "wb") as f:
        f.write(b"DHC1")
        f.write(struct.pack("<3f2i2f", NEAR["x0"], NEAR["z0"], NEAR["cell"], NEAR["nx"], NEAR["nz"], nlo, nstep))
        f.write(nq.tobytes())
        f.write(struct.pack("<i3f2f", n, FAR["x0"], FAR["z0"], FAR["cell"], flo, fstep))
        f.write(fq.tobytes())
        f.write(cliff.tobytes())
        f.write(struct.pack("<i", B.LN))
        f.write(xc.astype("<f4").tobytes())
        f.write(L.hw.astype("<f4").tobytes())
        for arr in (trees, rocks):
            f.write(struct.pack("<i", len(arr)))
            f.write(arr.astype("<f4").tobytes())

    rel = lambda v: round(float((v - wh["heading"] + 180) % 360 - 180), 1)     # compass bearing -> off the run's heading
    fxx, fzz = np.meshgrid(fx, fz)
    river = round(float(np.percentile(far_rel[np.hypot(fxx, fzz - zf) < 4500], 2.0)))
    lt = cfg["light"]
    credits = cfg["credits"]["lines"]
    lines = [f"# {cfg['name']}: written by make_world.py, do not edit by hand",
             f"id {cid}", f"name {cfg['name']}", f"place {cfg['place']}", f"level {cfg['level']}", f"mode {cfg.get('mode', 'race')}",
             f"finish {zf:.0f}", f"edition {cfg.get('edition', 0)}", f"sun {lt['sun'][0]} {rel(lt['sun'][1])}",
             f"sunfar {lt['sunfar'][0]} {rel(lt['sunfar'][1])}", f"light {lt.get('mood', 'day')}", f"river {river}",
             f"treeline {rel_tree:.0f}", f"fog {river + 1000}"] + (["zigzag 1"] if zig else [])
    lines += [f"gate {g['z']:.1f} {g['dx']:.2f}" for g in gates]
    lines += [f"kick {k['z']:.1f} {k['dx']:.1f} {k['h']} {k['L']} {k['hw']}" for k in kickers]
    lines += [f"rail {r['type']} {r['z0']:.1f} {r['dx0']:.2f} {r['h0']:.2f} {r['z1']:.1f} {r['dx1']:.2f} {r['h1']:.2f} {r['w']}"
              for r in rails]
    lines += [f"house {h['z']:.1f} {h['dx']:.1f} {h['yaw']} {h['w']} {h['d']} {h['h']}" for h in houses]
    if "crowd" in cfg:
        lines.append(f"crowd {cfg['crowd']}")
    lines += [f"credit {c}" for c in credits]
    with open(os.path.join(odir, f"{cid}.course"), "w") as f:
        f.write("\n".join(lines) + "\n")

    r = dict(cfg=cfg, L=L, near=near, trees=trees, gates=gates, kickers=kickers, rails=rails, perp=perp, near_of=near_of)
    checks, stats = validate_zig(r) if zig else validate(r)
    meta = dict(name=cfg["name"], mode=cfg.get("mode", "race"), level=cfg["level"], lat=wh["lat"], lon=wh["lon"],
                heading=wh["heading"], start_height=ref, z_finish=zf, gates=gates, kickers=kickers, rails=rails,
                stats=dict(stats, trees=len(trees), rocks=len(rocks)), attribution=credits)
    with open(os.path.join(odir, f"{cid}.json"), "w") as f:
        json.dump(meta, f, indent=1)
    print(cid, json.dumps(meta["stats"]))
    for name, val, lim, good in checks:
        v = f"{val:.3f}" if isinstance(val, float) else str(val)
        print(f"{name:46} {v:>16}  {lim:14} {'pass' if good else 'FAIL'}")
    return r


def validate(r):
    """The rules for winding maps. They are not bake_course.py's: the 70 m turn rule is what these break."""
    L, near, rails, kickers, gates, trees = (r[k] for k in ("L", "near", "rails", "kickers", "gates", "trees"))
    zf = L.zf
    nd = near.astype(np.float64)
    H = lambda x, z: P.height(nd, x, z)
    z = np.arange(0, zf + .1, 1.0)
    x = L.xcf(z)
    s = np.concatenate(([0], np.cumsum(np.hypot(1, np.diff(x)))))
    y = H(x, z)
    g4 = (y[4:] - y[:-4]) / (s[4:] - s[:-4])
    curv = np.abs(L.at(L.curv, z))
    heading = np.degrees(np.arctan(np.abs(L.at(L.d1, z))))
    jumps = [k for k in kickers if k["h"] >= P.BIG]
    near_jump = np.zeros(len(z), bool)
    bent, land = 0.0, -9.0
    for k in kickers:
        q = (z > k["z"] - 30) & (z < k["z"] + 45)
        near_jump |= q
        bent = max(bent, float(heading[q].max()))
        if k["h"] >= P.BIG:
            a = np.arange(k["z"] + 1, k["z"] + 45)
            yy = H(L.xcf(a) + k["dx"], a)
            land = max(land, float((yy[-1] - yy[0]) / (a[-1] - a[0])))
    # cross slope square to the run, away from bends and jumps
    U = np.linspace(-.7, .7, 9)[None, :] * L.at(L.hwp, z)[:, None]
    zz = z[:, None] + 0 * U
    ax, az = L.point(zz, U + 1)
    bx, bz = L.point(zz, U - 1)
    cross = np.abs(H(ax, az) - H(bx, bz)) / 2
    flat = (ndi.maximum_filter1d(curv, 41) < .004) & ~near_jump & (z > 30)
    cr = float(np.percentile(cross[flat], 99)) if flat.sum() > 5 else 0.0
    # longest stretch with no bend to speak of, jumps and their run-ins aside
    longest = run = 0.0
    for i in range(1, len(z)):
        run = run + (s[i] - s[i - 1]) if curv[i] < 1 / 200 and not near_jump[i] else 0.0
        longest = max(longest, run)
    gl = ndi.gaussian_filter1d(np.gradient(y) / np.gradient(s), 2)
    vr = float(10 / max(1e-9, np.abs(gl[10:] - gl[:-10])[40:].max()))
    gz = np.array([g["z"] for g in gates])
    flying = sum(-14 < g - k["z"] < 65 for g in gz for k in jumps)
    low, high = 9.0, 0.0
    for a in rails:
        t = np.linspace(0, 1, 40)
        q = a["z0"] + (a["z1"] - a["z0"]) * t
        xa, xb = L.xcf(a["z0"]) + a["dx0"], L.xcf(a["z1"]) + a["dx1"]
        ya, yb = H(xa, a["z0"]) + a["h0"], H(xb, a["z1"]) + a["h1"]
        cl = ya + (yb - ya) * t - H(xa + (xb - xa) * t, q)
        low, high = min(low, float(cl.min())), max(high, float(cl.max()))
    tx, tz = trees[:, 0].astype(float), trees[:, 1].astype(float)
    on = (tz > -25) & (tz < zf + 100)
    inside = int((r["perp"](tx[on], tz[on]) < L.at(L.hwp, tz[on]) + 1.5).sum())
    rmin = float(1 / max(1e-9, curv.max()))
    c = [("z of finish (m)", zf, "380..7000", 380 <= zf <= 7000),
         ("max |xc| (m)", float(np.abs(x).max()), "<= 180", np.abs(x).max() <= 180),
         ("max heading off the fall line (deg)", float(heading.max()), "<= 66", heading.max() <= 66),
         ("tightest bend radius (m)", rmin, ">= 25", rmin >= 25),
         ("longest straight outside jumps (m)", longest, "<= 90", longest <= 90),
         ("grade along the run over 4 m, after z 40", f"{g4[40:].min():.2f}..{g4[40:].max():.2f}", "-0.75..-0.05", g4[40:].min() >= -.75 and g4[40:].max() <= -.05),
         ("mean grade along the run", float((y[-1] - y[0]) / s[-1]), "-0.38..-0.24", -.38 <= (y[-1] - y[0]) / s[-1] <= -.24),
         ("min vertical radius over 10 m (m)", vr, ">= 40", vr >= 40),
         ("cross slope on straights, 99th percentile", cr, "< 0.15", cr < .15),
         ("steepest heading in a run-in or landing (deg)", bent, "<= 18", bent <= 18),
         ("flattest landing of a jump", land if land > -9 else "none", "<= -0.25", land <= -.245),
         ("gates", len(gates), "20..58", 20 <= len(gates) <= 58),
         ("gates in the air or on a landing", flying, "0", flying == 0),
         ("rail clearance over ground (m)", f"{low:.2f}..{high:.2f}" if rails else "none", "0.1..4.5", not rails or (low >= .1 and high <= 4.5)),
         ("trees in the corridor", inside, "0", inside == 0),
         ("trees", len(trees), f"<= {B.tree_cap(zf)}", len(trees) <= B.tree_cap(zf))]
    swings = np.abs(np.diff(L.pts[:, 1]))
    stats = dict(length_m=round(float(s[-1])), drop_m=round(float(y[0] - y[-1])), kickers=len(kickers), grindables=len(rails),
                 gates=len(gates), tightest_radius_m=round(rmin), max_heading_deg=round(float(heading.max())),
                 bends=int((swings > 6).sum()), fails=[n for n, _, _, good in c if not good])
    return c, stats


def render(r, out):
    import matplotlib
    matplotlib.use("Agg")
    import matplotlib.pyplot as plt
    from matplotlib.colors import LightSource
    os.makedirs(out, exist_ok=True)
    L, near, trees = r["L"], r["near"].astype(np.float64), r["trees"]
    zf = L.zf
    hs = LightSource(315, 35).hillshade(near, vert_exag=2, dx=2, dy=2)
    z = np.arange(-40, zf + 60, 1.0)
    if hasattr(L, "pins"):
        fig, a = plt.subplots(figsize=(8, 12), dpi=80)
        a.imshow(hs, cmap="gray", origin="lower", extent=[-1100, 1100, -500, B.near_end()])
        a.scatter(trees[::3, 0], trees[::3, 1], s=1, c="#1b6e33", linewidths=0)
        a.plot(L.px, L.pz, "b", lw=2)
        a.plot([L.xcf(g["z"]) for g in r["gates"]], [g["z"] for g in r["gates"]], "o", c="red", ms=3)
        a.plot([L.xcf(k["z"]) for k in r["kickers"]], [k["z"] for k in r["kickers"]], "s", c="yellow", ms=6)
        a.set_xlim(360, -360), a.set_ylim(zf + 60, -60)       # seen from above: the rider's right is the page's left
        a.set_aspect("equal")
        plt.tight_layout(), plt.savefig(f"{out}/plan.png"), plt.close()
        return
    fig, ax = plt.subplots(1, 2, figsize=(13, 13), dpi=90)
    for i, a in enumerate(ax):
        a.imshow(hs, cmap="gray", origin="lower", extent=[-1100, 1100, -500, B.near_end()])
        a.scatter(trees[:, 0], trees[:, 1], s=2, c="#1b6e33", linewidths=0)
        for o in (-1, 0, 1):
            a.plot(*L.point(z, o * L.at(L.hwp, z)), "b--" if o else "b", lw=.6)
        a.plot([L.xcf(g["z"]) + g["dx"] for g in r["gates"]], [g["z"] for g in r["gates"]], "o", c="red", ms=3)
        a.plot([L.xcf(k["z"]) for k in r["kickers"]], [k["z"] for k in r["kickers"]], "s", c="yellow", ms=6)
        a.set_xlim(-260, 260), a.set_ylim(i * zf / 2 - 30, (i + 1) * zf / 2 + 30), a.set_aspect("equal")
    plt.tight_layout(), plt.savefig(f"{out}/plan.png"), plt.close()


def probe(tdir, lat, lon, length):
    print("heading  grade  cross   (mean fall per metre over the run; choose a heading with grade near -0.4 and little cross slope)")
    for h in range(0, 360, 15):
        G = Globe(tdir, "Copernicus_DSM_COG_10_*.tif", lat, lon, h) if h == 0 else G
        G.th = np.radians(h)
        z = np.arange(0, length + 1, 20.0)
        mid = G(0 * z, z)
        cross = np.mean(G(100 + 0 * z, z) - G(-100 + 0 * z, z)) / 200
        print(f"{h:7d} {(mid[-1] - mid[0]) / length:6.2f} {cross:6.2f}")


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("config", nargs="*")
    ap.add_argument("--terrain", required=True, help="folder of Copernicus GLO-30 tiles")
    ap.add_argument("--out")
    ap.add_argument("--review")
    ap.add_argument("--probe", nargs=2, type=float, metavar=("LAT", "LON"))
    ap.add_argument("--length", type=float, default=2400.0)
    a = ap.parse_args()
    if a.probe:
        probe(a.terrain, a.probe[0], a.probe[1], a.length)
    for path in a.config:
        with open(path, "rb") as f:
            cfg = tomllib.load(f)
        r = bake(cfg, a.terrain, a.out)
        if a.review:
            render(r, os.path.join(a.review, cfg["id"]))


if __name__ == "__main__":
    main()
