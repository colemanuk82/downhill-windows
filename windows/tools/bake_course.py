#!/usr/bin/env python3
"""Bake a downhill course from real terrain data.

    python3 bake_course.py COURSE.toml --terrain DIR --out DIR

COURSE.toml (see windows/courses/src/bruson.toml) names the sources and everything specific to the place.
The script writes <id>.dhc (binary grids, line, trees, rocks), <id>.course (the text the game reads) and
<id>.json (metadata and statistics), then checks them against the course rules and prints a table.

Sources used for the Swiss courses, with the attribution that must travel with the data:
  swissALTI3D (0.5 m terrain) and swissSURFACE3D Raster (0.5 m surface), EPSG:2056, (c)swisstopo
  Copernicus GLO-30 DEM, EPSG:4326: produced using Copernicus WorldDEM-30 (c) DLR e.V. 2010-2014 and
  (c) Airbus Defence and Space GmbH 2014-2018 provided under COPERNICUS by the European Union and ESA;
  all rights reserved. The organisations in charge of the Copernicus programme by law or by delegation do not
  incur any liability for any use of the Copernicus WorldDEM-30.
Needs numpy, scipy, rasterio, pyproj (Python 3.11+ for tomllib).
"""
import argparse, glob, json, os, struct, tomllib
import numpy as np
import rasterio
from rasterio.merge import merge
from rasterio.warp import transform_bounds
from pyproj import Transformer
from scipy import ndimage as ndi

NEAR = dict(x0=-1100.0, z0=-500.0, cell=2.0, nx=1101, nz=1401)
FAR = dict(n=2048, x0=-19000.0, z0=-2000.0, cell=36000.0 / 2048)
LZ0, LDZ, LN = -160.0, 0.5, 5900
ZL = LZ0 + LDZ * np.arange(LN)
RULE = dict(grade=[-.66, -.19],     # steepest and flattest the groomed line may be
            landing=-.31,           # flattest landing for a kicker
            kick=1.0, turn=1.0,     # scale of kicker heights and of how far gates stand off the line
            air=45.0)               # predicted flight past a lip; longer on steep courses
GATES_N = (21, 24)


