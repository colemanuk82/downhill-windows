#!/usr/bin/env python3
"""Bake the open mountains: a whole face, ridden anywhere, shaped on a real one (Copernicus GLO-30).

    python3 windows/tools/make_open.py windows/courses/src/open_ID.py --terrain DIR --out windows/courses [--review DIR]

The map file is Python: it sets a dict MAP (see src/open_*.py). The real mountain gives the views and the broad relief; the
long profile, every spine, gully, cliff and route is invented. Writes ID.dhc, ID.course, ID.json and prints pass or FAIL.
The far mountains and the near ground come from one function, so they cannot meet in a wall.
"""
import argparse, heapq, json, os, runpy, struct, sys
import numpy as np
from scipy import ndimage as ndi
from scipy.interpolate import PchipInterpolator
from scipy.spatial import cKDTree

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bake_course as B
import make_world as W

ss = B.ss
CELL, X0, Z0, NX = 2.0, -1100.0, -500.0, 1101
CROWN = 0.22                    # grade of the cloud shoulder where one stage hands over to the next
JOIN = 250.0                    # its length each side of the join
EDGE = 140.0                    # the near grid hands over to the far one across this


# ------------------------------------------------------------------ the broad mountain, one function for near and far
class Base:
    def __init__(self, m, G):
        self.m, self.G = m, G
        zf = self.zf = float(m["finish"])
        z = self.z = np.arange(-1600.0, zf + 1500, 4.0)
        k = np.array(m["grades"], float)
        g = -np.interp(z, k[:, 0], k[:, 1])
        if m.get("join_in"):
            g = np.where(z < JOIN, CROWN, g)
        if m.get("join_out"):
            g = np.where(z > zf - JOIN, CROWN, g)
        g = ndi.gaussian_filter1d(g, 40 / 4, mode="nearest")
        if m.get("join_in"):
            g = np.where(z < JOIN - 60, CROWN, g)
        if m.get("join_out"):
            g = np.where(z > zf - JOIN + 60, CROWN, g)
        if m.get("crest"):                                   # a summit: the ground falls away behind you too
            g = g + (m["crest"] - g) * (1 - ss(-90, -15, z))
        y = -np.concatenate(([0], np.cumsum(.5 * (g[1:] + g[:-1]) * 4)))       # g is positive going down
        X, Z = np.meshgrid(np.arange(-400.0, 401, 40), z)
        M = ndi.gaussian_filter1d(np.median(G(X, Z), axis=1), 150 / 4, mode="nearest")
        a = m.get("anchor", 0.0)
        self.D = y - np.interp(a, z, y) + np.interp(a, z, M) + m.get("lift", 0.0)
        self.M = M
        self.design = y

    def __call__(self, x, z):
        x, z = np.broadcast_arrays(np.asarray(x, float), np.asarray(z, float))
        zf, m = self.zf, self.m
        g = self.G(x, z)
        d, mm = np.interp(z, self.z, self.D), np.interp(z, self.z, self.M)
        c = m.get("relief", .22) + (1 - m.get("relief", .22)) * ss(1000, 3000, np.abs(x))
        h = d + (g - mm) * c
        # the shoulder in the cloud: the same section at both ends of every stage, whatever the mountain does
        sh = d + 45 * ss(160, 750, np.abs(x)) ** 1.0
        w = np.zeros(x.shape)
        if m.get("join_in"):
            w = np.maximum(w, 1 - ss(JOIN + 20, JOIN + 520, z))
        if m.get("join_out"):
            w = np.maximum(w, ss(zf - JOIN - 520, zf - JOIN - 20, z))
        w *= 1 - ss(1000, 2400, np.abs(x))
        h = h + (sh - h) * w
        env = (1 - ss(1200, 3000, np.abs(x))) * (1 - ss(zf + 900, zf + 4000, z)) * ss(-4500, -1300, z)
        out = g + (h - g) * env
        return out

    def calm(self, z):
        """1 on open mountain, 0 on a shoulder, where nothing may be built."""
        a = np.ones(np.shape(z))
        if self.m.get("join_in"):
            a = a * ss(JOIN + 40, JOIN + 320, z)
        if self.m.get("join_out"):
            a = a * (1 - ss(self.zf - JOIN - 320, self.zf - JOIN - 40, z))
        return a