def size_for(zf, rules):
    """Runs up to 1.56 km use the original's sizes. Longer ones get more of everything along the run."""
    global LN, ZL, AIR, APART, GATES_N, PAD_END
    RULE.update(rules)
    AIR = float(RULE["air"])
    APART = AIR + SETTLE + 56
    PAD_END = 50 + 150 * max(0.0, -RULE["grade"][0] - .66)        # a steeper start needs longer to roll over
    if zf > 1560:
        NEAR["nz"] = int((zf + 1350) // 2) + 1
        LN = int(zf + 1340) * 2
        GATES_N = (min(48, int(zf / 72)), min(56, int(zf / 56)))    # the game takes 60 at most
    ZL = LZ0 + LDZ * np.arange(LN)


def near_end():
    return NEAR["z0"] + NEAR["cell"] * (NEAR["nz"] - 1)


def ss(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


class Frame:
    """Course frame: z along the chord start -> finish, x to the rider's right."""

    def __init__(self, start, finish):
        self.E0, self.N0 = start
        de, dn = finish[0] - start[0], finish[1] - start[1]
        self.theta = float(np.arctan2(de, dn))
        self.zf = float(round(np.hypot(de, dn)))

    def world(self, x, z):
        s, c = np.sin(self.theta), np.cos(self.theta)
        return self.E0 + z * s + x * c, self.N0 + z * c - x * s

    def local(self, E, N):
        s, c = np.sin(self.theta), np.cos(self.theta)
        de, dn = E - self.E0, N - self.N0
        return de * c - dn * s, de * s + dn * c


def sample(a, x, z, x0, z0, cell, order=1):
    return ndi.map_coordinates(a, [(z - z0) / cell, (x - x0) / cell], order=order, mode="nearest", prefilter=order > 1)


def tree_cap(zf):
    """Forest along twice the run needs twice the trees, or the far slopes of a long one stand bare."""
    return 45000 if zf <= 2800 else min(80000, int(45000 * zf / 2800))


# ------------------------------------------------------------------ input
class Raster:
    """1 m mosaic of projected tiles; row 0 = north, NaN where nothing."""

    def __init__(self, pattern, reduce, like=None):
        files = sorted(glob.glob(pattern))
        if not files:
            raise SystemExit(f"no files match {pattern}")
        if like is None:
            b = []
            for f in files:
                with rasterio.open(f) as d:
                    b.append(d.bounds)
            self.e0 = int(np.floor(min(v.left for v in b)))
            self.n1 = int(np.ceil(max(v.top for v in b)))
            w = int(np.ceil(max(v.right for v in b))) - self.e0
            h = self.n1 - int(np.floor(min(v.bottom for v in b)))
        else:
            self.e0, self.n1, (h, w) = like.e0, like.n1, like.a.shape
        self.a = np.full((h, w), np.nan, np.float32)
        for f in files:
            with rasterio.open(f) as d:
                k = max(1, int(round(1.0 / d.res[0])))
                v = d.read(1).astype(np.float32)
                if d.nodata is not None:
                    v[v == d.nodata] = np.nan
                rows, cols = v.shape[0] // k, v.shape[1] // k
                v = reduce(v[:rows * k, :cols * k].reshape(rows, k, cols, k), axis=(1, 3))
                r, c = int(round(self.n1 - d.bounds.top)), int(round(d.bounds.left - self.e0))
            r0, c0 = max(r, 0), max(c, 0)
            r1, c1 = min(r + rows, h), min(c + cols, w)
            if r1 > r0 and c1 > c0:
                self.a[r0:r1, c0:c1] = v[r0 - r:r1 - r, c0 - c:c1 - c]

    def __call__(self, E, N, a=None, order=1, cval=np.nan):
        return ndi.map_coordinates(self.a if a is None else a, [self.n1 - N - .5, E - self.e0 - .5],
                                   order=order, mode="constant", cval=cval)


class Coarse:
    """Any surround DEM, sampled with a cubic spline at projected coordinates."""

    def __init__(self, pattern, epsg, bounds):
        src = [rasterio.open(f) for f in sorted(glob.glob(pattern))]
        if not src:
            raise SystemExit(f"no files match {pattern}")
        crs = src[0].crs
        b = transform_bounds(f"EPSG:{epsg}", crs, *bounds, densify_pts=21)
        a, t = merge(src, bounds=(b[0] - .01, b[1] - .01, b[2] + .01, b[3] + .01))
        self.a = ndi.spline_filter(np.nan_to_num(a[0].astype(np.float32)), order=3, output=np.float32)
        self.t = t
        self.tr = Transformer.from_crs(epsg, crs, always_xy=True)

    def __call__(self, E, N):
        u, v = self.tr.transform(E, N)
        col, row = ~self.t * (u, v)
        return ndi.map_coordinates(self.a, [row - .5, col - .5], order=3, mode="nearest", prefilter=False)


# ------------------------------------------------------------------ line
def dp_path(S, z, X, sx0, sz0, cell):
    """Cheapest lateral path over S[z, x]: level across the corridor, always descending, gentle bends."""
    step = z[1] - z[0]
    D = np.array([-2, -1, 0, 1, 2])
    Z, XX = np.meshgrid(z, X, indexing="ij")
    off = np.arange(-12, 13, 4.0)
    h = sample(S, XX[..., None] + off, Z[..., None] + 0 * off, sx0, sz0, cell)
    cross = np.abs(np.diff(h, axis=-1)).mean(-1) / 4
    ctr = h[..., 3]
    node = cross + np.maximum(cross - .15, 0) * 4 + 2e-5 * np.abs(XX)
    nx, ix0, n = len(X), len(X) // 2, len(z) - 1
    dx = X[1] - X[0]
    C = np.full((nx, 5), 1e9)
    C[ix0, 2] = 0
    back = np.zeros((n + 1, nx, 5), np.int8)
    for i in range(1, n + 1):
        new = np.full((nx, 5), 1e9)
        for k, d in enumerate(D):
            src = np.arange(nx) - d
            ok = (src >= 0) & (src < nx)
            src = np.clip(src, 0, nx - 1)
            g = (ctr[i] - ctr[i - 1][src]) / np.hypot(step, d * dx)
            ec = np.maximum(g + .25, 0) * 6 + np.maximum(g + .14, 0) * 30 + np.maximum(-.6 - g, 0) * 5 + node[i]
            for k2, d2 in enumerate(D):
                if abs(d - d2) > 1:
                    continue
                v = np.where(ok, C[src, k2] + ec + .03 * (d - d2) ** 2 + .002 * d * d, 1e9)
                b = v < new[:, k]
                new[b, k] = v[b]
                back[i, b, k] = k2
        C = new
    x, k = ix0, int(np.argmin(C[ix0]))
    cost = C[x, k] / n
    path = np.zeros(n + 1)
    for i in range(n, -1, -1):
        path[i] = X[x]
        pk = back[i, x, k]
        x -= D[k]
        k = pk
    return cost, path, ctr, cross


def search_chord(cfg, dtm):
    """Try starts inside search_box and a fan of bearings; keep the chord whose best path rides best."""
    ln = cfg["line"]
    box, brg = ln["search_box"], ln.get("search_bearing", [0, 355])
    L = float(ln["length"])
    lo, hi = ln["drop"]
    f = np.nan_to_num(dtm.a, nan=0)[::4, ::4]
    f = ndi.gaussian_filter(f, 2)

    def H(E, N):
        return ndi.map_coordinates(f, [(dtm.n1 - N - 2) / 4, (E - dtm.e0 - 2) / 4], order=1, cval=0, mode="constant")

    z = np.linspace(0, L, int(L // 20) + 1)
    X = np.arange(-98, 99, 2.0)
    best = []
    for e in np.arange(box[0], box[2] + 1, 80.0):
        for n in np.arange(box[1], box[3] + 1, 80.0):
            for b in np.arange(brg[0], brg[1] + 1, 5.0):
                fin = (e + L * np.sin(np.radians(b)), n + L * np.cos(np.radians(b)))
                drop = H(np.array([e]), np.array([n]))[0] - H(np.array([fin[0]]), np.array([fin[1]]))[0]
                if not lo <= drop <= hi:
                    continue
                fr = Frame((e, n), fin)
                zz = np.arange(0, L + 1, 4.0)                       # S again on a 4 m lattice, as dp_path wants
                T = H(*fr.world(*np.meshgrid(np.arange(-112, 113, 4.0), zz)))
                cost, _, _, _ = dp_path(T, z, X, -112.0, 0.0, 4.0)
                if T.min() < 1:                                     # ran off the lidar
                    continue
                best.append((cost, (float(e), float(n)), (float(fin[0]), float(fin[1])), float(drop), float(b)))
    best.sort()
    if not best:
        raise SystemExit("line search found nothing: widen search_box or drop range")
    for c, s, e, d, b in best[:5]:
        print(f"candidate cost {c:.3f} start {s} finish {e} drop {d:.0f} bearing {b:.0f}")
    return best[0][1], best[0][2]


def find_line(S, sx0, sz0, zf):
    z = np.linspace(0, zf, int(round(zf / 10)) + 1)
    _, path, _, _ = dp_path(S, z, np.arange(-98, 99, 1.0), sx0, sz0, 1.0)
    p = np.interp(ZL, z, path, left=0, right=0)
    p = ndi.gaussian_filter1d(p, 14 / LDZ, mode="nearest")
    p -= np.interp(0, ZL, p) * (1 - ss(0, 200, ZL))
    p -= np.interp(zf, ZL, p) * ss(zf - 200, zf, ZL) * (1 - ss(zf, zf + 300, ZL))
    return ndi.gaussian_filter1d(p, 6 / LDZ, mode="nearest")


# ------------------------------------------------------------------ long profile
def slew(g, lim):
    f, b = g.copy(), g.copy()
    for i in range(1, len(g)):
        f[i] = min(max(g[i], f[i - 1] - lim), f[i - 1] + lim)
    for i in range(len(g) - 2, -1, -1):
        b[i] = min(max(g[i], b[i + 1] - lim), b[i + 1] + lim)
    return .5 * (f + b)


def profile(y0, ds, zf):
    """Snow height along the line. y0 = smoothed real ground every 0.5 m, ds = path length per sample."""
    i0, i1 = int(round((0 - LZ0) / LDZ)), int(round((zf - LZ0) / LDZ))
    c = y0.copy()
    lo, hi, lim = *RULE["grade"], LDZ / 68.0
    # a little more pitch in the last 250 m, so that the flat run-out is half cut and half fill
    tgt = y0 - 3.0 * ss(zf - 260, zf, ZL)
    seg = slice(i0 - 60, i1 + 1)
    y = tgt[seg].copy()
    step = ds[seg]
    for _ in range(60):
        g = np.clip(np.diff(y) / step[1:], lo, hi)
        g = slew(ndi.gaussian_filter1d(g, 3 / LDZ), lim)
        y = np.concatenate(([0], np.cumsum(g * step[1:])))
        y += np.mean(tgt[seg] - y)
        y += .6 * ndi.gaussian_filter1d(tgt[seg] - y, 35 / LDZ, mode="nearest")
    g = slew(np.clip(ndi.gaussian_filter1d(np.diff(y) / step[1:], 2 / LDZ), lo, hi), lim)
    y = y[0] + np.concatenate(([0], np.cumsum(g * step[1:])))
    y += np.mean(tgt[seg] - y)
    c[seg] = y
    # above the start: hand back to the real ground over 80 m
    a = i0 - 60
    c[:a] = y0[:a] + (c[a] - y0[a]) * ss(ZL[a] - 80, ZL[a], ZL[:a])
    # after the finish: ease to -0.12, hold the run-out, then rejoin the mountain
    g0 = np.gradient(y0, LDZ)
    prev = (c[i1] - c[i1 - 1]) / LDZ
    for i in range(i1 + 1, LN):
        z = ZL[i]
        if z < zf + 60:
            want = np.interp(z, [zf, zf + 55], [g[-1], -.12])
        elif z <= zf + 140:
            want = -.12
        else:
            want = np.clip(g0[i] - .025 * (c[i - 1] - y0[i]), -.68, -.04)
        prev = min(max(want, prev - LDZ / 66), prev + LDZ / 66)
        c[i] = c[i - 1] + prev * ds[i]
    return c


# ------------------------------------------------------------------ trees
def detect_trees(dtm, dsm):
    chm = np.where(np.isfinite(dsm.a) & np.isfinite(dtm.a), dsm.a - dtm.a, 0).astype(np.float32)
    chm[(chm < 0) | (chm > 48)] = 0
    H, W = chm.shape
    # roofs: tall, and planar at the metre scale, over a good area
    d = np.where(np.isfinite(dsm.a), dsm.a, 0).astype(np.float32)
    flat = ndi.binary_opening((chm > 2.0) & (np.abs(ndi.laplace(d)) < .35), np.ones((3, 3)))
    lab, _ = ndi.label(flat)
    size = np.bincount(lab.ravel())
    roof = ndi.binary_dilation((size[lab] > 24) & (lab > 0), iterations=4)
    chm[roof] = 0
    sm = ndi.gaussian_filter(chm, .7)
    pk = np.zeros(sm.shape, bool)
    for r, lo, hi in ((1, 2.0, 9.0), (2, 9.0, 19.0), (3, 19.0, 99.0)):
        yy, xx = np.mgrid[-r:r + 1, -r:r + 1]
        top = ndi.maximum_filter(sm, footprint=xx * xx + yy * yy <= r * r + 1)
        pk |= (sm == top) & (sm >= lo) & (sm < hi)
    rr, cc = np.nonzero(pk)
    h = ndi.maximum_filter(chm, 3)[rr, cc]
    # cables and pylons have no crown: require half-height canopy around the peak
    crown = np.zeros(len(h))
    for dr in range(-2, 3):
        for dc in range(-2, 3):
            crown += chm[np.clip(rr + dr, 0, H - 1), np.clip(cc + dc, 0, W - 1)] > .4 * h
    keep = (h >= 2.5) & (crown >= 9)
    return dtm.e0 + cc[keep] + .5, dtm.n1 - rr[keep] - .5, h[keep], int(roof.sum())


def fill_unknown(E, N, h, dtm, dsm, rng):
    """Where there is no surface model, borrow 40 m patches of forest from known ground at a like altitude."""
    P = 40
    nr, nc = dtm.a.shape[0] // P, dtm.a.shape[1] // P

    def blocks(a):
        return a[:nr * P, :nc * P].reshape(nr, P, nc, P).mean((1, 3))

    known, have = blocks(np.isfinite(dsm.a)), blocks(np.isfinite(dtm.a))
    alt = blocks(np.nan_to_num(dtm.a))
    tr = ((dtm.n1 - N) // P).astype(int)
    tc = ((E - dtm.e0) // P).astype(int)
    key = tr * nc + tc
    order = np.argsort(key, kind="stable")
    key = key[order]
    donors = np.argwhere((known > .99) & (have > .99))
    dalt = alt[donors[:, 0], donors[:, 1]]
    add = [[], [], []]
    cells = np.argwhere((known < .5) & (have > .99))
    for r, c in cells:
        dist = np.hypot(donors[:, 0] - r, donors[:, 1] - c)
        cand = np.nonzero((np.abs(dalt - alt[r, c]) < 40) & (dist < 30))[0]
        if not len(cand):
            continue
        a, b = donors[rng.choice(cand)]
        i0, i1 = np.searchsorted(key, [a * nc + b, a * nc + b + 1])
        idx = order[i0:i1]
        add[0].append(E[idx] + (c - b) * P)
        add[1].append(N[idx] - (r - a) * P)
        add[2].append(h[idx])
    if add[0]:
        E, N, h = (np.concatenate([v] + add[k]) for k, v in enumerate((E, N, h)))
    return E, N, h, len(cells) * P * P / 1e6


# ------------------------------------------------------------------ furniture
AIR = 45.0        # predicted landing: this far past a kicker or drop lip (riders fly 40..50 m)


SETTLE = 25.0     # no gate until the rider has had this long on the snow again
APART = 126.0     # lips this far apart always leave room for a gate between two clear zones
PAD_GRADE, PAD_FROM, PAD_TO, PAD_END = -.08, -10.0, 8.0, 50.0


def start_pad(yc):
    """A groomed start bench: nearly flat from z = -10 to 8, easing into the natural pitch by z = 50."""
    zi = lambda z: int(round((z - LZ0) / LDZ))
    nat, c = np.gradient(yc, LDZ), yc.copy()
    for i in range(zi(PAD_END), zi(PAD_FROM), -1):
        g = PAD_GRADE + (nat[i] - PAD_GRADE) * ss(PAD_TO, PAD_END, ZL[i])
        c[i - 1] = c[i] - g * LDZ
    # half cut, half fill: lift the bench and let the pitch below (to z = 200) run a little steeper into the ground
    lift = .5 * max(0.0, yc[zi(0)] - c[zi(0)])
    c += lift * (1 - ss(PAD_END, 200, ZL)) * (ZL >= PAD_FROM)
    # behind the pad: climb no steeper than 0.5 until the real ground is met
    for i in range(zi(PAD_FROM), 0, -1):
        g = PAD_GRADE + (-.5 - PAD_GRADE) * ss(0, 24, PAD_FROM - ZL[i])
        c[i - 1] = min(yc[i - 1], c[i] - g * LDZ)
    back = slice(0, zi(PAD_FROM - 4))
    c[back] = ndi.gaussian_filter1d(c, 5 / LDZ)[back]
    return c


def space_gates(allowed, anchors):
    """GATES_N gates on allowed spots, 35..105 m apart, through the anchors (first, fork, last), as even as can be."""
    first, fork, last = anchors
    pos = [p for p in allowed if first <= p <= last]
    for widest in (105.0, 130.0):
        best = [{} for _ in pos]                      # best[i][count] = (cost, previous index)
        best[0][1] = (0.0, -1)
        for i, p in enumerate(pos):
            for j in range(i - 1, -1, -1):
                gap = p - pos[j]
                if gap > widest:
                    break
                if gap < 35 or pos[j] < fork < p:
                    continue
                for n, (c, _) in best[j].items():
                    v = c + (gap - 63) ** 2
                    if n < GATES_N[1] and v < best[i].get(n + 1, (1e18,))[0]:
                        best[i][n + 1] = (v, j)
        ends = [(c, n) for n, (c, _) in best[-1].items() if n >= GATES_N[0]]
        if ends:
            n, i, out = min(ends)[1], len(pos) - 1, []
            while i >= 0:
                out.append(pos[i])
                i, n = best[i][n][1], n - 1
            return out[::-1]
    raise SystemExit("no gate layout fits: fewer jumps, or a longer run")


def place_features(grade, xc, zf, nkick, ndrop=3):
    zi = lambda z: int(round((z - LZ0) / LDZ))
    d2x = np.gradient(np.gradient(xc, LDZ), LDZ)
    g1 = ndi.gaussian_filter1d(grade, 2 / LDZ)
    conv = ndi.gaussian_filter1d(np.gradient(grade, LDZ), 5 / LDZ)   # negative = rolling over
    # drops: two clear rollovers, and the longest steepest landing low down
    zs = np.arange(zf * .72, zf - 150, 2.0)             # room for gates before the finish
    last = max(zs, key=lambda z: -grade[zi(z + 5):zi(z + 80)].mean() - 12 * conv[zi(z)])
    zones = [(230, zf * .40), (zf * .42, zf * .68)]
    if ndrop != 3:
        e = np.linspace(230, zf * .70, ndrop)
        zones = [(a + (150 if i else 0), b) for i, (a, b) in enumerate(zip(e, e[1:]))]
    drops = [float(min(np.arange(lo, hi, 2.0), key=lambda z: conv[zi(z)] + .06 * grade[zi(z + 5):zi(z + 45)].mean()))
             for lo, hi in zones] + [float(last)]
    cands = []
    for z in np.arange(110, zf - 110, 2.0):
        land = g1[zi(z + 1):zi(z + 45)]
        straight = np.abs(d2x[zi(z - 25):zi(z + 45)]).max()
        if land.max() <= RULE["landing"] and straight < 1 / 130:
            cands.append((float(z), float(-land.mean() - straight * 20 - .2 * max(0, -g1[zi(z - 10)] - .45))))
    used = []
    for k in range(nkick):
        target = 170 + (zf - 420) * k / max(1, nkick - 1)
        ok = [(abs(z - target) / 220 - s, z) for z, s in cands
              if all(abs(z - o) >= APART for o in used + drops)]
        if ok:
            used.append(min(ok)[1])
    if len(used) < 2:
        raise SystemExit("fewer than two places for a kicker: relax rules.landing, or move the line")
    used.sort()
    fork_z = used[1]
    shapes = [(1.35, 12, 3.4), None, (1.8, 13, 3.4), (1.9, 13, 3.2), (2.2, 14, 3.0), (2.3, 14, 3.0)]
    kickers = []
    for i, z in enumerate(used):
        if i == 1:
            kickers += [dict(z=z, dx=5.0, h=round(1.5 * RULE["kick"], 2), L=12, hw=3.0),
                        dict(z=z, dx=-5.6, h=round(2.3 * RULE["kick"], 2), L=14, hw=2.6)]
        else:
            h, L, w = shapes[i] if i < 6 else shapes[2 + i % 4]
            h = round(h * RULE["kick"], 2)
            kickers.append(dict(z=z, dx=0.0, h=h, L=L, hw=w))

    # gates: none before a lip or in the air after it, one shortly before the fork, the rest evenly spaced
    sites = sorted(used + drops)
    allowed = [z for z in np.arange(55.0, zf - 7, 1.0) if not any(-15 < z - l < AIR + SETTLE for l in sites)]
    near = lambda t: min(allowed, key=lambda z: abs(z - t))
    fg = max(z for z in allowed if z <= fork_z - 18)
    anchors = [near(60.0), fg, near(zf - 14)]

    gz = space_gates(allowed, anchors)
    fork_i = gz.index(fg)
    gates, side = [], 1.0
    for i, z in enumerate(gz):
        dx = side * min(5.0, [3.5, 4.0, 2.5, 4.5, 3.0][i % 5] * RULE["turn"])
        side = -side
        if i in (0, len(gz) - 1):
            dx = 0.0
        # calm either side of a jump: the last gate before a lip and the first after its landing
        if any(0 < l - z < 60 for l in sites):
            dx = float(np.clip(dx, -2.0, 2.0))
        if any(0 < z - l and (i == 0 or gz[i - 1] < l) for l in sites):
            dx = float(np.clip(dx, -1.5, 1.5))
        if i == fork_i:
            dx = 5.0
        gates.append(dict(z=float(z), dx=round(float(dx), 2)))
    return gates, fork_i, kickers, drops, used


def line_through_gates(z, gates, xcf):
    z = np.atleast_1d(z).astype(float)
    g = np.array([q["z"] for q in gates])
    gx = xcf(g) + np.array([q["dx"] for q in gates])
    i = np.clip(np.searchsorted(g, z, "right") - 1, 0, len(g) - 2)
    t = ss(0, 1, (z - g[i]) / (g[i + 1] - g[i]))
    out = np.where((z > g[0]) & (z < g[-1]), gx[i] + (gx[i + 1] - gx[i]) * t, xcf(z))
    out = np.where(z <= g[0], xcf(z) + (gx[0] - xcf(z)) * ss(g[0] - 45, g[0], z), out)
    return np.where(z >= g[-1], gx[-1] + (xcf(z) - gx[-1]) * ss(g[-1], g[-1] + 30, z), out)


# ------------------------------------------------------------------ longer than the mountain
def reshape(cfg, fr, dtm, coarse_h):
    """[extend]: where the real ground under a long line is too flat, or climbs, tilt the whole mountain until it falls
    again. The same amount is added across each section, so ridges, gullies and forest stay; only the long grade is
    made up. anchor = the z that keeps its real height, grade = [steepest, flattest] that is left alone. Returns
    delta(x, z) in metres and the share of the run that was moved by more than 25 m."""
    ex = cfg.get("extend")
    if not ex:
        return None, 0.0
    lo, hi = ex.get("grade", [-.52, -.24])
    step = 4.0
    z = np.arange(-1200.0, near_end() + 1, step)
    X, Z = np.meshgrid(np.arange(-60.0, 61, 10), z)
    E, N = fr.world(X, Z)
    h = dtm(E, N)
    R = np.median(np.where(np.isfinite(h), h, coarse_h(E, N)), axis=1)
    R = ndi.gaussian_filter1d(R, 30 / step, mode="nearest")
    g = np.diff(R) / step
    P = R.copy()
    ia = int(np.argmin(np.abs(z - float(ex.get("anchor", 0.0)))))
    for i in range(ia + 1, len(z)):
        P[i] = P[i - 1] + np.clip(g[i - 1] + .002 * (R[i - 1] - P[i - 1]), lo, hi) * step
    for i in range(ia - 1, -1, -1):
        P[i] = P[i + 1] - np.clip(g[i] + .002 * (P[i + 1] - R[i + 1]), lo, hi) * step
    D = P - R
    zf = fr.zf
    D = np.where(z > zf, np.interp(zf, z, D), D)        # below the finish it all moves together: no wall ahead
    D = ndi.gaussian_filter1d(D, float(ex.get("smooth", 90.0)) / step, mode="nearest")
    D -= np.interp(float(ex.get("anchor", 0.0)), z, D)
    run = (z >= 0) & (z <= zf)
    share = float((np.abs(D[run]) > 25).mean())
    print(f"extend: moved {D[run].min():.0f} .. {D[run].max():.0f} m, {share * 100:.0f} % of the run by more than 25 m")

    return shift_of(z, D, zf), share


def shift_of(z, D, zf):
    """The made-up pitch D(z) as a height to add at (x, z): all of it on the mountain we ride, none 2.6 km to the side."""
    def delta(x, zz):
        out = np.interp(zz, z, D).astype(np.float32)
        out *= (1 - ss(450, 2600, np.abs(x))).astype(np.float32)
        out *= ((1 - ss(zf + 900, zf + 4000, zz)) * ss(-4500, -1300, zz)).astype(np.float32)
        return out

    return delta


# ------------------------------------------------------------------ main
def bake(cfg, tdir, odir):
    rng = np.random.default_rng(int(cfg.get("seed", 2056)))
    os.makedirs(odir, exist_ok=True)
    src, ln = cfg["source"], cfg["line"]
    cid = cfg["id"]
    dtm = Raster(os.path.join(tdir, src["dtm"]), np.mean)
    dsm = Raster(os.path.join(tdir, src["dsm"]), np.max, like=dtm)
    start, finish = (ln["start"], ln["finish"]) if "start" in ln else search_chord(cfg, dtm)
    fr = Frame(start, finish)
    zf = fr.zf
    size_for(zf, cfg.get("rules", {}))

    # ---- far field (surround DEM, aligned to the lidar on open ground, lidar itself where there is cover)
    n = FAR["n"]
    fx = FAR["x0"] + FAR["cell"] * np.arange(n)
    fz = FAR["z0"] + FAR["cell"] * np.arange(n)
    FE, FN = fr.world(*np.meshgrid(fx, fz))
    coarse = Coarse(os.path.join(tdir, src["coarse"]), src["epsg"], (FE.min(), FN.min(), FE.max(), FN.max()))
    far = coarse(FE, FN).astype(np.float32)

    have = np.isfinite(dtm.a)
    filled = np.where(have, dtm.a, 0).astype(np.float32)
    w8 = ndi.gaussian_filter(have.astype(np.float32), 8)
    s8 = ndi.gaussian_filter(filled, 8) / np.maximum(w8, 1e-4)
    open_ground = have & (~np.isfinite(dsm.a) | (dsm.a - filled < .5))
    rr, cc = (v.ravel() for v in np.meshgrid(np.arange(20, have.shape[0], 97), np.arange(20, have.shape[1], 97),
                                             indexing="ij"))
    ok = open_ground[rr, cc]
    off = float(np.median(s8[rr[ok], cc[ok]] - coarse(dtm.e0 + cc[ok] + .5, dtm.n1 - rr[ok] - .5)))
    far += off
    delta_z, _ = reshape(cfg, fr, dtm, lambda E, N: coarse(E, N) + off)
    inside = ndi.distance_transform_edt(np.pad(have[::4, ::4], 1))[1:-1, 1:-1] * 4
    wl = ss(0, 220, ndi.map_coordinates(inside.astype(np.float32), [(dtm.n1 - FN - 2) / 4, (FE - dtm.e0 - 2) / 4],
                                        order=1, mode="constant", cval=0))
    lid = np.nan_to_num(dtm(FE, FN, a=s8))
    far = np.where(wl > 0, far + wl * (lid - far), far).astype(np.float32)
    if delta_z:
        far += delta_z(*np.meshgrid(fx, fz))
    del FE, FN, inside, wl, lid

    # ---- 1 m work grid in the course frame
    wx0, wz0, wnx, wnz = NEAR["x0"], NEAR["z0"], 2 * NEAR["nx"] - 1, 2 * NEAR["nz"] - 1
    WX, WZ = np.meshgrid(wx0 + np.arange(wnx), wz0 + np.arange(wnz))
    ground = dtm(*fr.world(WX, WZ))
    if delta_z:
        ground += delta_z(WX, WZ)
    far_w = sample(far, WX, WZ, FAR["x0"], FAR["z0"], FAR["cell"]).astype(np.float32)
    cover = np.isfinite(ground)
    dist = ndi.distance_transform_edt(cover)
    ground = np.where(cover, ground, far_w).astype(np.float32)
    ground = (far_w + (ground - far_w) * ss(0, 80, dist)).astype(np.float32)

    # ---- snowpack: despeckle, sigma 3 m, and stronger where roads and ditches break the slope
    med = ndi.median_filter(ground, 5)
    s3, s7, s9, s12 = (ndi.gaussian_filter(med, s) for s in (3, 7, 9, 12))
    gy2, gx2 = np.gradient(ndi.gaussian_filter(med, 2))
    gyr, gxr = np.gradient(s12)
    road = ndi.gaussian_filter(ndi.maximum_filter(ss(.28, .5, np.hypot(gx2 - gxr, gy2 - gyr)).astype(np.float32), 9), 4)
    snow = s3 + (s9 - s3) * road
    del med, gy2, gx2, gyr, gxr, s3, s9, s12

    # ---- line and profile
    xc = find_line(s7, wx0, wz0, zf)
    dxc = np.gradient(xc, LDZ)
    ds = LDZ * np.sqrt(1 + dxc ** 2)
    y0 = sample(s7.astype(np.float64), xc, ZL, wx0, wz0, 1.0)
    yc = start_pad(profile(y0, ds, zf))
    keys = np.array(ln["half_width"], float)
    hw = np.clip(ndi.gaussian_filter1d(np.interp(ZL, keys[:, 0], keys[:, 1]), 8 / LDZ), 8.5, 14)

    # ---- groom: each cross section becomes the profile plus a slight tilt and a trace of the real shape
    zr = wz0 + np.arange(wnz)
    cz, xz, hz = np.interp(zr, ZL, yc), np.interp(zr, ZL, xc), np.interp(zr, ZL, hw)
    u = WX - xz[:, None]
    offs = np.arange(-12, 13, 3.0)
    hh = sample(s7, xz[:, None] + offs, zr[:, None] + 0 * offs, wx0, wz0, 1.0)
    tilt = np.clip(.3 * ndi.gaussian_filter1d((hh * offs).sum(1) / (offs ** 2).sum(), 20), -.035, .035)
    base_c = ndi.gaussian_filter1d(sample(s7, xz, zr, wx0, wz0, 1.0), 6)
    resid = np.tanh(s7 - base_c[:, None] - tilt[:, None] * u)
    delta = (cz[:, None] + tilt[:, None] * u + .10 * resid).astype(np.float32) - snow
    on_run = (ss(-140, -90, zr) * (1 - ss(zf + 230, zf + 330, zr)))[:, None]
    # tall cuts and fills get a wider shoulder so that no wall stands beside the run
    need = np.abs(sample(delta, xz, zr, wx0, wz0, 1.0))
    for o in (-1.0, 1.0):
        need = np.maximum(need, np.abs(sample(delta, xz + o * (hz + 8), zr, wx0, wz0, 1.0)))
    width = np.maximum(14, 2.6 * ndi.gaussian_filter1d(ndi.maximum_filter1d(need, 41), 15))
    w = ((1 - ss(hz[:, None], (hz + width)[:, None], np.abs(u))) * on_run).astype(np.float32)
    surf = snow + w * delta
    del delta, w, resid, u, s7

    # ---- near field meets the far field at its border
    bd = np.minimum(np.minimum(WX - wx0, wx0 + wnx - 1 - WX), np.minimum(WZ - wz0, wz0 + wnz - 1 - WZ))
    surf = (far_w + (surf - far_w) * ss(0, 140, bd)).astype(np.float32)
    surf = ndi.gaussian_filter(surf, .8)
    ref = float(sample(surf, np.array([0.]), np.array([0.]), wx0, wz0, 1.0)[0])
    near = surf[::2, ::2] - ref
    far_rel = far - ref
    assert near.shape == (NEAR["nz"], NEAR["nx"])

    def H(x, z):
        return sample(near.astype(np.float64), x, z, NEAR["x0"], NEAR["z0"], 2.0, 3)

    def xcf(z):
        return np.interp(z, ZL, xc)

    ly = H(xc, ZL)
    grade = np.gradient(ly) / ds
    feat = cfg.get("features", {})
    gates, fork_i, kickers, dz3, lips = place_features(grade, xc, zf, int(feat.get("kickers", 5)), len(feat["drop_names"]))
    drops = [dict(z=round(z, 1), h=h_, L=20, name=nm) for z, h_, nm in
             zip(dz3, feat.get("drop_heights", [1.4, 1.9, 2.6, 2.2, 2.6]), feat["drop_names"])]

    # ---- trees
    tl_rel = float(cfg["snow"]["treeline"]) - ref
    nisl = int(round(17 * zf / 1450)) if zf > 1560 else 17
    TE, TN, Th, roof_m2 = detect_trees(dtm, dsm)
    TE, TN, Th, unknown_km2 = fill_unknown(TE, TN, Th, dtm, dsm, rng)
    tx, tz = fr.local(TE, TN)
    k = (tx > NEAR["x0"] + 4) & (tx < -NEAR["x0"] - 4) & (tz > NEAR["z0"] + 4) & (tz < near_end() - 4)
    k &= H(np.clip(tx, -1090, 1090), np.clip(tz, NEAR["z0"] + 9, near_end() - 9)) < tl_rel + 60   # above the tree line it was a boulder or a mast
    tx, tz, Th = tx[k], tz[k], Th[k]
    lat = np.abs(tx - xcf(tz))
    hwt = np.interp(tz, ZL, hw)
    lx = line_through_gates(tz, gates, xcf)
    on = (tz > -25) & (tz < zf + 140)
    inside_c = on & (lat < hwt + 1.5)
    near_line = on & (np.abs(tx - lx) < 4.6)
    kz = np.array(lips)
    in_jump = ((tz[:, None] > kz - 27) & (tz[:, None] < kz + 50)).any(1)
    isl = np.nonzero(inside_c & (np.abs(tx - lx) > 6.0) & (lat > 3.5) & (lat < hwt - .5) & ~in_jump &
                     (tz > 130) & (tz < zf - 40) & (Th < 12))[0]
    chosen = []
    for i in rng.permutation(isl):
        if all(abs(tz[i] - tz[j]) > 38 for j in chosen) and len(chosen) < nisl + 1:
            chosen.append(i)
    keep = ~(inside_c | near_line)
    keep[chosen] = True
    ix, iz, ih = [], [], []
    for z in rng.permutation(np.arange(140.0, zf - 40, 9.0)):      # plant islands if the forest gave too few
        if len(chosen) + len(ix) >= nisl:
            break
        if ((z > kz - 27) & (z < kz + 50)).any() or any(abs(z - a) < 38 for a in list(tz[chosen]) + iz):
            continue
        if float(np.interp(z, ZL, ly)) > tl_rel:       # nothing grows here
            continue
        h_ = float(np.interp(z, ZL, hw))
        for s in rng.permutation([-1.0, 1.0]):
            x = float(xcf(z) + s * (h_ - 2.2))
            if abs(x - float(line_through_gates(z, gates, xcf)[0])) > 6.0:
                ix.append(x), iz.append(float(z)), ih.append(float(rng.uniform(4, 9)))
                break
    islands = (len(chosen), len(ix))
    tx = np.concatenate((tx[keep], ix))
    tz = np.concatenate((tz[keep], iz))
    Th = np.concatenate((Th[keep], ih))
    cells = np.floor(np.stack((tx, tz), 1) / 1.6).astype(np.int64)         # thin near-coincident trunks
    order = np.argsort(-Th, kind="stable")
    _, first = np.unique(cells[order], axis=0, return_index=True)
    sel = order[first]
    tx, tz, Th = tx[sel], tz[sel], Th[sel]
    n_found, cap_radius = len(tx), None
    cap = tree_cap(zf)
    if n_found > cap:
        d = np.hypot(tx - xcf(np.clip(tz, 0, zf)), tz - np.clip(tz, 0, zf))
        sel = np.argsort(d, kind="stable")[:cap]
        cap_radius = float(d[sel].max())
        tx, tz, Th = tx[sel], tz[sel], Th[sel]
    o = np.argsort(tz, kind="stable")
    trees = np.stack((tx[o], tz[o], Th[o]), 1).astype(np.float32)

    # ---- rocks: sharp lumps standing proud of the lidar ground
    rough = ground - ndi.gaussian_filter(ground, 3)
    pk = (rough == ndi.maximum_filter(rough, 7)) & (rough > .7) & cover & (road < .15) & (bd > 40)
    r_, c_ = np.nonzero(pk)
    rx, rz, rv = c_ + wx0, r_ + wz0, rough[r_, c_]
    lat = np.abs(rx - xcf(rz))
    ok = (~((rz > -30) & (rz < zf + 150) & (lat < np.interp(rz, ZL, hw) + 2.0))) & (lat < 260)
    ok &= ~((rz > -30) & (rz < zf + 150) & (np.abs(rx - line_through_gates(rz, gates, xcf)) < 4.6))
    rx, rz, rv = rx[ok], rz[ok], rv[ok]
    if len(rx) > 1200:
        sel = np.argsort(-rv + np.abs(rx - xcf(rz)) / 400, kind="stable")[:1200]
        rx, rz, rv = rx[sel], rz[sel], rv[sel]
    size = np.clip(.5 + 1.3 * (rv - .7), .5, 2.6)
    o = np.argsort(rz, kind="stable")
    rocks = np.stack((rx[o], rz[o], size[o]), 1).astype(np.float32)

    # ---- cliff mask, after World::buildRange
    fc = FAR["cell"]
    rib = far_rel - ndi.gaussian_filter(far_rel, 3.2)
    gzf, gxf = np.gradient(ndi.gaussian_filter(far_rel, 1.0), fc)

    def noise(freq, seed):
        r = np.random.default_rng(seed)
        m = int(n * freq) + 4
        g = r.uniform(-1, 1, (m, m)).astype(np.float32)
        ij = np.arange(n) * freq
        return ndi.map_coordinates(g, np.meshgrid(ij, ij, indexing="ij"), order=3, mode="nearest") * 1.3

    m = (np.hypot(gxf, gzf) + .009 * rib + .20 * noise(.11, 314) + .13 * noise(.31, 315) + .28 * noise(.021, 317))
    treeline = float(cfg["snow"]["treeline"]) - ref
    pool = m.ravel()[::37][far_rel.ravel()[::37] > treeline]
    th = float(np.quantile(pool, .64))
    cliff = (ss(th - .17, th + .17, m) * 255 + .5).astype(np.uint8)
    bare = float((cliff[far_rel > treeline] > 127).mean())
    del rib, gzf, gxf, m

    # ---- write the grids
    def quant(a):
        lo, hi = float(np.floor(a.min())), float(np.ceil(a.max()))
        lo, step = float(np.float32(lo)), float(np.float32((hi - lo) / 65535.0))
        q = np.clip(np.rint((a.astype(np.float64) - lo) / step), 0, 65535).astype("<u2")
        return lo, step, q, float(np.abs(lo + step * q.astype(np.float64) - a).max())

    nlo, nstep, nq, nerr = quant(near)
    flo, fstep, fq, ferr = quant(far_rel)
    path = os.path.join(odir, f"{cid}.dhc")
    with open(path, "wb") as f:
        f.write(b"DHC1")
        f.write(struct.pack("<3f2i2f", NEAR["x0"], NEAR["z0"], NEAR["cell"], NEAR["nx"], NEAR["nz"], nlo, nstep))
        f.write(nq.tobytes())
        f.write(struct.pack("<i3f2f", n, FAR["x0"], FAR["z0"], FAR["cell"], flo, fstep))
        f.write(fq.tobytes())
        f.write(cliff.tobytes())
        f.write(struct.pack("<i", LN))
        f.write(xc.astype("<f4").tobytes())
        f.write(hw.astype("<f4").tobytes())
        for arr in (trees, rocks):
            f.write(struct.pack("<i", len(arr)))
            f.write(arr.astype("<f4").tobytes())

    # ---- the text file the game reads
    brg = np.degrees(fr.theta)
    rel = lambda b: round(float((b - brg + 180) % 360 - 180), 1)
    # valley floor: the low ground within 4.5 km of the finish
    fxx, fzz = np.meshgrid(fx, fz)
    river = round(float(np.percentile(far_rel[np.hypot(fxx, fzz - zf) < 4500], 2.0)))
    lt = cfg["light"]
    lines = [f"# {cfg['name']}: written by bake_course.py, do not edit by hand",
             f"id {cid}", f"name {cfg['name']}", f"place {cfg['place']}", f"level {cfg.get('level', 'Medium')}", f"finish {zf:.0f}", f"fork {fork_i}",
             f"edition {cfg.get('edition', 0)}",
             f"sun {lt['sun'][0]} {rel(lt['sun'][1])}", f"sunfar {lt['sunfar'][0]} {rel(lt['sunfar'][1])}",
             f"river {river}", f"treeline {treeline:.0f}", f"fog {river + 1000}"]
    lines += [f"gate {g['z']:.1f} {g['dx']:.2f}" for g in gates]
    lines += [f"kick {k['z']:.1f} {k['dx']:.1f} {k['h']} {k['L']} {k['hw']}" for k in kickers]
    lines += [f"drop {d['z']:.1f} {d['h']} {d['L']} {d['name']}" for d in drops]
    lines += [f"credit {c}" for c in cfg["credits"]["lines"]]
    with open(os.path.join(odir, f"{cid}.course"), "w") as f:
        f.write("\n".join(lines) + "\n")

    checks, extra = validate(near, far_rel, xc, hw, trees, rocks, gates, fork_i, kickers, drops, zf, fr)
    stats = dict(length_m=extra["length"], drop_m=extra["drop"], grade_min=extra["gmin"], grade_max=extra["gmax"],
                 trees=len(trees), trees_before_cap=n_found, tree_cap_radius_m=cap_radius,
                 islands_real=islands[0], islands_planted=islands[1], rocks=len(rocks),
                 near_quant_err_m=nerr, far_quant_err_m=ferr, far_bare_above_treeline=bare,
                 coarse_offset_m=off, roof_area_removed_m2=roof_m2, file_bytes=os.path.getsize(path),
                 canopy_unknown_km2=unknown_km2)
    checks += [("near quantisation error (m)", nerr, "< 0.02", nerr < .02),
               ("trees", len(trees), f"<= {tree_cap(zf)}", len(trees) <= tree_cap(zf)),
               ("bare above tree line", bare, "about 0.36", abs(bare - .36) < .06)]
    meta = dict(name=cfg["name"], theta=fr.theta, E0=fr.E0, N0=fr.N0, start_height=ref, z_finish=zf,
                gates=gates, fork_gate=fork_i, kickers=kickers, drops=drops, stats=stats,
                notes="Where the surface model has holes, trees are borrowed statistically from known forest at a "
                      "like altitude (see stats.canopy_unknown_km2).",
                attribution=cfg["credits"]["lines"])
    with open(os.path.join(odir, f"{cid}.json"), "w") as f:
        json.dump(meta, f, indent=1)
    print(json.dumps(stats, indent=1))
    print(f"\n{'rule':44} {'measured':>20}  {'limit':18} result")
    for name, val, lim, ok in checks:
        v = f"{val:.4f}" if isinstance(val, float) else str(val)
        print(f"{name:44} {v:>20}  {lim:18} {'pass' if ok else 'FAIL'}")
    return dict(fr=fr, near=near, far=far_rel, xc=xc, hw=hw, trees=trees, rocks=rocks, gates=gates,
                kickers=kickers, drops=drops, raw=ground - ref, sun=lt["sun"])


def validate(near, far, xc, hw, trees, rocks, gates, fork_i, kickers, drops, zf, fr):
    """Measure the contract's rules on what was written."""
    nd = near.astype(np.float64)
    H = lambda x, z: sample(nd, x, z, NEAR["x0"], NEAR["z0"], 2.0, 1)
    z = np.arange(0, zf + .1, 1.0)
    x = np.interp(z, ZL, xc)
    w = np.interp(z, ZL, hw)
    s = np.concatenate(([0], np.cumsum(np.hypot(1, np.diff(x)))))
    y = H(x, z)
    g10 = (y[10:] - y[:-10]) / (s[10:] - s[:-10])
    u = np.linspace(-1, 1, 21)
    X = x[:, None] + u * (w[:, None] - .5)
    Z = z[:, None] + 0 * u
    cross = np.abs(H(X + 1, Z) - H(X - 1, Z)) / 2
    dx = np.gradient(xc, LDZ)
    curv = np.abs(np.gradient(dx, LDZ)) / (1 + dx ** 2) ** 1.5
    radius = float(1 / curv.max())
    # vertical radius along the line, over 10 m
    gl = ndi.gaussian_filter1d(np.gradient(y) / np.gradient(s), 2)
    vr = float(10 / max(1e-9, np.abs(gl[10:] - gl[:-10]).max()))
    gz = np.array([g["z"] for g in gates])
    sp = np.diff(gz)
    lips = sorted({k["z"] for k in kickers})
    gate_near = any(-14 < g - l < 12 for g in gz for l in lips)
    zi = lambda a, b: (z >= a) & (z <= b)
    sites = sorted(set(lips) | {d["z"] for d in drops})
    flying = sum(-14 < g - l < AIR + SETTLE for g in gz for l in sites)
    after = float(max([abs(g["dx"]) for i, g in enumerate(gates)
                       if i != fork_i and any(l < g["z"] and (i == 0 or gates[i - 1]["z"] < l) for l in sites)] + [0.0]))
    pz = np.array([-10.0, 8.0])
    pad = float(np.diff(H(np.interp(pz, ZL, xc), pz))[0] / 18)
    run10 = g10[int(PAD_END):]
    sites = sorted(set(lips) | {d["z"] for d in drops})
    land = max(float((np.gradient(y) / np.gradient(s))[zi(l + 1, l + 45)].max()) for l in lips)
    xcf = lambda q: np.interp(q, ZL, xc)
    straight = max(float(curv[(ZL > l - 25) & (ZL < l + 45)].max()) for l in lips)
    tx, tz = trees[:, 0], trees[:, 1]
    lat = np.abs(tx - xcf(tz))
    on = (tz > -25) & (tz < zf + 140)
    lx = line_through_gates(tz, gates, xcf)
    dline = float(np.abs(tx - lx)[on].min()) if on.any() else 99.0
    inside = int((on & (lat < np.interp(tz, ZL, hw) + 1.5)).sum())
    jt = sum(int(((tz > l) & (tz < l + 45) & (lat < np.interp(tz, ZL, hw) - 4)).sum()) for l in lips)
    # seam between near and far along the near border
    ex = np.linspace(-1100, 1100, 500)
    ez = np.linspace(-500, near_end(), 500)
    bx = np.concatenate((ex, ex, ex * 0 - 1100, ex * 0 + 1100))
    bz = np.concatenate((ez * 0 - 500, ez * 0 + near_end(), ez, ez))
    seam = float(np.abs(H(bx, bz) - sample(far.astype(np.float64), bx, bz, FAR["x0"], FAR["z0"], FAR["cell"])).max())
    med, mx = float(np.median(cross)), float(cross.max())
    c = [("z of finish (m)", float(zf), "1000..7000", 1000 <= zf <= 7000),
         ("max |xc| (m)", float(np.abs(xc).max()), "<= 100", np.abs(xc).max() <= 100),
         ("max |dxc/dz|", float(np.abs(dx).max()), "<= 0.28", np.abs(dx).max() <= .28),
         ("min plan radius (m)", radius, ">= 70", radius >= 70),
         ("half width range (m)", f"{hw.min():.1f}..{hw.max():.1f}", "8.5..14", hw.min() >= 8.49 and hw.max() <= 14.01),
         ("median |cross slope| in corridor", med, "< 0.05", med < .05),
         ("max |cross slope| in corridor", mx, "< 0.16", mx < .16),
         ("steepest 10 m grade", float(g10.min()), ">= -0.90", g10.min() >= -.90),
         ("start pad grade, z -10..8", pad, "-0.12..-0.05", -.12 <= pad <= -.05),
         ("flattest 10 m grade (after the pad)", float(run10.max()), f"<= {RULE['grade'][1] + .07:.2f}", run10.max() <= RULE["grade"][1] + .07),
         ("min vertical radius over 10 m (m)", vr, ">= 60", vr >= 60),
         ("gates", len(gates), f"{GATES_N[0]}..{GATES_N[1]}", GATES_N[0] <= len(gates) <= GATES_N[1]),
         ("first gate z", float(gz[0]), "about 60", 50 <= gz[0] <= 75),
         ("last gate to finish (m)", float(zf - gz[-1]), "<= 25", 0 <= zf - gz[-1] <= 25),
         ("gate spacing (m)", f"{sp.min():.0f}..{sp.max():.0f}", f"35..{105 if zf <= 2800 else 130}", sp.min() >= 35 and sp.max() <= (105 if zf <= 2800 else 130)),
         ("max gate |dx|", max(abs(g["dx"]) for g in gates), "<= 5", max(abs(g["dx"]) for g in gates) <= 5),
         ("gate inside a kicker's -14..+12 m", str(gate_near), "False", not gate_near),
         ("gates in the air or on a landing", flying, "0", flying == 0),
         ("turn at the first gate after a jump, |dx|", after, "<= 2.5", after <= 2.5),
         ("kickers", len(kickers), "4..24", 4 <= len(kickers) <= 24),
         ("flattest landing grade, 45 m after lip", land, f"<= {RULE['landing'] + .01:.2f}", land <= RULE["landing"] + .01),
         ("tightest radius at a jump (m)", float(1 / max(straight, 1e-9)), ">= 110", straight <= 1 / 110),
         ("fork gate index", fork_i, "pair follows", 0 <= fork_i < len(gates)),
         ("drops", len(drops), "3..8", 3 <= len(drops) <= 8),
         ("nearest tree to gate line (m)", dline, ">= 4.5", dline >= 4.5),
         ("tree islands in corridor", inside, f"<= {max(40, int(zf / 70))}", inside <= max(40, int(zf / 70))),
         ("trees in the middle of a landing", jt, "0", jt == 0),
         ("max near/far step at border (m)", seam, "< 3", seam < 3)]
    extra = dict(length=float(s[-1]), drop=float(y[0] - y[-1]), gmin=float(g10.min()), gmax=float(g10.max()))
    return c, extra


# ------------------------------------------------------------------ review pictures (needs matplotlib)
def render(r, out):
    """Review pictures: plan, long profile, cross sections, views down the run."""
    import matplotlib
    matplotlib.use("Agg")
    import matplotlib.pyplot as plt
    from matplotlib.colors import LightSource
    os.makedirs(out, exist_ok=True)
    near, far, xc, hw = r["near"].astype(np.float64), r["far"].astype(np.float64), r["xc"], r["hw"]
    zf, trees, gates, kickers, drops = r["fr"].zf, r["trees"], r["gates"], r["kickers"], r["drops"]
    H = lambda x, z: sample(near, x, z, NEAR["x0"], NEAR["z0"], 2.0, 1)
    xcf = lambda z: np.interp(z, ZL, xc)

    # plan
    ext = [-1100, 1100, -500, near_end()]
    hs = LightSource(315, 45).hillshade(near, dx=2, dy=2)
    fig, ax = plt.subplots(1, 2, figsize=(18, 13), dpi=100, gridspec_kw=dict(width_ratios=[1.3, 1]))
    for a, (xl, zl, s) in zip(ax, [((-600, 600), (-200, 1800), .6), ((-160, 160), (-80, 800), 5)]):
        a.imshow(hs, cmap="gray", origin="lower", extent=ext)
        a.contour(near, levels=np.arange(-900, 400, 20), extent=ext, colors="k", linewidths=.25)
        a.scatter(trees[:, 0], trees[:, 1], s=s, c="#1b6e33", linewidths=0)
        a.scatter(r["rocks"][:, 0], r["rocks"][:, 1], s=s * .6, c="#7a5230", linewidths=0)
        a.plot(xc, ZL, "b", lw=1)
        for o in (-1, 1):
            a.plot(xc + o * hw, ZL, "b--", lw=.5)
        a.plot([xcf(g["z"]) + g["dx"] for g in gates], [g["z"] for g in gates], "ro", ms=4)
        for k in kickers:
            a.plot(xcf(k["z"]) + k["dx"], k["z"], "m^", ms=8)
        for d in drops:
            a.plot(xcf(d["z"]), d["z"], "ys", ms=7)
        a.set_xlim(*xl), a.set_ylim(*zl), a.set_aspect("equal")
        a.set_xlabel("x (rider's right) m"), a.set_ylabel("z (down the run) m")
    plt.tight_layout(), plt.savefig(f"{out}/plan.png"), plt.close()

    # long profile
    z = np.arange(-100, zf + 260, 1.0)
    y = H(xcf(z), z)
    raw = sample(r["raw"].astype(np.float64), xcf(z), z, -1100.0, -500.0, 1.0)
    fig, ax = plt.subplots(2, 1, figsize=(16, 8), dpi=100, sharex=True)
    ax[0].plot(z, raw, "0.6", lw=1, label="lidar ground"), ax[0].plot(z, y, "b", lw=1, label="snow")
    ax[1].plot(z, np.gradient(y), "b", lw=1)
    for a in ax:
        for g in gates:
            a.axvline(g["z"], color="r", lw=.4)
        for k in kickers:
            a.axvline(k["z"], color="m", lw=1.2)
        for d in drops:
            a.axvline(d["z"], color="y", lw=2)
        a.axvline(zf, color="k")
        a.grid(alpha=.3)
    ax[0].legend(), ax[1].set_ylabel("grade")
    plt.tight_layout(), plt.savefig(f"{out}/profile.png"), plt.close()

    # cross sections
    zs = np.arange(0, zf + 1, 200.0)
    fig, ax = plt.subplots(len(zs), 1, figsize=(12, 2.1 * len(zs)), dpi=90)
    for a, q in zip(ax, zs):
        x = xcf(q) + np.arange(-60, 60.1, 1.0)
        a.plot(x, sample(r["raw"].astype(np.float64), x, q + 0 * x, -1100.0, -500.0, 1.0), "0.6", label="lidar")
        a.plot(x, H(x, q + 0 * x), "b", label="snow")
        for o in (-1, 1):
            a.axvline(xcf(q) + o * np.interp(q, ZL, hw), color="b", ls="--", lw=.6)
        a.set_title(f"z = {q:.0f}"), a.set_aspect("equal", adjustable="datalim"), a.grid(alpha=.3)
    plt.tight_layout(), plt.savefig(f"{out}/sections.png"), plt.close()

    view(r, out, "view_start.png", 0.0, 6.0)
    view(r, out, "view_mid.png", zf * .5, 5.0)


def view(r, out, name, z0, up):
    """Heightfield ray march over near and far data, with the trees as dark spikes."""
    from matplotlib import image
    near, far = r["near"].astype(np.float32), r["far"].astype(np.float32)
    W, Hh = 960, 440
    f = W / 2 / np.tan(np.radians(80) / 2)
    cx = float(np.interp(z0, ZL, r["xc"]))
    cy = float(sample(near, np.array([cx]), np.array([z0]), NEAR["x0"], NEAR["z0"], 2.0)[0]) + up
    pitch = np.radians(-14)
    u = (np.arange(W) - W / 2) / f
    v = (Hh / 2 - np.arange(Hh)) / f
    U, V = np.meshgrid(u, v)
    dz = np.cos(pitch) - V * np.sin(pitch)
    dy = np.sin(pitch) + V * np.cos(pitch)
    d = np.stack((U, dy, dz), -1).astype(np.float32)
    d /= np.linalg.norm(d, axis=-1, keepdims=True)
    d = d.reshape(-1, 3)
    N = len(d)
    hit = np.full(N, np.inf, np.float32)
    live = np.arange(N)
    t = 2.0

    def height(x, z):
        inn = (np.abs(x) < 1099) & (z > -499) & (z < 2299)
        h = sample(far, x, z, FAR["x0"], FAR["z0"], FAR["cell"])
        h[inn] = sample(near, x[inn], z[inn], NEAR["x0"], NEAR["z0"], 2.0)
        return h

    while t < 30000 and len(live):
        dd = d[live]
        below = cy + dd[:, 1] * t < height(cx + dd[:, 0] * t, z0 + dd[:, 2] * t)
        hit[live[below]] = t
        live = live[~below]
        t += max(1.2, t * .009)
    ok = np.isfinite(hit)
    px, pz = cx + d[ok, 0] * hit[ok], z0 + d[ok, 2] * hit[ok]
    e = np.maximum(2.0, hit[ok] * .004)
    gx = (height(px + e, pz) - height(px - e, pz)) / (2 * e)
    gz = (height(px, pz + e) - height(px, pz - e)) / (2 * e)
    el, az = np.radians(r["sun"][0] + 8), np.radians(r["sun"][1]) - r["fr"].theta
    sun = np.array([np.cos(el) * np.sin(az), np.sin(el), np.cos(el) * np.cos(az)])
    nrm = np.stack((-gx, np.ones_like(gx), -gz), -1)
    nrm /= np.linalg.norm(nrm, axis=-1, keepdims=True)
    lit = .45 + .65 * np.clip(nrm @ sun, 0, 1)
    col = np.array([.92, .94, 1.0]) * lit[:, None]
    rock = np.clip((np.hypot(gx, gz) - .8) * 3, 0, 1)[:, None]
    col = col * (1 - rock) + np.array([.3, .28, .28]) * rock
    fog = (1 - np.exp(-hit[ok] / 14000))[:, None]
    col = col * (1 - fog) + np.array([.62, .72, .86]) * fog
    img = np.zeros((N, 3)) + np.array([.45, .62, .88])
    img[ok] = col
    img = img.reshape(Hh, W, 3)
    depth = np.where(ok, hit, 1e9).reshape(Hh, W) * d[:, 2].reshape(Hh, W)
    cp, sp = np.cos(pitch), np.sin(pitch)
    T = r["trees"]
    rx, rz = T[:, 0] - cx, T[:, 1] - z0
    ry = sample(near, T[:, 0], T[:, 1], NEAR["x0"], NEAR["z0"], 2.0) - cy
    cam_z = rz * cp + ry * sp
    for i in np.argsort(-cam_z):
        if cam_z[i] < 4 or cam_z[i] > 2500:
            continue
        yc_ = ry[i] * cp - rz[i] * sp
        sx = W / 2 + f * rx[i] / cam_z[i]
        sy = Hh / 2 - f * yc_ / cam_z[i]
        ph = f * T[i, 2] / cam_z[i]
        if sx < -50 or sx > W + 50 or sy < 0 or sy - ph > Hh:
            continue
        for row in range(max(0, int(sy - ph)), min(Hh, int(sy) + 1)):
            half = max(.5, .22 * ph * (row - (sy - ph)) / max(ph, 1))
            a, b = max(0, int(sx - half)), min(W, int(sx + half) + 1)
            if a < b:
                m = depth[row, a:b] > rz[i] - 3
                fg = 1 - np.exp(-cam_z[i] / 9000)
                img[row, a:b][m] = np.array([.08, .17, .13]) * (1 - fg) + np.array([.62, .72, .86]) * fg
    image.imsave(f"{out}/{name}", np.clip(img, 0, 1))


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("config")
    ap.add_argument("--terrain", required=True)
    ap.add_argument("--out", required=True)
    ap.add_argument("--review", help="also write review pictures into this folder (needs matplotlib, about 40 s more)")
    a = ap.parse_args()
    with open(a.config, "rb") as f:
        cfg = tomllib.load(f)
    r = bake(cfg, a.terrain, a.out)
    if a.review:
        render(r, a.review)


if __name__ == "__main__":
    main()