# ------------------------------------------------------------------ shaping
class Face:
    """The near grid and the shapes put on it. Every shape is a height added; cliffs also mark where they are."""

    def __init__(self, base, nz):
        self.b = base
        self.x = X0 + CELL * np.arange(NX)
        self.z = Z0 + CELL * np.arange(nz)
        self.add = np.zeros((nz, NX), np.float32)
        self.cliff = np.zeros((nz, NX), bool)
        self.drop = np.zeros((nz, NX), bool)                 # little cornice drops
        self.bare = np.zeros((nz, NX), bool)                 # rock spines: as cliffs to the easing, but boulders lie on them
        self.stones = []                                     # (x, z, size) placed by hand, on top of the scattered ones

    def clutter(self, rng, z0, z1, mix, keep=(), step=(125.0, 140.0), wide=860.0, rocky=False):
        """Something within reach of the rider wherever he is: one thing in every patch of the face, by the shares in mix.
        rib = a rock spine standing above head height, rocks = a boulder field, lip = a wind lip, gut = a walled gully.
        keep = [(x, z, radius)] left clear. rocky: the spines are bare rock, which the easing leaves standing."""
        names, share = list(mix), np.array([mix[k] for k in mix], float)
        share /= share.sum()
        for row, z in enumerate(np.arange(z0, z1, step[1])):
            for x in np.arange(-wide + (row % 2) * step[0] / 2, wide + 1, step[0]):
                cx, cz = x + rng.uniform(-.35, .35) * step[0], z + rng.uniform(-.35, .35) * step[1]
                kind = names[rng.choice(len(names), p=share)]
                if any(np.hypot(cx - a, cz - b) < r for a, b, r in keep):
                    continue
                lean, long_ = rng.uniform(-.55, .55), rng.uniform(80, 170)
                ends = np.array([cz - long_ / 2, cz, cz + long_ / 2])
                xs = cx + lean * (ends - cz) + np.array([0, rng.uniform(-14, 14), 0])
                if kind in ("rib", "gut"):
                    h = rng.uniform(5.0, 10.0) * (1 if kind == "rib" else -.75)
                    w = abs(h) * 2.2 + (4 if kind == "gut" else 1)
                    was = self.add.copy() if rocky and kind == "rib" else None
                    self.spur([(a, b, w, h) for a, b in zip(ends, xs)], p=1.25, soft=False, wander=5.0, seed=int(rng.integers(1, 999)),
                              ends=(long_ * .4, long_ * .25))
                    if was is not None:
                        self.bare |= self.add - was > 1.0
                    if kind == "rib":
                        for t in rng.uniform(.15, .8, int(long_ / 7)):
                            zz = ends[0] + t * long_
                            self.stones.append((np.interp(zz, ends, xs) + rng.uniform(-3, 3), zz, rng.uniform(.9, 2.8)))
                elif kind == "rocks":
                    for _ in range(int(rng.integers(12, 30))):
                        self.stones.append((cx + rng.normal(0, 16), cz + rng.normal(0, 22), float(rng.uniform(.6, 1.6) + 2.0 * rng.random() ** 4)))
                elif kind == "lip":
                    self.roll(cx, cz, rng.uniform(16, 40), rng.uniform(1.8, 3.0), carry=70.0)

    def play(self, rng, z0, z1, keep=(), step=(46.0, 92.0), wide=860.0):
        """Something to use every few seconds on any line: wind lips, rollers, cornice drops, boulders with a ramp of
        snow, little gullies and quarter-pipes. Snow and rock only. keep = [(x, z, radius)] left clear."""
        for row, z in enumerate(np.arange(z0, z1, step[1])):
            for x in np.arange(-wide + (row % 2) * step[0] / 2, wide + 1, step[0]):
                cx, cz = float(x + rng.uniform(-.4, .4) * step[0]), float(z + rng.uniform(-.4, .4) * step[1])
                kind = rng.choice(6, p=[.22, .18, .2, .16, .1, .14])
                if any(np.hypot(cx - a, cz - b) < r for a, b, r in keep):
                    continue
                if kind == 0:                                  # wind lip
                    self.roll(cx, cz, rng.uniform(11, 20), rng.uniform(1.6, 2.6), carry=40.0)
                elif kind == 1:                                # a run of two or three rollers
                    for i in range(int(rng.integers(2, 4))):
                        self.knob(cx + rng.uniform(-3, 3), cz + 17 * i, 11, 5.0, rng.uniform(1.0, 1.7))
                elif kind == 2:                                # cornice drop
                    half = rng.uniform(9, 17)
                    self.cliffband(cz, cx - half, cx + half, rng.uniform(2.2, 4.6), wave=3.0, seed=int(rng.integers(1, 999)),
                                   carry=34.0, mark=self.drop, edge=(10.0, 6.0))
                elif kind == 3:                                # boulders, the snow banked up to one of them
                    self.knob(cx, cz - 4, 4.0, 5.0, rng.uniform(1.0, 1.6))
                    for i in range(int(rng.integers(2, 6))):
                        self.stones.append((cx + rng.uniform(-7, 7) + (i > 0) * 5, cz + 3 + rng.uniform(-2, 9), float(rng.uniform(.8, 2.2))))
                elif kind == 4:                                # little gully
                    lean = rng.uniform(-.3, .3)
                    self.ridge([(cz - 30, cx - 30 * lean), (cz, cx + rng.uniform(-4, 4)), (cz + 30, cx + 30 * lean)], -2.6, 9.0, ends=18, p=1.3, wander=2,
                               seed=int(rng.integers(1, 999)))
                else:                                          # a bank to carve up, slanting across
                    lean = rng.choice((-1.0, 1.0)) * rng.uniform(.3, .6)
                    self.ridge([(cz - 22, cx - 22 * lean), (cz + 22, cx + 22 * lean)], rng.uniform(2.4, 3.6), 9.0, ends=14, p=1.2,
                               seed=int(rng.integers(1, 999)))

    def window(self, x0, x1, z0, z1):
        i = slice(*np.searchsorted(self.x, [x0, x1]))
        j = slice(*np.searchsorted(self.z, [z0, z1]))
        X, Z = np.meshgrid(self.x[i], self.z[j])
        return (j, i), X, Z

    def ridge(self, pts, h, w, ends=150.0, p=1.5, soft=False, wander=0.0, seed=1):
        """A spine (h > 0) or a gully (h < 0) along pts = [(z, x), ...], w half wide, eased in and out over `ends`."""
        k = np.array(pts, float)
        z0, z1 = k[0, 0], k[-1, 0]
        far = np.abs(k[:, 1]).max() + w + wander + 20
        near = k[:, 1].min() - w - wander - 20
        s, X, Z = self.window(max(near, -far), far if k[:, 1].max() + w + wander + 20 > far else k[:, 1].max() + w + wander + 20, z0, z1)
        if not X.size:
            return
        curve = PchipInterpolator(k[:, 0], k[:, 1], extrapolate=True)
        xc = curve(Z)
        if wander:
            xc = xc + wander * W.Noise(seed)(Z / 90.0, 0 * Z + seed)
        u = np.clip(np.abs(X - xc) / w, 0, 1)
        r = (np.sqrt(u * u + .022) - .1483) / .8627              # a crest rounded enough to ride over
        shape = (1 - u * u) ** 2 if soft else (1 - np.clip(r, 0, 1)) ** p
        e = min(ends, (z1 - z0) / 2)
        self.add[s] += (h * shape * ss(z0, z0 + e, Z) * (1 - ss(z1 - e, z1, Z))).astype(np.float32)

    def spur(self, rows, p=1.5, soft=True, wander=0.0, seed=1, ends=(150.0, 150.0), saddles=()):
        """A ridge or valley that may bend, widen, grow and die out: rows of (z, x, half width, height), height < 0 a valley.
        ends: the length it grows over at the top and fades over at the bottom. saddles: (z, share taken off, half length)."""
        k = np.array(rows, float)
        z0, z1 = k[0, 0], k[-1, 0]
        reach = k[:, 2].max() + wander + 40
        s, X, Z = self.window(k[:, 1].min() - reach, k[:, 1].max() + reach, z0, z1)
        if not X.size:
            return
        zz = Z[:, 0]
        xc, w, h = (PchipInterpolator(k[:, 0], k[:, i])(zz)[:, None] for i in (1, 2, 3))
        if wander:
            xc = xc + wander * W.Noise(seed)(Z / 110.0, 0 * Z + seed)
        h = h * (ss(z0, z0 + ends[0], zz) * (1 - ss(z1 - ends[1], z1, zz)))[:, None]
        for sz, share, half in saddles:
            h = h * (1 - share * np.exp(-((zz - sz) / half) ** 2))[:, None]
        u = np.clip(np.abs(X - xc) / w, 0, 1)
        r = (np.sqrt(u * u + .022) - .1483) / .8627
        shape = (1 - u * u) ** 2 if soft else (1 - np.clip(r, 0, 1)) ** p
        self.add[s] += (h * shape).astype(np.float32)

    def benches(self, amp=110.0, across=330.0, seed=3, ease=700.0):
        """Bend the long profile's benches and roll-overs across the face, so they do not run straight from side to side."""
        zf = self.b.zf
        w = amp * W.Noise(seed)(self.x / across, 0 * self.x + seed) * 1.6
        k = ss(350, 350 + ease, self.z) * (1 - ss(zf - 350 - ease, zf - 350, self.z))
        D = lambda v: np.interp(v, self.b.z, self.b.D)
        self.add += (D(self.z[:, None] + w[None, :] * k[:, None]) - D(self.z)[:, None]).astype(np.float32)

    def knob(self, x, z, rx, rz, h):
        s, X, Z = self.window(x - 3 * rx, x + 3 * rx, z - 3 * rz, z + 3 * rz)
        self.add[s] += (h * np.exp(-((X - x) / rx) ** 2 - ((Z - z) / rz) ** 2)).astype(np.float32)

    def cliffband(self, z, x0, x1, h, gaps=(), wave=25.0, seed=5, carry=220.0, mark=None, edge=(60.0, 40.0)):
        """A step of h metres across the face from x0 to x1. gaps = [(x, half width, length)] are chutes through it."""
        s, X, Z = self.window(x0 - edge[0], x1 + edge[0], z - carry - wave - 40, z + carry + wave + 40)
        n = W.Noise(seed)
        zc = z + wave * n(X / 130.0, 0 * X + 3) + .25 * wave * n(X / 37.0, 0 * X + 9)
        t = Z - zc
        half = np.full(X.shape, 1.6)
        for gx, gw, gl in gaps:
            a = 1 - ss(gw, gw + 7, np.abs(X - gx))
            half = half + (gl / 2 - half) * a
        side = ss(x0 - .85 * edge[0], x0 + .75 * edge[1], X) * (1 - ss(x1 - .75 * edge[1], x1 + .85 * edge[0], X))
        step = np.clip(t / (2 * half) + .5, 0, 1)
        ease = 1 - ss(0, carry, np.abs(t))
        self.add[s] += (h * side * (np.where(t < 0, 0.0, -1.0) * 0 + .5 - step) * np.where(np.abs(t) < half, 1.0, ease)).astype(np.float32)
        (self.cliff if mark is None else mark)[s] |= (np.abs(t) < half + (7 if mark is None else 3)) & (side > .03) & (h / (2 * half) > .24)      # to the very ends: half a cliff eased steps

    def roll(self, x, z, w, h=3.0, carry=120.0):
        """A natural jump: a sharp convex break, w half wide."""
        s, X, Z = self.window(x - w - 30, x + w + 30, z - carry, z + carry)
        t = Z - z + .0035 * (X - x) ** 2 * 0
        half = 6.0
        side = 1 - ss(w * .6, w + 20, np.abs(X - x))
        step = np.clip(t / (2 * half) + .5, 0, 1)
        ease = 1 - ss(half, carry, np.abs(t))
        self.add[s] += (h * side * (.5 - step) * ease).astype(np.float32)


def flood(h, mask, seeds, eps):
    """Priority flood: the lowest surface not under h on which every cell in mask runs down to the seeds."""
    nz, nx = h.shape
    a = h.astype(np.float64).ravel().tolist()
    open_ = mask.ravel().tolist()
    out = list(a)
    q = []
    for i in np.flatnonzero(seeds.ravel()).tolist():
        open_[i] = False
        q.append((a[i], i))
    heapq.heapify(q)
    near = [(-nx - 1, 1.414 * eps), (-nx, eps), (-nx + 1, 1.414 * eps), (-1, eps), (1, eps), (nx - 1, 1.414 * eps), (nx, eps), (nx + 1, 1.414 * eps)]
    pop, push, n = heapq.heappop, heapq.heappush, nz * nx
    while q:
        v, i = pop(q)
        for d, e in near:
            j = i + d
            if 0 <= j < n and open_[j]:
                open_[j] = False
                w = a[j] if a[j] > v + e else v + e
                out[j] = w
                push(q, (w, j))
    return np.array(out, np.float32).reshape(h.shape)


def tame(surf, cliffy, feather=0, turns=0, built=None):
    """Ease whatever is steeper than a board can hold, the named cliffs aside."""
    # feather: cells inside a cliff's mask over which the easing dies away, so eased ground never stands off a frozen edge
    free = (1 - ss(0, feather, ndi.distance_transform_edt(cliffy))).astype(np.float32) if feather else (~cliffy).astype(np.float32)
    if built is not None:                                    # tunnels, halfpipes and gorges keep every wall they were given
        free[built] = 0
    for _ in range(turns or (150 if feather else 90)):
        gz, gx = np.gradient(surf, CELL)
        hot = (np.hypot(gx, gz) > .86) & ~cliffy
        for axis in (0, 1):                                  # and no sudden steps
            bend = np.abs(np.roll(surf, 1, axis) - 2 * surf + np.roll(surf, -1, axis))
            bend[[0, -1]] = 0
            bend[:, [0, -1]] = 0
            hot |= (bend > .9) & ~cliffy
        if not hot.any():
            break
        soft = np.clip(ndi.gaussian_filter(ndi.binary_dilation(hot, iterations=4).astype(np.float32), 3.0), 0, 1) * free
        soft = ndi.gaussian_filter(soft, 1.5)
        surf = np.where(free == 0, surf, surf + soft * (ndi.gaussian_filter(surf, 2.5) - surf)).astype(np.float32)
    return surf


# ------------------------------------------------------------------ the things a run is known by
def along(surf, P):
    """A path's own long profile on the ground as it is, kept falling."""
    y = B.sample(surf.astype(np.float64), P.x, P.z, X0, Z0, CELL)
    y = ndi.gaussian_filter1d(y, 6.0, mode="nearest")
    return np.minimum.accumulate(y + .1 * P.s) - .1 * P.s


def nearest(face, P, pad, z0, z1):
    """The window of the grid round a path between z0 and z1, each cell's distance to it and nearest point on it."""
    q = (P.z >= z0 - pad) & (P.z <= z1 + pad)
    s, X, Z = face.window(P.x[q].min() - pad, P.x[q].max() + pad, z0, z1)
    d, k = cKDTree(np.stack((P.x, P.z), 1)).query(np.stack((X.ravel(), Z.ravel()), 1), workers=-1)
    return s, X, Z, d.reshape(X.shape), k.reshape(X.shape)


def canyon(face, surf, cliffy, P, z0, z1, flat, radius, high):
    """A natural halfpipe: flat floor, round transitions, a deck at the top that eases back into the hill."""
    reach = float(np.sqrt(radius ** 2 - (radius - high) ** 2))
    y = along(surf, P)
    s, X, Z, d, k = nearest(face, P, flat + reach + 50, z0, z1)
    env = ss(z0, z0 + 110, Z) * (1 - ss(z1 - 110, z1, Z))
    u = np.clip(d - flat, 0, reach)
    want = y[k] + env * (radius - np.sqrt(radius ** 2 - u ** 2))
    a = (1 - ss(flat + reach + 5, flat + reach + 66, d)) * ss(z0 - 1, z0 + 50, Z) * (1 - ss(z1 - 50, z1 + 1, Z))
    surf[s] = (surf[s] + a * (want - surf[s])).astype(np.float32)
    cliffy[s] |= (d < flat + reach + 8) & (env > .15)          # floor too: easing near a wall only drags it up


def cave(face, surf, cliffy, P, z0, z1, width, high, drop=8.0, lead=False, walls=None):
    """A trench for the engine to roof: in through a frozen fall (a step down), out of a hole in a cliff on to a drop.
    lead: instead of the step, a gully that deepens over 100 m and widens uphill to gather riders in, and the cliff at
    the far end only over the mouth, the snow to either side running down gently."""
    depth = high + 1.5
    zo = z1 + 8 if lead else z1                               # a short open notch past the roof, so a slanting exit keeps its walls
    y = along(surf, P)
    top = z0 - (110 if lead else 45)
    s, X, Z, d, k = nearest(face, P, width / 2 + 30, top, zo)
    sink = depth * ss(top, z0 - 6, Z) if lead else .45 * depth * ss(z0 - 45, z0 - 3, Z) + .55 * depth * ss(z0 - 2, z0 + 2, Z)
    half = width / 2 + (11.0 * (1 - ss(z0 - 90, z0 - 15, Z)) if lead else 0)
    a = (1 - ss(half + .5, half + 4, d)) * (Z <= zo) * (Z >= top)
    surf[s] = (surf[s] + a * np.minimum(0, y[k] - sink - surf[s])).astype(np.float32)
    cliffy[s] |= (d < half + 10) & (Z > top - 1) & (Z <= zo + 4)
    if walls is not None and lead:
        walls[s] |= (d < half + 8) & (Z > top - 1) & (Z <= zo + 1)
    # the cliff it comes out of
    s, X, Z, d, k = nearest(face, P, 170, zo - 18, z1 + 330)
    off = np.abs(X - P.xf(Z))
    edge = ss(zo - 1, zo + 2.5, Z)
    if lead:
        s, X, Z = nearest(face, P, 170, zo - 18, z1 + 330)[:3]
        off = np.abs(X - P.xf(Z))
        wide = ss(width / 2 + 8, width / 2 + 36, off)
        edge = (1 - wide) * ss(zo - 1, zo + 2.5, Z) + wide * ss(zo, zo + 150, Z)          # the banks stand to the very end
    fall = (depth + drop) * edge * (1 - ss(z1 + 30, z1 + 330, Z)) * (1 - ss(45, 150, off))
    surf[s] = (surf[s] - fall).astype(np.float32)
    cliffy[s] |= (np.abs(Z - zo) < 14) & (off < (width / 2 + 38 if lead else 140))


def arch(face, surf, cliffy, P, z0, z1, width, high):
    """A short roofed passage that is no trench: the floor stays on the hill, level across, and two banks higher than the
    roof stand beside it, opening into a funnel above. Missing it costs nothing: the open snow runs past outside."""
    tall = high + 2.0
    y = along(surf, P)
    s, X, Z, d, k = nearest(face, P, width / 2 + 60, z0 - 110, z1 + 50)
    half = width / 2 + .5 + 12.0 * (1 - ss(z0 - 85, z0 - 20, Z))              # the funnel
    rise = tall * ss(z0 - 92, z0 - 60, Z) * (1 - ss(z1 + 2, z1 + 40, Z))
    u = d - half
    a = ss(z0 - 105, z0 - 85, Z) * (1 - ss(z1 + 15, z1 + 45, Z)) * (1 - ss(half + 16, half + 44, d))
    bank = rise * ss(0, 4.5, u) * (1 - ss(12, 40, u))
    want = y[k] + bank
    inner = 1 - ss(half + 6, half + 14, d)
    surf[s] = (surf[s] + a * np.where(inner > 0, inner * (want - surf[s]) + (1 - inner) * np.maximum(0, want - surf[s]) * (bank > 0),
                                      np.maximum(0, want - surf[s]) * (bank > 0))).astype(np.float32)
    cliffy[s] |= (a > .5) & (u < 42) & (rise > .5) | (d < half + 6) & (Z > z0 - 90) & (Z < z1 + 30)


def road(face, surf, cliffy, P, zr, wide=14.0):
    """A forest road cut level across the hill: a bank to jump from, the road below."""
    s, X, Z = face.window(P.xf(zr) - 90, P.xf(zr) + 90, zr - 2, zr + wide)
    level = B.sample(surf.astype(np.float64), X[0], 0 * X[0] + zr + wide, X0, Z0, CELL)[None, :]
    a = (1 - ss(45, 85, np.abs(X - P.xf(zr)))) * ss(zr - 2, zr + 1, Z)
    surf[s] = (surf[s] + a * np.minimum(0, level - surf[s])).astype(np.float32)
    cliffy[s] = True


def gorge(face, surf, cliffy, g, zf):
    """A cut right across: straight edges at z and z + gap from x0 to x1, the far side raised a little for a long steep
    landing. Its bed falls toward -x and +z, and leaves by a channel (`out` = [(z, x), ...]) that comes out lower down."""
    z0, gap, x0, x1, deep = g["z"], g["gap"], g["x0"], g["x1"], g["depth"]
    s, X, Z = face.window(x0 - 60, x1 + 60, z0 + gap, z0 + gap + 120)
    surf[s] += (g.get("lift", 4.0) * (1 - ss(5, 115, Z - z0 - gap)) * ss(x0 - 55, x0 - 10, X) * (1 - ss(x1 + 10, x1 + 55, X))).astype(np.float32)
    top = float(B.sample(surf.astype(np.float64), np.array([g["jump"]]), np.array([z0 - 1.0]), X0, Z0, CELL)[0])
    bed = lambda x, z: top - deep + .16 * (x - x0) - .12 * (z - z0 - gap / 2)
    s, X, Z = face.window(x0 - 6, x1 + 14, z0 - 4, z0 + gap + 4)
    a = ss(0, 2.0, Z - z0) * ss(0, 2.0, z0 + gap - Z) * (1 - ss(x1, x1 + 10, X)) * ss(x0 - 5, x0, X)
    surf[s] = (surf[s] + a * np.minimum(0, bed(X, Z) - surf[s])).astype(np.float32)
    s, X, Z = face.window(x0 - 50, x1 + 50, z0 - 20, z0 + gap + 18)
    cliffy[s] = True
    k = np.array([(z0 + gap / 2, x0 + 10)] + list(g["out"]), float)
    n = max(2, int(np.hypot(*np.diff(k, axis=0).T).sum() / 2))
    u = np.linspace(0, len(k) - 1, n)
    pz, px = (PchipInterpolator(np.arange(len(k)), k[:, i])(u) for i in (0, 1))
    ps = np.concatenate(([0], np.cumsum(np.hypot(np.diff(pz), np.diff(px)))))
    s, X, Z = face.window(px.min() - 50, px.max() + 50, pz.min() - 30, pz.max() + 30)
    d, i = cKDTree(np.stack((px, pz), 1)).query(np.stack((X.ravel(), Z.ravel()), 1), workers=-1)
    d, i = d.reshape(X.shape), i.reshape(X.shape)
    floor = bed(x0 + 10, z0 + gap / 2) - .11 * ps[i]
    wide = np.clip(np.maximum(0, surf[s] - floor) * 1.3, 8, 45)          # the deeper, the wider the banks
    a = 1 - ss(10, 10 + wide, d)
    a *= ((Z > z0 + gap - 1) | (X < x0 + 2))                                     # the lips stay straight
    surf[s] = (surf[s] + a * np.minimum(0, floor - surf[s])).astype(np.float32)
    cliffy[s] |= d < 64 + wide
    g["path"] = (pz, px)


def in_gorge(m, x, z, pad=0.0):
    """True over a gorge, or in the channel that leaves it."""
    x, z = np.asarray(x, float), np.asarray(z, float)
    out = np.zeros(x.shape, bool)
    for g in m.get("gorges", []):
        out |= (x > g["x0"] - pad - 4) & (x < g["x1"] + pad + 10) & (z > g["z"] - pad) & (z < g["z"] + g["gap"] + pad)
        pz, px = g["path"]
        d = cKDTree(np.stack((px, pz), 1)).query(np.stack((x.ravel(), z.ravel()), 1))[0].reshape(x.shape)
        out |= d < 14 + pad
    return out


def landings(surf, face, kicks, skip):
    """Under every jump a landing steep enough: where the face is flat there, a wedge is taken out of it."""
    for k in kicks:
        z0, x0 = k[0], k[1]
        if any(abs(z0 - v) < 2 for v in skip):
            continue
        h = B.sample(surf.astype(np.float64), np.array([x0, x0]), np.array([z0 + 2.0, z0 + 40.0]), X0, Z0, CELL)
        short = .29 - (h[0] - h[1]) / 38.0
        if short <= 0:
            continue
        s, X, Z = face.window(x0 - 60, x0 + 60, z0, z0 + 320)
        cut = short * 46 * ss(0, 44, Z - z0) * (1 - ss(52, 300, Z - z0)) * (1 - ss(12, 58, np.abs(X - x0)))
        surf[s] -= cut.astype(np.float32)


# ------------------------------------------------------------------ routes
class Route:
    def __init__(self, r, zf):
        self.name, self.grade = r["name"], r["grade"]
        k = np.array(r["pts"], float)                        # z, x, half width
        z = self.z = np.arange(k[0, 0], k[-1, 0] + .1, 2.0)
        x = PchipInterpolator(k[:, 0], k[:, 1])(z)
        x = ndi.gaussian_filter1d(x, 14 / 2.0, mode="nearest")
        self.x = x + (k[0, 1] - x[0]) * (1 - ss(k[0, 0], k[0, 0] + 80, z)) + (k[-1, 1] - x[-1]) * ss(k[-1, 0] - 80, k[-1, 0], z)
        self.hw = ndi.gaussian_filter1d(np.interp(z, k[:, 0], k[:, 2]), 20 / 2.0, mode="nearest")
        self.d1 = np.gradient(self.x, 2.0)
        self.s = np.concatenate(([0], np.cumsum(np.hypot(2.0, np.diff(self.x)))))
        self.r = r

    def xf(self, z):
        return np.interp(z, self.z, self.x)


def groom(face, surf, routes, base):
    """Each route takes its long profile from the face, so two that meet agree; the ground is cut to it, level across."""
    x, z = face.x, face.z
    num, den, most = np.zeros(surf.shape), np.zeros(surf.shape), np.zeros(surf.shape, np.float32)
    bank = np.zeros(surf.shape, np.float32)
    bumps = np.zeros(surf.shape, np.float32)
    broad = ndi.gaussian_filter(surf, 14.0).astype(np.float64)    # so that runs side by side are near the same height
    for R in routes:
        y = B.sample(broad, R.x, R.z, X0, Z0, CELL)
        for z0, z1, lift in R.r.get("lift", []):             # up on a crest, the ground falling away both sides
            y = y + lift * ss(z0, z0 + 300, R.z) * (1 - ss(z1 - 300, z1, R.z))
        fall = R.r.get("fall", .11)                          # the face's own height, only never flatter than this
        yy = np.minimum.accumulate(y + fall * R.s) - fall * R.s
        yy = np.minimum(y, ndi.gaussian_filter1d(yy, 14 / 2.0, mode="nearest") + .2)
        R.y = yy
        tree = cKDTree(np.stack((R.x, R.z), 1))
        pad = 75
        i = slice(*np.searchsorted(x, [R.x.min() - pad, R.x.max() + pad]))
        j = slice(*np.searchsorted(z, [R.z[0] - 40, R.z[-1] + 40]))
        X, Z = np.meshgrid(x[i], z[j])
        dist, k = tree.query(np.stack((X.ravel(), Z.ravel()), 1), workers=-1, distance_upper_bound=pad)
        ok = np.isfinite(dist)
        dist = np.where(ok, dist, 1e4).reshape(X.shape)
        k = np.minimum(k, len(R.x) - 1).reshape(X.shape)
        core = R.hw[k] + 2.0
        h = yy[k]
        width = np.clip((1.7 if R.r.get("lift") else 2.6) * np.abs(h - surf[j, i]), 14, 60)
        a = (1 - ss(core, core + width, dist)).astype(np.float32)
        a[((k == 0) & (Z < R.z[0] - 6)) | ((k == len(R.x) - 1) & (Z > R.z[-1] + 6))] = 0
        w = a / (np.maximum(dist - core, 0) + 2.0) ** 2
        num[j, i] += w * h
        den[j, i] += w
        most[j, i] = np.maximum(most[j, i], a)
        for b in R.r.get("banks", []):                       # z0, z1, height: natural walls either side
            z0, z1, bh = b
            al = ss(z0, z0 + 60, R.z[k]) * (1 - ss(z1 - 60, z1, R.z[k]))
            wide_ = max(8.0, 1.7 * bh)
            t = np.clip((dist - core) / wide_, 0, 1)
            wall = bh * t * t * (3 - 2 * t) * (1 - ss(core + wide_ + 4, core + wide_ + 40, dist)) * al
            others = [o for o in routes if o is not R]
            near_ = wall > .05
            if near_.any():                                  # never a wall across another run
                clear = route_dist(others, X[near_], Z[near_])
                wall[near_] *= ss(3, 10, clear)
            bank[j, i] = np.maximum(bank[j, i], wall.astype(np.float32))
        for z0, z1, amp, long_ in R.r.get("rollers", []):
            al = ss(z0, z0 + 60, Z) * (1 - ss(z1 - 60, z1, Z)) * (1 - ss(core - 4, core + 6, dist))
            bumps[j, i] += (amp * np.sin(2 * np.pi * (Z - z0) / long_) * al).astype(np.float32)
        for z0, z1, amp in R.r.get("moguls", []):
            al = ss(z0, z0 + 40, Z) * (1 - ss(z1 - 40, z1, Z)) * (1 - ss(core - 4, core + 2, dist))
            u = X - R.x[k]
            bumps[j, i] += (amp * np.sin(np.pi * (u + Z * .55) / 4.6) * np.sin(np.pi * (u - Z * .55) / 4.6) * al).astype(np.float32)
    d = np.where(den > 0, num / np.maximum(den, 1e-12) - surf, 0) * most
    out = surf + ndi.gaussian_filter(d.astype(np.float32), 2.5)
    return (out + ndi.gaussian_filter(bank, 1.8) + ndi.gaussian_filter(bumps, .6)).astype(np.float32)


def route_dist(routes, x, z):
    """Distance to the nearest route's edge (negative on it)."""
    out = np.full(np.shape(x), 1e4)
    for R in routes:
        t = cKDTree(np.stack((R.x, R.z), 1))
        d, i = t.query(np.stack((x, z), 1), workers=-1, distance_upper_bound=90)
        ok = np.isfinite(d)
        out[ok] = np.minimum(out[ok], d[ok] - R.hw[i[ok]])
    return out


# ------------------------------------------------------------------ bake
def bake(m, tdir, odir):
    cid, zf, side = m["id"], float(m["finish"]), float(m["side"])
    rng = np.random.default_rng(m.get("seed", 7))
    wh = m["where"]
    B.NEAR["nz"], B.LN = 1401, 5900
    B.size_for(zf, {})
    nz = B.NEAR["nz"]
    G = W.Globe(tdir, "Copernicus_DSM_COG_10_*.tif", wh["lat"], wh["lon"], wh["heading"])
    base = Base(m, G)
    face = Face(base, nz)
    x, z = face.x, face.z
    WX, WZ = np.meshgrid(x.astype(np.float32), z.astype(np.float32))

    m["shape"](face, rng)
    smooth = base(WX, WZ).astype(np.float32)

    # ---- the small grain: rolls, and ribs down the steep faces
    n = [W.Noise(m.get("seed", 7) * 13 + i) for i in range(4)]
    soft = ndi.gaussian_filter(smooth + face.add, 10)
    gz_, gx_ = np.gradient(soft, CELL)
    slope = np.hypot(gx_, gz_).astype(np.float32)
    del soft, gz_, gx_
    grain = 1.3 * n[0](WX / 75, WZ / 75) + .45 * n[1](WX / 27, WZ / 27) + .08 * n[2](WX / 9, WZ / 9)
    across = WX + 14 * n[3](WX / 90, WZ / 90)
    rib = (1 - np.abs(n[0](across / 38 + 17, WZ / 190))) ** 2 - .55
    grain = m.get("detail", 1.0) * grain + m.get("ribs", 2.0) * 2.0 * rib * ss(.32, .65, slope)
    face.bare &= ndi.maximum_filter(slope, 9) < .7            # not on the great flanks: frozen rock there leaves ground too steep beside it
    face.drop &= ndi.maximum_filter(slope, 9) < .62
    del across, rib, slope
    keep = ((1 - ss(940, 1010, np.abs(x)))[None, :] * (base.calm(z) * ss(-200, -40, z) * (1 - ss(zf - 40, zf + 120, z)))[:, None]).astype(np.float32)
    keep_add = ((1 - ss(940, 1040, np.abs(x)))[None, :] * base.calm(z)[:, None]).astype(np.float32)
    face.cliff &= keep_add > .3
    face.bare &= keep_add > .3
    face.drop &= keep_add > .3
    surf = (smooth + face.add * keep_add + grain.astype(np.float32) * keep).astype(np.float32)
    del grain, keep, keep_add

    # nothing sharper than the grid can carry: crests are rounded, the named cliffs aside
    sharp = ndi.gaussian_filter((face.cliff | face.bare | face.drop).astype(np.float32), 3.0)
    sharp = np.clip(sharp * 3, 0, 1)
    surf = (ndi.gaussian_filter(surf, 1.6) * (1 - sharp) + surf * sharp).astype(np.float32)
    del sharp

    routes = [Route(r, zf) for r in m.get("routes", [])]
    if routes:
        surf = groom(face, surf, routes, base)

    made = {R.name: R for R in routes}
    made.update({p["name"]: Route(dict(p, grade="easy"), zf) for p in m.get("paths", [])})
    # kickers and rails may be given by route: (route, z, h, L, hw) and (type, route, z0, z1, metres off its middle)
    by = made
    m["kicks"] = [(k[1], float(by[k[0]].xf(k[1]))) + tuple(k[2:]) if isinstance(k[0], str) else tuple(k) for k in m.get("kicks", [])]
    # a rail is (type, z0, x0, z1, x1) or by run, with its heights after if it is not a low one
    m["rails"] = [(r[0], r[2], float(by[r[1]].xf(r[2])) + r[4], r[3], float(by[r[1]].xf(r[3])) + r[4]) + tuple(r[5:]) if isinstance(r[1], str) else tuple(r)
                  for r in m.get("rails", [])]

    # ---- tame what is steeper than a board can hold, the named cliffs aside
    cliffy = ndi.binary_dilation(face.cliff, iterations=4) | ndi.binary_dilation(face.bare, iterations=7) | ndi.binary_dilation(face.drop, iterations=4)
    built = np.zeros_like(cliffy)
    for on, a_, b_, flat, radius, high in m.get("canyons", []):
        canyon(face, surf, cliffy, made[on], a_, b_, flat, radius, high)
    for name, on, a_, b_, wide, high in m.get("caves", []):
        if name in m.get("arches", ()):
            arch(face, surf, cliffy, made[on], a_, b_, wide, high)
        else:
            cave(face, surf, cliffy, made[on], a_, b_, wide, high, m.get("cave_drop", {}).get(name, 8.0), name in m.get("leads", ()), built)
    for on, zr in m.get("roads", []):
        road(face, surf, cliffy, made[on], zr)
    landings(surf, face, m.get("kicks", []), [g["z"] for g in m.get("gorges", [])])
    for g in m.get("gorges", []):
        gorge(face, surf, cliffy, g, zf)
    cliffy |= built
    built = built if m.get("feather") else None
    for pz_, px_, yaw, back, on, half in m.get("pads", []):    # even ground under the things the game stands there
        fx_, fz_ = np.sin(np.radians(yaw)), np.cos(np.radians(yaw))
        at_ = np.array([-back, on])
        ya, yb = B.sample(surf.astype(np.float64), px_ + at_ * fx_, pz_ + at_ * fz_, X0, Z0, CELL)
        reach = max(back, on) + half + 40
        s, X, Z = face.window(px_ - reach, px_ + reach, pz_ - reach, pz_ + reach)
        t = (X - px_) * fx_ + (Z - pz_) * fz_
        d_ = (X - px_) * fz_ - (Z - pz_) * fx_
        a = (1 - ss(half, half + 28, np.abs(d_))) * ss(-back - 28, -back, t) * (1 - ss(on, on + 28, t))
        surf[s] = (surf[s] + a * (ya + (yb - ya) * (t + back) / (back + on) - surf[s])).astype(np.float32)
    surf = tame(surf, cliffy, m.get("feather", 0), built=built)

    # ---- no hollows: everything inside the sides runs to the finish
    dom = (np.abs(WX) <= side + 40) & (WZ >= -12) & (WZ <= zf)
    jf = int(np.searchsorted(z, zf - .1))
    seeds = np.zeros(surf.shape, bool)
    seeds[jf] = dom[jf]
    filled = flood(surf, dom, seeds, .09 * CELL)
    if os.environ.get("OPEN_DEBUG"):
        np.savez(os.environ["OPEN_DEBUG"], surf=surf, filled=filled, x=x, z=z)
    deepest = float((filled - surf)[dom].max())
    wet = float(((filled - surf)[dom] > .3).mean())
    surf = np.where(dom, filled, surf).astype(np.float32)
    mended = ndi.gaussian_filter(surf, 1.2)
    fix = ndi.binary_dilation((mended - surf > .02) & dom, iterations=2) & ~cliffy
    surf = np.where(fix, np.maximum(surf, mended), surf)
    surf = np.where(dom, flood(surf, dom, seeds, .05 * CELL), surf).astype(np.float32)
    del filled, mended, fix
    surf = tame(surf, cliffy, m.get("feather", 0), built=built)
    if face.bare.any() or face.drop.any():                                      # where frozen rock still leaves ground too steep beside it, the rock gives way
        loose = ndi.binary_dilation(face.bare | face.drop, iterations=8) & ~ndi.binary_dilation(face.cliff, iterations=4)
        for _ in range(3):
            gz, gx = np.gradient(surf, CELL)
            hot = (np.hypot(gx, gz) > .93) & ~cliffy
            if not hot.any():
                break
            cliffy &= ~(ndi.binary_dilation(hot, iterations=9) & loose & (True if built is None else ~built))
            surf = tame(surf, cliffy, m.get("feather", 0), 70, built)
    surf = np.where(dom, flood(surf, dom, seeds, .02 * CELL), surf).astype(np.float32)
    if os.environ.get("OPEN_DEBUG"):
        np.savez(os.environ["OPEN_DEBUG"] + ".end.npz", surf=surf, cliffy=cliffy, mark=face.cliff, x=x, z=z)

    # ---- the far mountains, and the near grid handed over to them at its edge
    FAR = B.FAR
    fn = FAR["n"]
    fx = FAR["x0"] + FAR["cell"] * np.arange(fn)
    fz = FAR["z0"] + FAR["cell"] * np.arange(fn)
    far = np.empty((fn, fn), np.float32)
    for j in range(0, fn, 256):
        far[j:j + 256] = base(*np.meshgrid(fx, fz[j:j + 256]))
    far_w = B.sample(far, WX, WZ, FAR["x0"], FAR["z0"], FAR["cell"]).astype(np.float32)
    bd = np.minimum(np.minimum(WX - x[0], x[-1] - WX), np.minimum(WZ - z[0], z[-1] - WZ))
    surf = (far_w + (surf - far_w) * ss(0, EDGE, bd)).astype(np.float32)
    ref = float(B.sample(surf, np.array([0.]), np.array([0.]), X0, Z0, CELL)[0])
    near = surf - ref
    far -= ref
    nd = near.astype(np.float64)

    def H(px, pz):
        px, pz = np.broadcast_arrays(np.asarray(px, float), np.asarray(pz, float))
        return B.sample(nd, np.atleast_1d(px), np.atleast_1d(pz), X0, Z0, CELL).reshape(px.shape)

    # ---- the main line of the .dhc
    ZL = B.ZL
    if routes:
        R = next(r for r in routes if r.name == m["main"])
        xc, hw = np.interp(ZL, R.z, R.x), np.clip(np.interp(ZL, R.z, R.hw), 8.5, 14)
    else:
        k = np.array(m["line"], float)
        xc = ndi.gaussian_filter1d(PchipInterpolator(k[:, 0], k[:, 1])(np.clip(ZL, k[0, 0], k[-1, 0])), 30 / B.LDZ, mode="nearest")
        hw = np.full(len(ZL), 12.0)
    xc = xc - np.interp(0, ZL, xc) * (1 - ss(0, 80, ZL))
    XC = lambda pz: np.interp(pz, ZL, xc)

    # ---- trees and boulders
    gz_, gx_ = np.gradient(surf, CELL)
    steep = np.hypot(gx_, gz_).astype(np.float32)
    del gz_, gx_
    tc = m.get("trees", {})
    trees = np.zeros((0, 3), np.float32)
    if tc:
        gap = tc.get("spacing", 6.0)
        TX, TZ = np.meshgrid(np.arange(-1000.0, 1001, gap), np.arange(-250.0, min(z[-1] - 30, zf + 500), gap))
        tx = (TX + rng.uniform(-.46, .46, TX.shape) * gap).ravel()
        tz = (TZ + rng.uniform(-.46, .46, TZ.shape) * gap).ravel()
        p = tc["density"](tx, tz, W.Noise(m.get("seed", 7) + 77)) * base.calm(tz)
        p *= 1 - ss(.62, .9, B.sample(steep, tx, tz, X0, Z0, CELL))
        keep = rng.random(len(tx)) < p
        tx, tz = tx[keep], tz[keep]
        lo, hi = tc.get("height", [6.0, 14.0])
        th = rng.uniform(lo, hi, len(tx)) * (tc["tall"](tx, tz) if "tall" in tc else 1.0)
        ok = (route_dist(routes, tx, tz) > 3.0) if routes else np.ones(len(tx), bool)
        for k_ in m.get("kicks", []):
            ok &= ~((np.abs(tx - k_[1]) < 14) & (tz > k_[0] - 30) & (tz < k_[0] + 60))
        for r_ in m.get("rails", []):
            t = np.clip((tz - r_[1]) / (r_[3] - r_[1]), 0, 1)
            ok &= ~((np.abs(tx - (r_[2] + (r_[4] - r_[2]) * t)) < 7) & (tz > r_[1] - 20) & (tz < r_[3] + 25))
        for h_ in m.get("houses", []):
            ok &= np.hypot(tx - h_[1], tz - h_[0]) > max(h_[3], h_[4]) / 2 + 6
        for d_ in m.get("drop_at", []):
            ok &= np.hypot(tx - d_[2], tz - d_[1]) > 30
        for on, a_, b_, *_ in m.get("canyons", []):
            ok &= ~((np.abs(tx - made[on].xf(tz)) < 34) & (tz > a_ - 20) & (tz < b_ + 20))
        for name, on, a_, b_, wide, high in m.get("caves", []):
            ok &= ~((np.abs(tx - made[on].xf(tz)) < wide / 2 + 14) & (tz > a_ - 60) & (tz < b_ + 90))
        for on, zr in m.get("roads", []):
            ok &= ~((np.abs(tx - made[on].xf(tz)) < 90) & (tz > zr - 12) & (tz < zr + 40))
        ok &= ~in_gorge(m, tx, tz, 8.0)
        tx, tz, th = tx[ok], tz[ok], th[ok]
        if len(tx) > 80000:
            pick = np.sort(rng.choice(len(tx), 80000, replace=False))
            tx, tz, th = tx[pick], tz[pick], th[pick]
        o = np.argsort(tz, kind="stable")
        trees = np.stack((tx[o], tz[o], th[o]), 1).astype(np.float32)
    rx, rz = np.meshgrid(np.arange(-950.0, 951, 13), np.arange(0.0, zf, 13))
    rx = (rx + rng.uniform(-6, 6, rx.shape)).ravel()
    rz = (rz + rng.uniform(-6, 6, rz.shape)).ravel()
    rs = B.sample(steep, rx, rz, X0, Z0, CELL)
    on_cliff = B.sample(ndi.binary_dilation(face.cliff, iterations=6).astype(np.float32), rx, rz, X0, Z0, CELL)
    p = m.get("rocks", 1.0) * (.004 + .10 * ss(.6, .9, rs) + .35 * on_cliff) * base.calm(rz)
    keep = rng.random(len(rx)) < p
    if routes:
        keep &= route_dist(routes, rx, rz) > 8
    for d_ in m.get("drop_at", []):
        keep &= np.hypot(rx - d_[2], rz - d_[1]) > 25
    rx, rz = rx[keep], rz[keep]
    if len(rx) > 2500:
        pick = np.sort(rng.choice(len(rx), 2500, replace=False))
        rx, rz = rx[pick], rz[pick]
    keep = ~in_gorge(m, rx, rz, 10.0)
    for pz_, px_, yaw, back, on, half in m.get("pads", []):
        keep &= np.hypot(rx - px_, rz - pz_) > max(back, on, half)
    rx, rz = rx[keep], rz[keep]
    rsz = rng.uniform(.5, 2.4, len(rx))
    if face.stones:
        sx, sz, ss_ = np.array(face.stones).T
        ok = (np.abs(sx) < side + 60) & (sz > 60) & (sz < zf) & (base.calm(sz) > .99)
        ok &= B.sample(ndi.binary_dilation(face.cliff, iterations=2).astype(np.float32), sx, sz, X0, Z0, CELL) < .1
        for d_ in m.get("drop_at", []):
            ok &= np.hypot(sx - d_[2], sz - d_[1]) > 25
        for k_ in m.get("kicks", []):
            ok &= ~((np.abs(sx - k_[1]) < 14) & (sz > k_[0] - 30) & (sz < k_[0] + 60))
        for name, on, a_, b_, wide, high in m.get("caves", []):
            ok &= ~((np.abs(sx - made[on].xf(sz)) < wide / 2 + (16 if name in m.get("arches", ()) else 8)) & (sz > a_ - 100) & (sz < b_ + 90))
        for on, a_, b_, *_ in m.get("canyons", []):
            ok &= ~((np.abs(sx - made[on].xf(sz)) < 30) & (sz > a_) & (sz < b_))
        for pz_, px_, yaw, back, on, half in m.get("pads", []):
            fx_, fz_ = np.sin(np.radians(yaw)), np.cos(np.radians(yaw))
            t = (sx - px_) * fx_ + (sz - pz_) * fz_
            ok &= ~((t > -back) & (t < on) & (np.abs((sx - px_) * fz_ - (sz - pz_) * fx_) < half))
        ok &= ~in_gorge(m, sx, sz, 10.0)
        rx, rz, rsz = np.concatenate((rx, sx[ok])), np.concatenate((rz, sz[ok])), np.concatenate((rsz, ss_[ok]))
    o = np.argsort(rz, kind="stable")
    rocks = np.stack((rx[o], rz[o], rsz[o]), 1).astype(np.float32).reshape(-1, 3)

    # ---- bare rock on the far mountains, as make_world.py does it
    treeline = m["treeline"](H)
    rib = far - ndi.gaussian_filter(far, 3.2)
    gzf, gxf = np.gradient(ndi.gaussian_filter(far, 1.0), FAR["cell"])

    def speck(freq, s):
        g = np.random.default_rng(s).uniform(-1, 1, (int(fn * freq) + 4,) * 2).astype(np.float32)
        ij = np.arange(fn) * freq
        return ndi.map_coordinates(g, np.meshgrid(ij, ij, indexing="ij"), order=3, mode="nearest") * 1.3

    mm = np.hypot(gxf, gzf) + .009 * rib + .20 * speck(.11, 314) + .13 * speck(.31, 315) + .28 * speck(.021, 317)
    pool = mm.ravel()[::37][(far.ravel()[::37] + ref > 5) & (far.ravel()[::37] > treeline)]
    th_ = max(.45, float(np.quantile(pool, .66))) if len(pool) > 100 else .7
    fcliff = (ss(th_ - .17, th_ + .17, mm) * (far + ref > 5) * 255 + .5).astype(np.uint8)
    del rib, gzf, gxf, mm

    def quant(a):
        lo, hi = float(np.floor(a.min())), float(np.ceil(a.max()))
        lo, step = float(np.float32(lo)), float(np.float32((hi - lo) / 65535.0))
        return lo, step, np.clip(np.rint((a.astype(np.float64) - lo) / step), 0, 65535).astype("<u2")

    nlo, nstep, nq = quant(near)
    flo, fstep, fq = quant(far)
    with open(os.path.join(odir, f"{cid}.dhc"), "wb") as f:
        f.write(b"DHC1")
        f.write(struct.pack("<3f2i2f", X0, Z0, CELL, NX, nz, nlo, nstep))
        f.write(nq.tobytes())
        f.write(struct.pack("<i3f2f", fn, FAR["x0"], FAR["z0"], FAR["cell"], flo, fstep))
        f.write(fq.tobytes())
        f.write(fcliff.tobytes())
        f.write(struct.pack("<i", B.LN))
        f.write(xc.astype("<f4").tobytes())
        f.write(hw.astype("<f4").tobytes())
        for arr in (trees, rocks):
            f.write(struct.pack("<i", len(arr)))
            f.write(arr.astype("<f4").tobytes())

    # ---- the text
    rel = lambda v: round(float((v - wh["heading"] + 180) % 360 - 180), 1)
    lt = m["light"]
    river = float(m["river"](H) if "river" in m else np.percentile(far[::4, ::4], 4.0))
    lines = [f"# {m['name']}: written by make_open.py, do not edit by hand", f"id {cid}", f"name {m['name']}", f"place {m['place']}",
             f"level {m['level']}", "mode race", "open 1", f"side {side:.0f}", f"finish {zf:.0f}", "edition 0",
             f"sun {lt['sun'][0]} {rel(lt['sun'][1])}", f"sunfar {lt['sunfar'][0]} {rel(lt['sunfar'][1])}", f"light {lt['mood']}",
             f"river {river:.0f}", f"treeline {treeline:.0f}", f"fog {river + 1000:.0f}"]
    for key in ("stage", "next", "hidden"):
        if key in m:
            lines.append(f"{key} {m[key]}")
    if "whole" in m:                                          # medals for all the stages: from Downhill.exe --test, measured last
        lines.append("whole " + " ".join(f"{v:.3f}" for v in m["whole"]))
    gates = m["gates"]
    lines += [f"gate {gz:.1f} {0.0 if i == len(gates) - 1 else gx - XC(gz):.2f}" for i, (gz, gx) in enumerate(gates)]
    lines += [f"kick {k[0]:.1f} {k[1] - XC(k[0]):.2f} {k[2]} {k[3]} {k[4]}" for k in m.get("kicks", [])]
    lines += [f"rail {r[0]} {r[1]:.1f} {r[2] - XC(r[1]):.2f} {(r[5:] or (.32,))[0]:.2f} {r[3]:.1f} {r[4] - XC(r[3]):.2f} {(r[6:] or (.32,))[0]:.2f} 0.6"
              for r in m.get("rails", [])]
    lines += [f"house {h[0]:.1f} {h[1] - XC(h[0]):.1f} {h[2]} {h[3]} {h[4]} {h[5]}" for h in m.get("houses", [])]
    lines += m.get("marks", [])                              # landmarks the game builds: see FORMAT.md
    for R in routes:
        lines.append(f"route {R.name}|{R.grade}")
        pz = np.arange(R.z[0], R.z[-1] - 8, 15.0).tolist() + [float(R.z[-1])]
        lines += [f"rp {v:.1f} {R.xf(v):.2f} {np.interp(v, R.z, R.hw):.1f}" for v in pz]
    lines += [f"drop_at {d[0]}|{d[1]:.0f}|{d[2]:.0f}|{d[3]:.0f}" for d in m.get("drop_at", [])]
    lines += [f"feature {a}|{b:.0f}|{c:.0f}|{d:.0f}" for a, b, c, d in m.get("features", [])]
    lines += [f"secret {a:.0f} {b:.0f}" for a, b in m.get("secrets", [])]
    for g in m.get("gorges", []):
        lines.append(f"gorge {g['z']:.0f} {g['gap']:.0f} {g['x0']:.0f} {g['x1']:.0f} {g['bx']:.0f} {g['bw']:.0f} {g['name']}")
    for name, on, a_, b_, wide, high in m.get("caves", []):
        P_ = made[on]
        lines.append(f"cave {a_:.0f} {P_.xf(a_):.1f} {b_:.0f} {P_.xf(b_):.1f} {wide:.0f} {high:.0f} {name}")
        lines += [f"cp {v:.0f} {P_.xf(v):.1f}" for v in np.arange(a_ + 20, b_ - 5, 20.0)]
    for on, a_, b_, flat, radius, high in m.get("canyons", []):
        if any(R.name == on for R in routes):              # the engine's halfpipe physics goes by route
            lines.append(f"canyon {a_:.0f} {b_:.0f} {flat:.0f} {radius:.0f} {high:.0f} {on.replace(' ', '_')} {m.get('canyon_name', 'The Canyon')}")
    for kind, at_, on, *rest in m.get("extras", []):
        ex = float(made[on].xf(at_)) + rest[0] if on else rest[0]
        lines.append(" ".join([kind, f"{at_:.0f}", f"{ex:.1f}"] + [str(v) for v in rest[1:]]))
    if "crowd" in m:
        lines.append(f"crowd {m['crowd']}")
    lines += [f"credit {c}" for c in m["credits"]]
    with open(os.path.join(odir, f"{cid}.course"), "w") as f:
        f.write("\n".join(lines) + "\n")

    # ---- the rules
    j0, j1 = int(np.searchsorted(z, 0)), jf
    ix = np.abs(x) <= side
    A = nd[j0:j1, ix]
    gz_, gx_ = np.gradient(nd, CELL)
    gz_, gx_ = gz_[j0:j1, ix], gx_[j0:j1, ix]
    mag = np.hypot(gx_, gz_)
    cl = cliffy[j0:j1, ix]
    re = flood(surf, dom, seeds, 0.0)
    hollow = float((re - surf)[dom].max())
    # a step is a sudden change of pitch: second difference over 2 m
    st = np.maximum(np.abs(A[2:, 1:-1] - 2 * A[1:-1, 1:-1] + A[:-2, 1:-1]), np.abs(A[1:-1, 2:] - 2 * A[1:-1, 1:-1] + A[1:-1, :-2]))
    step = float(st[~cl[1:-1, 1:-1]].max())
    if os.environ.get("OPEN_DEBUG"):
        for name, v, thr in (("steep", np.where(cl, 0, mag), .95), ("step", np.where(cl[1:-1, 1:-1], 0, st), 1.0)):
            lab, cnt = ndi.label(v > thr)
            pos = ndi.maximum_position(v, lab, range(1, cnt + 1)) if cnt else []
            off = 1 if name == "step" else 0
            for p in sorted(pos, key=lambda p: -v[p])[:8]:
                print(f"  {name} {v[p]:.2f} at z={z[j0 + off + p[0]]:.0f} x={x[ix][off + p[1]]:.0f}")
    open_ = (base.calm(z[j0:j1]) > .99)[:, None] & ~cl
    slow = float(((mag < .14) & open_).sum() / max(1, open_.sum()))
    up = float(((gz_ > .02) & open_).sum() / max(1, open_.sum()))
    mean = float((H(XC(zf), zf) - H(XC(0), 0)) / zf)
    edge = max(float(np.abs(near[:, k] - (far_w[:, k] - ref)).max()) for k in (0, -1))
    edge = max(edge, *(float(np.abs(near[k] - (far_w[k] - ref)).max()) for k in (0, -1)))
    checks = [("deepest closed hollow inside the sides (m)", hollow, "<= 0.05", hollow <= .05),
              ("steepest ground off the cliffs", float(mag[~cl].max()), "<= 0.95", mag[~cl].max() <= .95),
              ("sharpest step off the cliffs (m, 2nd diff)", step, "<= 1.0", step <= 1.0),
              ("ground under 14 % (share)", slow, "< 0.06", slow < .06),
              ("ground rising down z (share)", up, "< 0.03", up < .03),
              ("mean grade of the face", -mean, m["mean"], m["mean_ok"][0] <= -mean <= m["mean_ok"][1]),
              ("near edge against far (m)", edge, "<= 1.0", edge <= 1.0),
              ("trees", len(trees), "<= 80000", len(trees) <= 80000),
              ("gates", len(gates), m.get("gate_n", "6..10"), m.get("gate_ok", (6, 10))[0] <= len(gates) <= m.get("gate_ok", (6, 10))[1])]
    if routes:
        cross, along, land = [], [], -9.0
        for R in routes:
            zz = R.z[(R.z > 40) & (R.z < zf - 10)]
            d1 = np.interp(zz, R.z, R.d1)
            sec = np.sqrt(1 + d1 ** 2)
            U = np.linspace(-.7, .7, 9)[None, :] * np.minimum(np.interp(zz, R.z, R.hw), 20)[:, None]
            px = R.xf(zz)[:, None] + U / sec[:, None]
            pz = zz[:, None] - U * (d1 / sec)[:, None]
            c = np.abs(H(px + 1 / sec[:, None], pz - (d1 / sec)[:, None]) - H(px - 1 / sec[:, None], pz + (d1 / sec)[:, None])) / 2
            quiet = np.ones(len(zz), bool)
            for a_, b_, _ in R.r.get("moguls", []):
                quiet &= (zz < a_ - 5) | (zz > b_ + 5)
            # where another run crosses at an angle the ground cannot be level for both: that stretch is the junction's
            for o in routes:
                if o is not R:
                    over = np.abs(o.xf(zz) - R.xf(zz)) < (o.hw.mean() + np.interp(zz, R.z, R.hw))
                    turn = np.abs(np.arctan(np.interp(zz, o.z, o.d1)) - np.arctan(d1)) > .35
                    quiet &= ~(over & turn & (zz >= o.z[0]) & (zz <= o.z[-1]))
            for g in m.get("gorges", []):
                over = (zz > g["z"] - 40) & (zz < g["z"] + g["gap"] + 45) & (R.xf(zz) > g["x0"] - 30) & (R.xf(zz) < g["x1"] + 30)
                quiet &= ~over
            cross.append(c[quiet].ravel())
            if os.environ.get("OPEN_DEBUG"):
                bad = c.max(axis=1) * quiet
                lab, cnt = ndi.label(bad > .2)
                for q in sorted(ndi.maximum_position(bad, lab, range(1, cnt + 1)) if cnt else [], key=lambda q: -bad[q])[:3]:
                    print(f"  cross {bad[q]:.2f} on {R.name} at z={zz[q[0]]:.0f}")
            yy = ndi.gaussian_filter1d(H(R.xf(zz), zz), 3)
            fall_ = np.diff(yy) / np.diff(np.interp(zz, R.z, R.s))
            for g in m.get("gorges", []):
                over = (zz[1:] > g["z"] - 40) & (zz[1:] < g["z"] + g["gap"] + 45) & (R.xf(zz[1:]) > g["x0"] - 30) & (R.xf(zz[1:]) < g["x1"] + 30)
                fall_ = fall_[~over[: len(fall_)]] if len(fall_) == len(over) else fall_
            along.append(fall_)
            if os.environ.get("OPEN_DEBUG") and (fall_ > -.08).mean() > .003:
                print(f"  {R.name}: {100 * (fall_ > -.08).mean():.1f} % not falling, near z", sorted({int(v // 100 * 100) for v in zz[1:][: len(fall_)][fall_ > -.08]}))
        if os.environ.get("OPEN_DEBUG"):
            for R, c_ in zip(routes, cross):
                print(f"  {R.name}: {100 * (c_ > .2).mean():.2f} % of samples over 0.2, p99 {np.percentile(c_, 99):.3f}")
        cross, along = np.concatenate(cross), np.concatenate(along)
        cr = float(np.percentile(cross, 99))
        checks.append(("routes level across, junctions aside (p99)", cr, "< 0.20", cr < .20))
        checks.append(("routes always falling (flattest, p99.5)", float(np.percentile(along, 99.5)), "<= -0.08", np.percentile(along, 99.5) <= -.08))
        inside = int((route_dist(routes, trees[:, 0].astype(float), trees[:, 1].astype(float)) < 1.5).sum()) if len(trees) else 0
        checks.append(("trees on routes", inside, "0", inside == 0))
    worst = -9.0
    for k in m.get("kicks", []):
        if any(abs(k[0] - g["z"]) < 2 for g in m.get("gorges", [])):
            continue
        a = np.arange(k[0] + 2, k[0] + 40, 2.0)
        if routes:
            R = min(routes, key=lambda R: abs(R.xf(k[0]) - k[1]))
            xx = R.xf(a)
        else:
            xx = np.full(len(a), k[1])
        yy = H(xx, a)
        got = float((yy[-1] - yy[0]) / np.hypot(a[-1] - a[0], xx[-1] - xx[0]))
        if os.environ.get("OPEN_DEBUG") and got > -.2:
            print(f"  flat landing {got:.2f} at kicker z={k[0]:.0f} x={k[1]:.0f}")
        worst = max(worst, got)
    if m.get("kicks"):
        checks.append(("flattest landing under a kicker", worst, "<= -0.20", worst <= -.20))
    for g in m.get("gorges", []):                             # how fast the lip must be left, as the engine works it out
        k = next(k for k in m["kicks"] if abs(k[0] - g["z"]) < 2)
        x_, z_, h_, L_ = k[1], k[0], k[2], k[3]
        lip = float(H(x_, z_ - .1)) + h_
        up = (lip - float(H(x_, z_ - 3)) - h_ * ((L_ - 3) / L_) ** 2) / 3
        D_ = g["gap"] + 4
        fall = lip - float(H(x_, z_ + D_))
        down = fall + D_ * up
        need = D_ * np.sqrt(9.81 / (2 * down)) * np.sqrt(1 + up * up) if down > .5 else 99.0
        print(f"{g['name']}: lip to landing {fall:.1f} m down, take-off {up:+.2f}, depth {float(H(x_, z_ - 1) - H(x_, z_ + g['gap'] / 2)):.0f} m")
        checks.append((f"{g['name']}: speed to clear it (m/s)", float(need), f"<= {g['need']}", need <= g["need"]))
    stats = dict(drop_m=round(float(H(XC(0), 0) - H(XC(zf), zf))), length_z=zf, kickers=len(m.get("kicks", [])), rails=len(m.get("rails", [])),
                 routes=len(routes), trees=len(trees), rocks=len(rocks), hollow_filled_m=round(deepest, 2), share_mended=round(wet, 4),
                 fails=[c[0] for c in checks if not c[3]])
    meta = dict(name=m["name"], mode="race", level=m["level"], lat=wh["lat"], lon=wh["lon"], heading=wh["heading"], start_height=ref,
                z_finish=zf, gates=[dict(z=a, x=b) for a, b in gates], stats=stats, attribution=m["credits"])
    with open(os.path.join(odir, f"{cid}.json"), "w") as f:
        json.dump(meta, f, indent=1)
    print(cid, json.dumps(stats))
    for name, val, lim, good in checks:
        v = f"{val:.3f}" if isinstance(val, float) else str(val)
        print(f"{name:46} {v:>12}  {lim:12} {'pass' if good else 'FAIL'}")
    return dict(m=m, near=near, x=x, z=z, trees=trees, rocks=rocks, routes=routes, XC=XC, cliff=face.cliff, checks=checks)


# ------------------------------------------------------------------ the picture
def render(r, out):
    import matplotlib
    matplotlib.use("Agg")
    import matplotlib.pyplot as plt
    from matplotlib.colors import LightSource
    import matplotlib.patheffects as pe
    os.makedirs(out, exist_ok=True)
    m, near, x, z = r["m"], r["near"].astype(float), r["x"], r["z"]
    zf = m["finish"]
    i = np.abs(x) <= m["side"] + 120
    j = (z >= -120) & (z <= zf + 120)
    A = near[np.ix_(j, i)]
    hs = LightSource(azdeg=300, altdeg=40).hillshade(A, vert_exag=1.4, dx=2, dy=2)
    # relief against the run's own fall, so spines and gullies show
    local = A - ndi.gaussian_filter(A, 30)
    gz_, gx_ = np.gradient(A, 2.0)
    mag = np.hypot(gx_, gz_)
    img = np.stack([.55 + .45 * hs + np.clip(local, -12, 12) / 90] * 3, -1)
    img[..., 0] -= .10 * ss(.35, .8, mag)
    img[..., 1] -= .07 * ss(.35, .8, mag)
    img[r["cliff"][np.ix_(j, i)]] = (.32, .24, .20)
    img = np.clip(img, 0, 1)
    ext = [x[i][0], x[i][-1], z[j][-1], z[j][0]]
    wide = (ext[1] - ext[0]) / 210
    fig, ax = plt.subplots(figsize=(wide + .6, (ext[2] - ext[3]) / 210 + .6), dpi=80)
    ax.imshow(img, extent=ext, interpolation="bilinear")
    ax.contour(x[i], z[j], A, levels=np.arange(np.floor(A.min() / 100) * 100, A.max(), 100), colors="#56708c", linewidths=.4, linestyles="solid")
    T = r["trees"]
    if len(T):
        ax.scatter(T[:, 0], T[:, 1], s=.7, c="#1f4a32", linewidths=0)
    R_ = r["rocks"]
    ax.scatter(R_[:, 0], R_[:, 1], s=R_[:, 2] ** 2 * 1.2, c="#4a3c34", linewidths=0)
    col = dict(easy="#1f6fd6", medium="#d5362e", hard="#151515", expert="#b01ec0")
    halo = [pe.withStroke(linewidth=3, foreground="white")]
    for R in r["routes"]:
        ax.plot(R.x, R.z, color=col.get(R.grade, "k"), lw=2.2, path_effects=[pe.withStroke(linewidth=4.5, foreground="white")])
        k = int(len(R.z) * (.12 + .11 * r["routes"].index(R)) % len(R.z))
        ax.annotate(R.name, (R.x[k], R.z[k]), fontsize=9, color=col.get(R.grade, "k"), weight="bold", path_effects=halo)
    for k in m.get("kicks", []):
        ax.plot(k[1], k[0], "^", color="#ff9d00", ms=7, mec="black", mew=.5)
    for q in m.get("rails", []):
        ax.plot([q[2], q[4]], [q[1], q[3]], color="#00a0a0", lw=3)
    for h in m.get("houses", []):
        ax.plot(h[1], h[0], "s", color="#8a3b1e", ms=6)
    for d in m.get("drop_at", []):
        ax.plot(d[2], d[1], "v", color="#e0103a", ms=12, mec="white")
        ax.annotate(d[0], (d[2], d[1]), fontsize=8, xytext=(0, 9), textcoords="offset points", ha="center", color="#a00028", rotation=30, path_effects=halo)
    for name, fz, fx, rad in m.get("features", []):
        ax.add_patch(plt.Circle((fx, fz), rad, fill=False, ls=":", color="#333"))
        ax.annotate(name, (fx, fz), fontsize=8.5, ha="center", style="italic", path_effects=halo)
    for sz, sx in m.get("secrets", []):
        ax.plot(sx, sz, "*", color="#ffd400", ms=11, mec="black", mew=.6)
    for gz, gx in m["gates"]:
        ax.plot([gx - 30, gx + 30], [gz, gz], color="#0a8f2a", lw=2.5)
    for v in (-m["side"], m["side"]):
        ax.axvline(v, color="#999", lw=.8, ls="--")
    ax.set_xlim(ext[0], ext[1])
    ax.set_ylim(ext[2], ext[3])
    ax.set_title(f"{m['name']}  {m.get('stage', '')}".replace("|", ": "), fontsize=13)
    ax.tick_params(labelsize=7)
    fig.tight_layout()
    p = os.path.join(out, f"{m['id']}.png")
    fig.savefig(p)
    plt.close(fig)
    air(r, os.path.join(out, f"{m['id']}_air.png"))
    eye(r, os.path.join(out, f"{m['id']}_eye.png"))
    return p


def eye(r, path, at=(.04, .18, .34, .5, .66, .84)):
    """What the rider sees, 1.6 m above the snow and a little behind: the ground, boulders and trees, ray by column."""
    from PIL import Image, ImageDraw
    m, near, XC = r["m"], r["near"].astype(float), r["XC"]
    W_, H_, F = 640, 360, 420.0
    T, R = r["trees"], r["rocks"]
    grid = lambda x, z: B.sample(near, x, z, X0, Z0, CELL)
    out = Image.new("RGB", (W_ * 2, H_ * 3))
    for n_, frac in enumerate(at):
        z0 = frac * m["finish"]
        x0 = float(XC(z0))
        yaw = np.arctan((XC(z0 + 80) - XC(z0 - 20)) / 100)
        eye_y = float(grid(np.array([x0]), np.array([z0]))[0]) + 2.6
        pitch = np.arctan((eye_y - 2.6 - float(grid(np.array([XC(z0 + 60)]), np.array([z0 + 60]))[0])) / 60) * .8
        horizon = H_ * .42 - F * np.tan(pitch)
        ang = yaw + np.arctan((np.arange(W_) - W_ / 2) / F)
        d = 2.0 * (1.012 ** np.arange(420))
        d = d[d < 1500]
        px, pz = x0 + np.outer(d, np.sin(ang)), z0 + np.outer(d, np.cos(ang))
        h = grid(px, pz)
        forward = d[:, None] * np.cos(ang - yaw)[None, :]
        sy = horizon + F * (eye_y - h) / forward
        gx = (grid(px + 3, pz) - h) / 3
        gz = (grid(px, pz + 3) - h) / 3
        light = np.clip((.75 - .55 * gx + .25 * gz) / np.sqrt(1 + gx ** 2 + gz ** 2), .25, 1.0)
        fog = 1 - np.exp(-d / 1100)[:, None]
        img = np.zeros((H_, W_, 3)) + (.55, .68, .86)
        depth = np.full((H_, W_), 1e9)
        low = np.full(W_, H_, int)
        for i in range(len(d)):
            top = np.clip(sy[i], 0, H_).astype(int)
            for c in np.flatnonzero(top < low):
                v = light[i, c]
                col = np.array([.50 + .46 * v, .53 + .44 * v, .62 + .37 * v])
                img[top[c]:low[c], c] = col * (1 - fog[i, 0]) + np.array([.62, .72, .86]) * fog[i, 0]
                depth[top[c]:low[c], c] = d[i]
            low = np.minimum(low, top)
        pic = Image.fromarray((np.clip(img, 0, 1) * 255).astype(np.uint8))
        draw = ImageDraw.Draw(pic)
        things = []
        for data, tree in ((T, True), (R, False)):
            if not len(data):
                continue
            dx, dz = data[:, 0] - x0, data[:, 1] - z0
            fw, rt = dz * np.cos(yaw) + dx * np.sin(yaw), dx * np.cos(yaw) - dz * np.sin(yaw)
            q = np.flatnonzero((fw > 3) & (fw < 500) & (np.abs(rt) < fw * .85))
            y = grid(data[q, 0], data[q, 1])
            things += [(fw[k], rt[k], yy, data[k, 2], tree) for k, yy in zip(q, y)]
        for fw, rt, y, size, tree in sorted(things, reverse=True):
            sx, base_ = W_ / 2 + F * rt / fw, horizon + F * (eye_y - y) / fw
            tall = F * (size if tree else size * 1.1) / fw
            wide = F * (size * .18 if tree else size) / fw
            c = int(np.clip(sx, 0, W_ - 1))
            if 0 <= base_ - tall * .5 < H_ and depth[int(np.clip(base_ - tall * .7, 0, H_ - 1)), c] < fw - 8:
                continue
            k = 1 - np.exp(-fw / 900)
            col = tuple(int(255 * (a * (1 - k) + b * k)) for a, b in zip((.09, .2, .14) if tree else (.24, .2, .18), (.62, .72, .86)))
            if tree:
                draw.polygon([(sx - wide, base_), (sx + wide, base_), (sx, base_ - tall)], fill=col)
            else:
                draw.polygon([(sx - wide, base_), (sx - wide * .5, base_ - tall * .7), (sx + wide * .2, base_ - tall), (sx + wide, base_ - tall * .4), (sx + wide, base_)], fill=col)
        draw.text((8, 8), f"z {z0:.0f}", fill=(0, 0, 0))
        out.paste(pic, ((n_ % 2) * W_, (n_ // 2) * H_))
    out.save(path)


def air(r, path):
    """A shaded view from the air, from below and to one side."""
    import matplotlib.pyplot as plt
    from matplotlib.colors import LightSource
    m, near, x, z = r["m"], r["near"].astype(float), r["x"], r["z"]
    i = np.flatnonzero(np.abs(x) <= 1000)[::5]
    j = np.flatnonzero((z >= -60) & (z <= m["finish"] + 60))[::6]
    A = near[np.ix_(j, i)]
    X, Z = np.meshgrid(x[i], z[j])
    # most of the overall fall is taken out of the picture (not the ground), or the relief cannot be seen
    mid = np.abs(x[i]) <= 850
    fall = np.polyval(np.polyfit(z[j], np.median(A[:, mid], axis=1), 1), z[j])
    A = A - .75 * (fall - fall.min())[:, None]
    hs = LightSource(azdeg=250, altdeg=35).hillshade(A, vert_exag=1.6, dx=10, dy=12)
    img = np.stack([.42 + .58 * hs] * 3, -1)
    img[..., 2] = np.minimum(1, img[..., 2] + .05)
    img[r["cliff"][np.ix_(j, i)]] = (.34, .26, .22)
    if len(r["trees"]):
        t = r["trees"]
        n = np.histogram2d(t[:, 1], t[:, 0], bins=[np.append(z[j], z[j][-1] + 12), np.append(x[i], x[i][-1] + 10)])[0]
        k = np.clip(n / 3.0, 0, 1)[..., None] * .75
        img = img * (1 - k) + np.array([.10, .24, .17]) * k
    col = dict(easy="#1f6fd6", medium="#d5362e", hard="#151515", expert="#b01ec0")
    for R in r["routes"]:
        d = cKDTree(np.stack((R.x, R.z), 1)).query(np.stack((X.ravel(), Z.ravel()), 1))[0].reshape(X.shape)
        img[d < 9] = tuple(int(col[R.grade][q:q + 2], 16) / 255 for q in (1, 3, 5))
    fig = plt.figure(figsize=(17, 11), dpi=90)
    ax = fig.add_subplot(111, projection="3d", computed_zorder=False)
    ax.plot_surface(X, Z, A, facecolors=img, rstride=1, cstride=1, shade=False, linewidth=0, antialiased=False)
    drop = A.max() - A.min()
    ax.set_box_aspect((2000, (z[j][-1] - z[j][0]) * .6, drop * 1.3), zoom=1.55)
    ax.view_init(elev=40, azim=55)
    ax.set_axis_off()
    fig.subplots_adjust(0, 0, 1, 1)
    fig.text(.02, .96, f"{m['name']}  {m.get('stage', '')}".replace("|", ": "), fontsize=15)
    fig.savefig(path)
    plt.close(fig)


if __name__ == "__main__":
    a = argparse.ArgumentParser()
    a.add_argument("maps", nargs="+")
    a.add_argument("--terrain", required=True)
    a.add_argument("--out", required=True)
    a.add_argument("--review")
    o = a.parse_args()
    for path in o.maps:
        m = runpy.run_path(path)["MAP"]
        r = bake(m, o.terrain, o.out)
        if o.review:
            print(render(r, o.review))
