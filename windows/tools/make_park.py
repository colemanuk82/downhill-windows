#!/usr/bin/env python3
"""Bake a designed "park" course: real terrain all around, a corridor that is drawn by hand.

    python3 windows/tools/make_park.py windows/courses/src/ID.toml --terrain DIR --out windows/courses [--review DIR]
    python3 windows/tools/make_park.py ... --place windows/courses/BASE.json     # suggest [line] start and bearing

DIR holds the same tiles bake_course.py uses. The toml gives the centre line, the long profile (grades), walls, mounds,
kickers, rails and houses; see the six files in windows/courses/src.
Writes ID.dhc, ID.course, ID.json and prints a rule table with pass or FAIL.
"""
import argparse, json, os, struct, sys, tomllib
import numpy as np
from scipy import ndimage as ndi
from scipy.interpolate import PchipInterpolator

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bake_course as B

ss = B.ss
BIG = 1.2           # a kicker at least this high is a jump: it wants a landing and no gate on it


class Line:
    """The designed centre line, half width, long profile and guide line, all sampled along B.ZL."""

    def __init__(self, cfg):
        ln = cfg["line"]
        self.zf = float(ln["length"])
        B.NEAR["nz"], B.LN = 1401, 5900
        B.size_for(self.zf, {})
        self.z = B.ZL
        pts = np.array(ln["centre"], float)
        zz = np.concatenate(([-400.0, pts[0, 0] - 60], pts[:, 0], [pts[-1, 0] + 60, 9000.0]))
        xx = np.concatenate(([pts[0, 1]] * 2, pts[:, 1], [pts[-1, 1]] * 2))
        x = PchipInterpolator(zz, xx)(np.clip(self.z, -400, 9000))
        x = ndi.gaussian_filter1d(x, 7 / B.LDZ, mode="nearest")
        self.xc = x - np.interp(0, self.z, x) * (1 - ss(0, 80, self.z))
        k = np.array(ln["half_width"], float)
        self.hw = ndi.gaussian_filter1d(np.interp(self.z, k[:, 0], k[:, 1]), 8 / B.LDZ, mode="nearest")
        k = np.array(ln["grades"], float)
        g = np.interp(self.z, k[:, 0], k[:, 1])
        g = ndi.gaussian_filter1d(g, float(ln.get("smooth", 5.0)) / B.LDZ, mode="nearest")
        pad = ss(-25, -12, self.z) * (1 - ss(9, 30, self.z))
        self.grade = g + (-.08 - g) * pad
        y = np.cumsum(self.grade * B.LDZ * np.sqrt(1 + np.gradient(self.xc, B.LDZ) ** 2))
        self.y = y - np.interp(0, self.z, y)                        # designed height, 0 at the start
        d2 = ndi.gaussian_filter1d(np.gradient(np.gradient(self.xc, B.LDZ), B.LDZ), 6 / B.LDZ)
        gain, most = ln.get("bank", [10.0, .3])
        self.tilt = np.clip(gain * d2, -most, most)                  # outside of a bend stands higher
        self.guide = np.array(ln.get("guide", [[0, 0]]), float)

    def xcf(self, z):
        return np.interp(z, self.z, self.xc)


def height(nd, x, z):
    x, z = np.broadcast_arrays(np.asarray(x, float), np.asarray(z, float))
    v = B.sample(nd, np.atleast_1d(x), np.atleast_1d(z), B.NEAR["x0"], B.NEAR["z0"], 2.0, 1)
    return v if x.ndim else float(v[0])


def terrain_of(cfg, tdir):
    src = cfg["source"]
    dtm = B.Raster(os.path.join(tdir, src["dtm"]), np.mean)
    dsm = B.Raster(os.path.join(tdir, src["dsm"]), np.max, like=dtm)
    return dtm, dsm


def place(cfg, tdir, base_json):
    """Try starts and bearings around a baked course; print those where the real ground already agrees with the design."""
    dtm, dsm = terrain_of(cfg, tdir)
    L = Line(cfg)
    base = json.load(open(base_json))
    bf = B.Frame.__new__(B.Frame)
    bf.E0, bf.N0, bf.theta = base["E0"], base["N0"], base["theta"]
    have = np.isfinite(dtm.a)
    a = np.where(have, dtm.a, 0).astype(np.float32)
    ch = np.where(np.isfinite(dsm.a) & have, dsm.a - dtm.a, 0)
    forest = ndi.uniform_filter(((ch > 4) & (ch < 40)).astype(np.float32), 24)
    a = ndi.gaussian_filter(a, 4)
    z = np.arange(0, L.zf + 1, 8.0)
    x, y = L.xcf(z), np.interp(z, L.z, L.y)
    half = 34.0 if "pipe" in cfg else 16.0
    want = float(cfg["line"].get("forest", 0.0))
    res = []
    for bz in np.arange(-100.0, base["z_finish"] - L.zf * .6, 50.0):
        for bx in np.arange(-240.0, 241.0, 60.0):
            E0, N0 = bf.world(bx, bz)
            for db in range(-40, 41, 5):
                fr = B.Frame.__new__(B.Frame)
                fr.E0, fr.N0, fr.theta = E0, N0, bf.theta + np.radians(db)
                v = []
                for off in (-half, 0.0, half):
                    v.append(dtm(*fr.world(x + off, z), a=a, cval=0))
                v = np.array(v)
                ends = [dtm(*fr.world(np.array([0.0, 0.0]), np.array([-120.0, L.zf + 250])), a=a, cval=0)]
                if v.min() < 100 or np.min(ends) < 100:
                    continue
                d = v[1] - y
                cross = float(np.abs(v[2] - v[0]).mean() / (2 * half))
                wood = float(np.mean([dtm(*fr.world(x + off, z), a=forest, cval=0).mean() for off in (-35.0, 35.0)]))
                cost = float(np.std(d)) + 25 * cross - 40 * min(wood, want)
                res.append((cost, round(E0, 1), round(N0, 1), round(float(np.degrees(fr.theta)) % 360, 1),
                            float(np.std(d)), cross, wood))
    res.sort()
    for r in res[:4]:
        print("cost %.1f start = [%s, %s] bearing = %s  (ground differs by %.1f m rms, cross %.2f, wood %.2f)" % r)


def pipes_of(cfg):
    p = cfg.get("pipe", [])                                          # one [pipe], or several [[pipe]]
    return p if isinstance(p, list) else [p]


def rails_of(cfg):
    out = [dict(r) for r in cfg.get("rail", [])]
    for c in cfg.get("chain", []):
        p = c["points"]
        for a, b in zip(p, p[1:]):
            out.append(dict(type=c["type"], w=c["w"], z0=a[0], dx0=a[1], h0=a[2], z1=b[0], dx1=b[1], h1=b[2]))
    return sorted(out, key=lambda r: (r["z0"], r["dx0"]))


def furnish(cfg, L, H):
    """Rails, houses and kickers, with what follows from the ground: a ridge rail on every house marked roof, and a
    gentle kick in front of every rail that starts too high to ride on to."""
    rails, houses = rails_of(cfg), cfg.get("house", [])
    for h in houses:
        if not h.get("roof"):
            continue
        x = L.xcf(h["z"]) + h["dx"]
        top = H(x, h["z"]) + h["h"] + .24 * h["w"] + .47            # where the game draws the snow on the ridge
        z0, z1 = h["z"] - h["d"] / 2 - .4, h["z"] + h["d"] / 2 + .4
        rails.append(dict(type="roof", w=1.5, linked=h["roof"] == "link", z0=z0, dx0=float(x - L.xcf(z0)), h0=float(top - H(x, z0)),
                          z1=z1, dx1=float(x - L.xcf(z1)), h1=float(top - H(x, z1))))
    rails.sort(key=lambda r: (r["z0"], r["dx0"]))
    kickers = list(cfg.get("kick", []))
    for r in rails:
        fed = any(abs(o["z1"] - r["z0"]) < .1 and abs(o["dx1"] - r["dx0"]) < .1 for o in rails)
        if fed or r.get("linked") or r["h0"] <= .36:          # a linked roof is reached from the roof before
            continue
        if not any(1.5 <= r["z0"] - k["z"] <= 6 and abs(k["dx"] - r["dx0"]) < 1.2 for k in kickers):
            kickers.append(dict(z=round(r["z0"] - 3, 1), dx=round(r["dx0"], 2), h=round(.8 * r["h0"], 2), L=11, hw=1.8))
    return rails, houses, sorted(kickers, key=lambda k: (k["z"], k["dx"]))


def features(cfg, u, z, hw):
    """Everything added to the designed surface, as height over it. u = x - centre line; z, hw arrays along rows."""
    add = np.zeros(u.shape, np.float32)
    au = np.abs(u)
    for w in cfg.get("walls", []):
        along = ss(w["z0"], w["z0"] + w.get("ease", 25), z) * (1 - ss(w["z1"] - w.get("ease", 25), w["z1"], z))
        t = np.clip((au - hw[:, None] + 1.0) / w["w"], 0, 1)
        side = w.get("side", 0)
        mask = 1.0 if side == 0 else (np.sign(u) == side)
        add = np.maximum(add, (w["h"] * t ** 1.7 * mask * along[:, None]).astype(np.float32))
    for m in cfg.get("mound", []):
        t = np.abs(z - m["z"]) / (m["len"] / 2)
        flat = m.get("flat", 0.0)                                   # fraction of the length at full height
        along = np.where(t < 1, .5 + .5 * np.cos(np.pi * np.clip((t - flat) / (1 - flat), 0, 1)), 0)
        v = np.abs(u - m["dx"]) / (m["wid"] / 2)
        across = np.where(v < 1, .5 + .5 * np.cos(np.pi * v), 0)
        add = add + (m["h"] * along[:, None] * across).astype(np.float32)
    return add


def make_gates(cfg, L, rails, kickers):
    zf, mode = L.zf, cfg["mode"]
    gdx = lambda z: float(np.interp(z, L.guide[:, 0], L.guide[:, 1]))
    if mode in ("pipe", "air"):
        return [dict(z=55.0, dx=0.0), dict(z=float(zf - 14), dx=0.0)]
    jumps = [k["z"] for k in kickers if k["h"] >= BIG]

    def ok(z):
        if any(-15 < z - l < 68 for l in jumps):
            return False
        x = L.xcf(z) + gdx(z)
        for r in rails:
            if r["z0"] - 8 < z < r["z1"] + 4:
                t = np.clip((z - r["z0"]) / (r["z1"] - r["z0"]), 0, 1)
                a, b = L.xcf(r["z0"]) + r["dx0"], L.xcf(r["z1"]) + r["dx1"]
                if abs(a + (b - a) * t - x) < 2.0:
                    return False
        return True

    step = float(cfg["line"].get("gate_step", 48))
    zs, z = [], 60.0
    last = float(zf - 14)
    while z < last - step * .6:
        near = [c for c in np.arange(z - 14, z + 15, 1.0) if ok(c) and (not zs or c - zs[-1] >= 26)]
        if near:
            z = float(min(near, key=lambda c: abs(c - z)))
            zs.append(z)
            z += step
        else:
            z += 8
    zs.append(last)
    return [dict(z=float(q), dx=0.0 if i in (0, len(zs) - 1) else round(gdx(q), 2)) for i, q in enumerate(zs)]


def bake(cfg, tdir, odir):
    rng = np.random.default_rng(int(cfg.get("seed", 1998)))
    os.makedirs(odir, exist_ok=True)
    cid, src, ln = cfg["id"], cfg["source"], cfg["line"]
    L = Line(cfg)
    zf, xc, hw = L.zf, L.xc, L.hw
    dtm, dsm = terrain_of(cfg, tdir)
    b = np.radians(ln["bearing"])
    fr = B.Frame(ln["start"], (ln["start"][0] + zf * np.sin(b), ln["start"][1] + zf * np.cos(b)))
    NEAR, FAR, LZ0, LDZ = B.NEAR, B.FAR, B.LZ0, B.LDZ
    near_end = B.near_end()

    # ---- far field, as bake_course.py makes it
    n = FAR["n"]
    fx = FAR["x0"] + FAR["cell"] * np.arange(n)
    fz = FAR["z0"] + FAR["cell"] * np.arange(n)
    FE, FN = fr.world(*np.meshgrid(fx, fz))
    coarse = B.Coarse(os.path.join(tdir, src["coarse"]), src["epsg"], (FE.min(), FN.min(), FE.max(), FN.max()))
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
    delta_z = None
    if "extend" in cfg:
        # where the mountain does not fall the way the design wants, it is moved to meet it: the same amount right across, so
        # its ridges and forest stay. keep = the stretch of z that stays where the survey put it.
        step = 4.0
        zz = np.arange(-1200.0, B.near_end() + 1, step)
        X, Z = np.meshgrid(np.arange(-60.0, 61, 10), zz)
        E, N = fr.world(X, Z)
        h = dtm(E, N)
        R = np.median(np.where(np.isfinite(h), h, coarse(E, N) + off), axis=1)
        R = ndi.gaussian_filter1d(R, 30 / step, mode="nearest")
        a, b_ = cfg["extend"].get("keep", [0.0, 0.0])
        q = (zz >= a) & (zz <= max(b_, a + 300))
        D = np.interp(zz, L.z, L.y) + float(np.median((R - np.interp(zz, L.z, L.y))[q])) - R
        if b_ > a:
            D *= 1 - ss(a - 100, a + 150, zz) * (1 - ss(b_ - 150, b_ + 100, zz))
        D = np.where(zz > zf + 130, np.interp(zf + 130, zz, D), D)
        D = np.where(zz < -200, np.interp(-200, zz, D), D)
        D = ndi.gaussian_filter1d(D, 90 / step, mode="nearest")
        print(f"extend: moved {D.min():.0f} .. {D.max():.0f} m")
        delta_z = B.shift_of(zz, D, zf)
    inside = ndi.distance_transform_edt(np.pad(have[::4, ::4], 1))[1:-1, 1:-1] * 4
    wl = ss(0, 220, ndi.map_coordinates(inside.astype(np.float32), [(dtm.n1 - FN - 2) / 4, (FE - dtm.e0 - 2) / 4],
                                        order=1, mode="constant", cval=0))
    far = np.where(wl > 0, far + wl * (np.nan_to_num(dtm(FE, FN, a=s8)) - far), far).astype(np.float32)
    if delta_z:
        far += delta_z(*np.meshgrid(fx, fz))
    del FE, FN, inside, wl, filled, w8, s8

    # ---- 1 m work grid: real snowpack
    wx0, wz0, wnx, wnz = NEAR["x0"], NEAR["z0"], 2 * NEAR["nx"] - 1, 2 * NEAR["nz"] - 1
    WX, WZ = np.meshgrid(wx0 + np.arange(wnx), wz0 + np.arange(wnz))
    ground = dtm(*fr.world(WX, WZ))
    if delta_z:
        ground += delta_z(WX, WZ)
    far_w = B.sample(far, WX, WZ, FAR["x0"], FAR["z0"], FAR["cell"]).astype(np.float32)
    cover = np.isfinite(ground)
    dist = ndi.distance_transform_edt(cover)
    ground = np.where(cover, ground, far_w).astype(np.float32)
    ground = (far_w + (ground - far_w) * ss(0, 80, dist)).astype(np.float32)
    med = ndi.median_filter(ground, 5)
    s3, s9 = ndi.gaussian_filter(med, 3), ndi.gaussian_filter(med, 9)
    gy2, gx2 = np.gradient(ndi.gaussian_filter(med, 2))
    gyr, gxr = np.gradient(ndi.gaussian_filter(med, 12))
    road = ndi.gaussian_filter(ndi.maximum_filter(ss(.28, .5, np.hypot(gx2 - gxr, gy2 - gyr)).astype(np.float32), 9), 4)
    snow = s3 + (s9 - s3) * road
    del med, gy2, gx2, gyr, gxr, s3, dist

    # ---- set the designed profile into the mountain: the offset that moves least snow, plus the wanted cut
    zr = wz0 + np.arange(wnz)
    xz, hz = L.xcf(zr), np.interp(zr, L.z, hw)
    run = (zr > 0) & (zr < zf)
    real = B.sample(s9, xz, zr, wx0, wz0, 1.0)
    off_y = float(np.median((real - np.interp(zr, L.z, L.y))[run])) - float(ln.get("cut", 0.0))
    yd = L.y + off_y
    # after the finish: run out gently, then rejoin the mountain
    y0 = B.sample(s9.astype(np.float64), xc, L.z, wx0, wz0, 1.0)
    g0 = np.gradient(y0, LDZ)
    i1 = int(np.searchsorted(L.z, zf + 130))
    prev = (yd[i1] - yd[i1 - 1]) / LDZ
    for i in range(i1 + 1, len(L.z)):
        want = np.clip(g0[i] - .03 * (yd[i - 1] - y0[i]), -.6, -.04)
        prev = min(max(want, prev - LDZ / 60), prev + LDZ / 60)
        yd[i] = yd[i - 1] + prev * LDZ
    cz = np.interp(zr, L.z, yd)
    tilt = np.interp(zr, L.z, L.tilt)
    u = (WX - xz[:, None]).astype(np.float32)

    # ---- the designed corridor and its blend into the mountain
    core = hz + 1.0
    for w in cfg.get("walls", []):
        core = np.where((zr > w["z0"]) & (zr < w["z1"]), np.maximum(core, hz + w["w"] + 3.0), core)
    pipes = pipes_of(cfg)
    for pipe in pipes:
        need = pipe["flat"] + pipe["radius"] + 4 + 3 * pipe["height"] + 2
        core = np.maximum(core, need * ss(pipe["z0"] - 40, pipe["z0"] - 5, zr) * (1 - ss(pipe["z1"] + 5, pipe["z1"] + 40, zr)))
    core = ndi.maximum_filter1d(core, 15)
    core = ndi.gaussian_filter1d(core, 8)
    resid = np.clip(snow - B.sample(s9, xz, zr, wx0, wz0, 1.0)[:, None], -1, 1)
    flat_pipe = 0.0
    for pipe in pipes:
        flat_pipe = np.maximum(flat_pipe, ss(pipe["z0"] - 30, pipe["z0"], zr) * (1 - ss(pipe["z1"], pipe["z1"] + 30, zr)))
    design = (cz[:, None] - (tilt * (1 - flat_pipe))[:, None] * np.clip(u, -core[:, None], core[:, None])).astype(np.float32)
    design += .04 * resid * (1 - flat_pipe)[:, None] if pipes else .06 * resid
    design += features(cfg, u, zr, hz)
    # shoulder: wide enough that the step to the real ground is no wall (about 1 in 2.4)
    need_l = np.abs(B.sample(design - snow, xz - core - 4, zr, wx0, wz0, 1.0))
    need_r = np.abs(B.sample(design - snow, xz + core + 4, zr, wx0, wz0, 1.0))
    sw = [np.maximum(16, float(ln.get("shoulder", 2.6)) * ndi.gaussian_filter1d(ndi.maximum_filter1d(v, 41), 14)) for v in (need_l, need_r)]
    width = np.where(u < 0, sw[0][:, None], sw[1][:, None])
    on_run = (ss(-150, -60, zr) * (1 - ss(zf + 200, zf + 340, zr)))[:, None]
    w = ((1 - ss(core[:, None], core[:, None] + width, np.abs(u))) * on_run).astype(np.float32)
    surf = snow + w * (design - snow)
    del design, w, width, resid, snow, s9

    bd = np.minimum(np.minimum(WX - wx0, wx0 + wnx - 1 - WX), np.minimum(WZ - wz0, wz0 + wnz - 1 - WZ))
    surf = (far_w + (surf - far_w) * ss(0, 140, bd)).astype(np.float32)
    surf = ndi.gaussian_filter(surf, .8)
    ref = float(B.sample(surf, np.array([0.]), np.array([0.]), wx0, wz0, 1.0)[0])
    near = surf[::2, ::2] - ref
    far_rel = far - ref
    assert near.shape == (NEAR["nz"], NEAR["nx"])
    del surf, far_w, u

    nd = near.astype(np.float64)

    def H(x, z):
        return height(nd, x, z)

    # ---- furniture
    rails, houses, kickers = furnish(cfg, L, H)
    gates = make_gates(cfg, L, rails, kickers)

    # ---- trees: the real forest, cleared from the corridor, the walls, rails, houses and landings
    base = json.load(open(os.path.join(odir, cfg["base"] + ".json")))
    treeline = float(cfg["snow"]["treeline"]) - ref
    TE, TN, Th, _ = B.detect_trees(dtm, dsm)
    TE, TN, Th, unknown = B.fill_unknown(TE, TN, Th, dtm, dsm, rng)
    tx, tz = fr.local(TE, TN)
    k = (tx > NEAR["x0"] + 4) & (tx < -NEAR["x0"] - 4) & (tz > NEAR["z0"] + 4) & (tz < near_end - 4)
    k &= H(np.clip(tx, -1090, 1090), np.clip(tz, NEAR["z0"] + 9, near_end - 9)) < treeline + 60
    tx, tz, Th = tx[k], tz[k], Th[k]
    # a designed wood: more trees beside the line wherever the mountain already has forest there
    for q in np.arange(20.0, zf - 20, 2.0):
        for s in (-1.0, 1.0):
            if rng.random() >= float(cfg.get("wood", {}).get("density", 0.0)):
                continue
            x = L.xcf(q) + s * (np.interp(q, zr, core) + rng.uniform(1, 16))
            if np.hypot(tx - x, tz - q).min() > 3.0 and H(x, q) < treeline:
                tx, tz, Th = np.append(tx, x), np.append(tz, q), np.append(Th, rng.uniform(6, 14))
    lat = np.abs(tx - L.xcf(tz))
    on = (tz > -30) & (tz < zf + 140)
    clear = np.interp(tz, L.z, hw) + 2.5
    for pipe in pipes:
        clear = np.where((tz > pipe["z0"] - 20) & (tz < pipe["z1"] + 20), np.interp(tz, L.z, hw) + 9, clear)
    for w_ in cfg.get("walls", []):
        inn = (tz > w_["z0"]) & (tz < w_["z1"])
        clear = np.where(inn, np.maximum(clear, np.interp(tz, L.z, hw) + w_["w"] * .7), clear)
    bad = on & (lat < clear)
    for r in rails:
        for t in np.linspace(0, 1, 12):
            z = r["z0"] + (r["z1"] - r["z0"] + 25) * t
            x = L.xcf(r["z0"]) + r["dx0"] + (r["dx1"] - r["dx0"]) * min(1, t * 1.6) + L.xcf(z) - L.xcf(r["z0"])
            bad |= np.hypot(tx - x, tz - z) < 4.5
    for h in houses:
        bad |= np.hypot(tx - (L.xcf(h["z"]) + h["dx"]), tz - h["z"]) < np.hypot(h["w"], h["d"]) / 2 + 3
    for kk in kickers:
        if kk["h"] >= BIG:
            bad |= (tz > kk["z"] - 25) & (tz < kk["z"] + (130 if kk["h"] > 4 else 70)) & (lat < clear + 4)
    tx, tz, Th = tx[~bad], tz[~bad], Th[~bad]
    cells = np.floor(np.stack((tx, tz), 1) / 1.6).astype(np.int64)
    order = np.argsort(-Th, kind="stable")
    _, first = np.unique(cells[order], axis=0, return_index=True)
    sel = order[first]
    tx, tz, Th = tx[sel], tz[sel], Th[sel]
    if len(tx) > B.tree_cap(zf):
        d = np.hypot(tx - L.xcf(np.clip(tz, 0, zf)), tz - np.clip(tz, 0, zf))
        sel = np.argsort(d, kind="stable")[:B.tree_cap(zf)]
        tx, tz, Th = tx[sel], tz[sel], Th[sel]
    o = np.argsort(tz, kind="stable")
    trees = np.stack((tx[o], tz[o], Th[o]), 1).astype(np.float32)

    # ---- rocks, away from the run
    rough = ground - ndi.gaussian_filter(ground, 3)
    pk = (rough == ndi.maximum_filter(rough, 7)) & (rough > .7) & cover & (road < .15) & (bd > 40)
    r_, c_ = np.nonzero(pk)
    rx, rz, rv = c_ + wx0, r_ + wz0, rough[r_, c_]
    lat = np.abs(rx - L.xcf(rz))
    ok = (~((rz > -40) & (rz < zf + 150) & (lat < np.interp(rz, zr, core) + 6))) & (lat < 260)
    rx, rz, rv = rx[ok], rz[ok], rv[ok]
    if len(rx) > 1200:
        sel = np.argsort(-rv + np.abs(rx - L.xcf(rz)) / 400, kind="stable")[:1200]
        rx, rz, rv = rx[sel], rz[sel], rv[sel]
    o = np.argsort(rz, kind="stable")
    rocks = np.stack((rx[o], rz[o], np.clip(.5 + 1.3 * (rv[o] - .7), .5, 2.6)), 1).astype(np.float32)

    # ---- cliff mask, as bake_course.py makes it
    rib = far_rel - ndi.gaussian_filter(far_rel, 3.2)
    gzf, gxf = np.gradient(ndi.gaussian_filter(far_rel, 1.0), FAR["cell"])

    def noise(freq, seed):
        r = np.random.default_rng(seed)
        g = r.uniform(-1, 1, (int(n * freq) + 4,) * 2).astype(np.float32)
        ij = np.arange(n) * freq
        return ndi.map_coordinates(g, np.meshgrid(ij, ij, indexing="ij"), order=3, mode="nearest") * 1.3

    m = np.hypot(gxf, gzf) + .009 * rib + .20 * noise(.11, 314) + .13 * noise(.31, 315) + .28 * noise(.021, 317)
    pool = m.ravel()[::37][far_rel.ravel()[::37] > treeline]
    th = float(np.quantile(pool, .64))
    cliff = (ss(th - .17, th + .17, m) * 255 + .5).astype(np.uint8)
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
        f.write(hw.astype("<f4").tobytes())
        for arr in (trees, rocks):
            f.write(struct.pack("<i", len(arr)))
            f.write(arr.astype("<f4").tobytes())

    brg = np.degrees(fr.theta)
    rel = lambda v: round(float((v - brg + 180) % 360 - 180), 1)
    fxx, fzz = np.meshgrid(fx, fz)
    river = round(float(np.percentile(far_rel[np.hypot(fxx, fzz - zf) < 4500], 2.0)))
    lt = cfg["light"]
    lines = [f"# {cfg['name']}: written by make_park.py, do not edit by hand",
             f"id {cid}", f"name {cfg['name']}", f"place {cfg['place']}", f"level {cfg['level']}", f"mode {cfg['mode']}",
             f"finish {zf:.0f}", f"edition {cfg.get('edition', 0)}", f"sun {lt['sun'][0]} {rel(lt['sun'][1])}", f"sunfar {lt['sunfar'][0]} {rel(lt['sunfar'][1])}",
             f"light {lt.get('mood', 'day')}", f"river {river}", f"treeline {treeline:.0f}", f"fog {river + 1000}"]
    lines += [f"gate {g['z']:.1f} {g['dx']:.2f}" for g in gates]
    lines += [f"kick {k['z']:.1f} {k['dx']:.1f} {k['h']} {k['L']} {k['hw']}" for k in kickers]
    for pipe in pipes:
        lines.append(f"pipe {pipe['z0']} {pipe['z1']} {pipe['flat']} {pipe['radius']} {pipe['height']}")
    lines += [f"rail {r['type']} {r['z0']:.1f} {r['dx0']:.2f} {r['h0']:.2f} {r['z1']:.1f} {r['dx1']:.2f} {r['h1']:.2f} {r['w']}"
              for r in rails]
    lines += [f"house {h['z']:.1f} {h['dx']:.1f} {h['yaw']} {h['w']} {h['d']} {h['h']}" for h in houses]
    lines += [f"credit {c}" for c in cfg["credits"]["lines"]]
    with open(os.path.join(odir, f"{cid}.course"), "w") as f:
        f.write("\n".join(lines) + "\n")

    r = dict(cfg=cfg, L=L, fr=fr, near=near, trees=trees, gates=gates, kickers=kickers, rails=rails, houses=houses,
             raw=ground - ref, core=core, zr=zr)
    checks, extra = validate(r)
    meta = dict(name=cfg["name"], mode=cfg["mode"], level=cfg["level"], theta=fr.theta, E0=fr.E0, N0=fr.N0,
                start_height=ref, z_finish=zf, gates=gates, kickers=kickers, rails=rails, houses=houses,
                stats=dict(extra, trees=len(trees), rocks=len(rocks), canopy_unknown_km2=unknown),
                attribution=cfg["credits"]["lines"])
    with open(os.path.join(odir, f"{cid}.json"), "w") as f:
        json.dump(meta, f, indent=1)
    print(cid, json.dumps(meta["stats"]))
    for name, val, lim, good in checks:
        v = f"{val:.3f}" if isinstance(val, float) else str(val)
        print(f"{name:52} {v:>16}  {lim:14} {'pass' if good else 'FAIL'}")
    return r


def validate(r):
    cfg, L, near, rails, kickers, gates, trees = (r[k] for k in ("cfg", "L", "near", "rails", "kickers", "gates", "trees"))
    zf, mode = L.zf, cfg["mode"]
    nd = near.astype(np.float64)
    H = lambda x, z: height(nd, x, z)
    z = np.arange(0, zf + .1, 1.0)
    x = L.xcf(z)
    w = np.interp(z, L.z, L.hw)
    s = np.concatenate(([0], np.cumsum(np.hypot(1, np.diff(x)))))
    y = H(x, z)
    g4 = (y[4:] - y[:-4]) / (s[4:] - s[:-4])
    gl = ndi.gaussian_filter1d(np.gradient(y) / np.gradient(s), 2)
    dg = np.abs(gl[10:] - gl[:-10])
    lips = [k["z"] for k in kickers]
    vr = float(10 / max(1e-9, dg.max()))
    run = z > 40
    d1 = np.gradient(L.xc, B.LDZ)
    curv = np.abs(np.gradient(d1, B.LDZ)) / (1 + d1 ** 2) ** 1.5
    on = (L.z > 0) & (L.z < zf)
    # straights: cross slope within the corridor, away from bends
    bend = ndi.maximum_filter1d(np.abs(np.interp(z, L.z, L.tilt)), 31)
    mounds = np.zeros(len(z), bool)
    for m in cfg.get("mound", []):
        mounds |= np.abs(z - m["z"]) < m["len"] / 2 + 4
    U = np.linspace(-1, 1, 15)
    X = x[:, None] + U * (w[:, None] - 2)
    cross = np.abs(H(X + 1, z[:, None] + 0 * U) - H(X - 1, z[:, None] + 0 * U)) / 2
    flat = (bend < .03) & ~mounds & run
    cr = float(np.percentile(cross[flat], 99)) if flat.any() else 0.0
    # down the three lanes, not only the middle
    lane = 99.0, -99.0
    for f in (-.6, 0.0, .6):
        yy = H(x + f * w, z)
        g = (yy[6:] - yy[:-6]) / 6
        keep = (~mounds[3:-3]) & (z[3:-3] > 40) & (bend[3:-3] < .03)
        if keep.any():
            lane = min(lane[0], float(g[keep].min())), max(lane[1], float(g[keep].max()))

    land = -9.0
    for k in kickers:
        if k["h"] < BIG:
            continue
        a, b = (k["z"] + 20, k["z"] + 90) if k["h"] > 4 else (k["z"] + 1, k["z"] + 45)
        q = np.arange(a, b)
        yy = H(L.xcf(q) + k["dx"], q)
        land = max(land, float((yy[-1] - yy[0]) / (b - a)))
    gz = np.array([g["z"] for g in gates])
    jumps = [k["z"] for k in kickers if k["h"] >= BIG]
    flying = 0 if mode in ("pipe", "air") else sum(-14 < g - l < 65 for g in gz for l in jumps)
    # rails: clearance over the ground all along, landing room, sensible heights
    low, high, crowd, entry = 9.0, 0.0, [], []
    for i, a in enumerate(rails):
        xa, xb = L.xcf(a["z0"]) + a["dx0"], L.xcf(a["z1"]) + a["dx1"]
        ya, yb = H(xa, a["z0"]) + a["h0"], H(xb, a["z1"]) + a["h1"]
        t = np.linspace(0, 1, 40)
        zz = a["z0"] + (a["z1"] - a["z0"]) * t
        cl = ya + (yb - ya) * t - H(xa + (xb - xa) * t, zz)
        if a["type"] != "roof":
            low, high = min(low, float(cl.min())), max(high, float(cl.max()))
        chained_in = any(abs(o["z1"] - a["z0"]) < .1 and abs(o["dx1"] - a["dx0"]) < .1 for o in rails)
        chained_out = any(abs(o["z0"] - a["z1"]) < .1 and abs(o["dx0"] - a["dx1"]) < .1 for o in rails)
        if not chained_in and a["h0"] > .35:
            if not a.get("linked") and not any(1.5 <= a["z0"] - k["z"] <= 6 and abs(k["dx"] - a["dx0"]) < 1.2 for k in kickers):
                entry.append(a["z0"])
        if not chained_out:
            for o in rails:
                if o is not a and o["type"] != "roof" and -0.1 < o["z0"] - a["z1"] < 20 and abs(o["dx0"] - a["dx1"]) < 2:
                    crowd.append(a["z1"])
            for k in kickers:
                if 0 < k["z"] - a["z1"] < 20 and abs(k["dx"] - a["dx1"]) < 2:
                    crowd.append(a["z1"])
    tx, tz = trees[:, 0], trees[:, 1]
    lat = np.abs(tx - L.xcf(tz))
    inside = int(((tz > -25) & (tz < zf + 100) & (lat < np.interp(tz, L.z, L.hw) + 1.5)).sum())
    # houses must leave the guide line free
    block = 0
    lx = B.line_through_gates(z, gates, L.xcf)
    for h in r["houses"]:
        half = (abs(np.cos(np.radians(h["yaw"]))) * h["w"] + abs(np.sin(np.radians(h["yaw"]))) * h["d"]) / 2
        q = np.abs(z - h["z"]) < h["d"] / 2 + 3
        block += int((np.abs(lx[q] - L.xcf(h["z"]) - h["dx"]) < half + 1.5).any())
    through = []
    for a in rails:
        if a["type"] == "roof":
            continue
        t = np.linspace(0, 1, 60)
        zz = a["z0"] + (a["z1"] - a["z0"]) * t
        xa, xb = L.xcf(a["z0"]) + a["dx0"], L.xcf(a["z1"]) + a["dx1"]
        xx = xa + (xb - xa) * t
        for h in r["houses"]:
            c_, s_ = np.cos(np.radians(h["yaw"])), np.sin(np.radians(h["yaw"]))
            du, dv = xx - L.xcf(h["z"]) - h["dx"], zz - h["z"]
            if ((np.abs(du * c_ - dv * s_) < h["w"] / 2 + 1) & (np.abs(du * s_ + dv * c_) < h["d"] / 2 + 1)).any():
                through.append(a["z0"])
    # no wall of snow: the steepest ground beside the run, outside any designed wall
    q = z[::4]
    steep = 0.0
    for sgn in (-1, 1):
        for d in (np.arange(3, 30, 3.0)):
            xx = L.xcf(q) + sgn * (np.interp(q, r["zr"], r["core"]) + d)
            raw = B.sample(r["raw"].astype(np.float64), xx, q, B.NEAR["x0"], B.NEAR["z0"], 1.0)
            raw2 = B.sample(r["raw"].astype(np.float64), xx + sgn * 3, q, B.NEAR["x0"], B.NEAR["z0"], 1.0)
            v = np.abs(H(xx + sgn * 3, q) - H(xx, q)) / 3 - np.abs(raw2 - raw) / 3
            steep = max(steep, float(np.percentile(v, 98)))
    ngr = len(rails)
    c = [("z of finish (m)", zf, "380..7000", 380 <= zf <= 7000),
         ("max |xc| (m)", float(np.abs(L.xc).max()), "<= 100", np.abs(L.xc).max() <= 100),
         ("max |dxc/dz|", float(np.abs(d1[on]).max()), "<= 0.5", np.abs(d1[on]).max() <= .5),
         ("min plan radius (m)", float(1 / max(1e-9, curv[on].max())), ">= 38", 1 / max(1e-9, curv[on].max()) >= 38),
         ("half width (m)", f"{L.hw[on].min():.1f}..{L.hw[on].max():.1f}", "8.5..24", L.hw[on].min() >= 8.4 and L.hw[on].max() <= 24),
         ("grade over 4 m, after z 40", f"{g4[40:].min():.2f}..{g4[40:].max():.2f}", "-0.75..-0.06", g4[40:].min() >= -.75 and g4[40:].max() <= -.055),
         ("grade down side lanes on straights", f"{lane[0]:.2f}..{lane[1]:.2f}", "-0.8..-0.02", lane[0] >= -.8 and lane[1] <= -.02),
         ("min vertical radius over 10 m (m)", vr, ">= 40", vr >= 40),
         ("cross slope on straights, 99th percentile", cr, "< 0.12", cr < .12),
         ("extra steepness of ground beside the run", steep, "< 0.75", steep < .75),
         ("flattest landing of a jump", land if land > -9 else "none", "<= -0.25", land <= -.245),
         ("gates", len(gates), "2..60", 2 <= len(gates) <= 60),
         ("gates in the air or on a landing", flying, "0", flying == 0),
         ("grindables", ngr, f">= {cfg.get('min_grind', 0)}", ngr >= cfg.get("min_grind", 0)),
         ("rail clearance over ground (m)", f"{low:.2f}..{high:.2f}" if ngr else "none", "0.1..4.5", ngr == 0 or (low >= .1 and high <= 4.5)),
         ("rails above 0.35 m with no kick to reach them", str(entry), "[]", not entry),
         ("rail ends with something within 20 m", str(crowd), "[]", not crowd),
         ("houses on the guide line", block, "0", block == 0),
         ("rails running into a house", str(through), "[]", not through),
         ("trees in the corridor", inside, "0", inside == 0),
         ("trees", len(trees), f"<= {B.tree_cap(zf)}", len(trees) <= B.tree_cap(zf))]
    extra = dict(length_m=round(float(s[-1])), drop_m=round(float(y[0] - y[-1])), kickers=len(kickers),
                 grindables=ngr, houses=len(r["houses"]), gates=len(gates),
                 fails=[n for n, _, _, good in c if not good])
    return c, extra


def render(r, out):
    import matplotlib
    matplotlib.use("Agg")
    import matplotlib.pyplot as plt
    from matplotlib.colors import LightSource
    from matplotlib.patches import Rectangle
    from matplotlib.transforms import Affine2D
    os.makedirs(out, exist_ok=True)
    L, near, trees, cfg = r["L"], r["near"].astype(np.float64), r["trees"], r["cfg"]
    zf = L.zf
    H = lambda x, z: height(near, x, z)
    ext = [-1100, 1100, -500, B.near_end()]
    hs = LightSource(315, 35).hillshade(near, vert_exag=2, dx=2, dy=2)
    n = max(1, int(np.ceil(zf / 450)))
    fig, ax = plt.subplots(1, n, figsize=(3.6 * n, 13), dpi=90, squeeze=False)
    col = dict(rail="red", box="orange", log="saddlebrown", pipe="magenta", fence="black", roof="cyan")
    z = np.arange(-40, zf + 60, 1.0)
    for i, a in enumerate(ax[0]):
        a.imshow(hs, cmap="gray", origin="lower", extent=ext)
        a.scatter(trees[:, 0], trees[:, 1], s=6, c="#1b6e33", linewidths=0)
        for o in (-1, 1):
            a.plot(L.xcf(z) + o * np.interp(z, L.z, L.hw), z, "b--", lw=.6)
        a.plot([L.xcf(g["z"]) + g["dx"] for g in r["gates"]], [g["z"] for g in r["gates"]], "o", c="blue", ms=3)
        for k in r["kickers"]:
            x = L.xcf(k["z"]) + k["dx"]
            a.add_patch(Rectangle((x - k["hw"], k["z"] - k["L"]), 2 * k["hw"], k["L"], fc="yellow", ec="k", alpha=.6))
        for q in r["rails"]:
            a.plot([L.xcf(q["z0"]) + q["dx0"], L.xcf(q["z1"]) + q["dx1"]], [q["z0"], q["z1"]], c=col[q["type"]], lw=2, marker=".")
        for h in r["houses"]:
            x = L.xcf(h["z"]) + h["dx"]
            p = Rectangle((x - h["w"] / 2, h["z"] - h["d"] / 2), h["w"], h["d"], fc="#8a4b32", ec="k")
            p.set_transform(Affine2D().rotate_deg_around(x, h["z"], h["yaw"]) + a.transData)
            a.add_patch(p)
        lo, hi = i * zf / n - 20, (i + 1) * zf / n + 20
        cx = float(L.xcf((lo + hi) / 2))
        a.set_xlim(cx - 55, cx + 55), a.set_ylim(lo, hi), a.set_aspect("equal")
    plt.tight_layout(), plt.savefig(f"{out}/plan.png"), plt.close()

    z = np.arange(-60, zf + 200, 1.0)
    y = H(L.xcf(z), z)
    raw = B.sample(r["raw"].astype(np.float64), L.xcf(z), z, -1100.0, -500.0, 1.0)
    fig, ax = plt.subplots(2, 1, figsize=(16, 7), dpi=90, sharex=True)
    ax[0].plot(z, raw, "0.6", label="real ground"), ax[0].plot(z, y, "b", label="snow"), ax[0].legend()
    ax[1].plot(z, np.gradient(y)), ax[1].set_ylim(-.8, .1)
    for a in ax:
        for k in r["kickers"]:
            a.axvline(k["z"], color="y", lw=1)
        for q in r["rails"]:
            a.axvspan(q["z0"], q["z1"], color="r", alpha=.15)
        a.axvline(zf, color="k"), a.grid(alpha=.3)
    plt.tight_layout(), plt.savefig(f"{out}/profile.png"), plt.close()

    zs = np.linspace(20, zf, 10)
    fig, ax = plt.subplots(5, 2, figsize=(16, 12), dpi=80)
    for a, q in zip(ax.ravel(), zs):
        x = L.xcf(q) + np.arange(-70, 70.1, 1.0)
        a.plot(x, B.sample(r["raw"].astype(np.float64), x, q + 0 * x, -1100.0, -500.0, 1.0), "0.6")
        a.plot(x, H(x, q + 0 * x), "b")
        for o in (-1, 1):
            a.axvline(L.xcf(q) + o * np.interp(q, L.z, L.hw), color="b", ls="--", lw=.6)
        a.set_title(f"z = {q:.0f}"), a.set_aspect("equal", adjustable="datalim"), a.grid(alpha=.3)
    plt.tight_layout(), plt.savefig(f"{out}/sections.png"), plt.close()


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("config", nargs="+")
    ap.add_argument("--terrain", required=True, help="folder of tiles, or the folder that holds one such folder per base")
    ap.add_argument("--out", required=True)
    ap.add_argument("--review")
    ap.add_argument("--place", help="BASE.json: print suggested start and bearing, then stop")
    a = ap.parse_args()
    for path in a.config:
        with open(path, "rb") as f:
            cfg = tomllib.load(f)
        tdir = os.path.join(a.terrain, cfg["base"])
        tdir = tdir if os.path.isdir(tdir) else a.terrain
        if a.place:
            print("==", cfg["id"])
            place(cfg, tdir, a.place)
            continue
        r = bake(cfg, tdir, a.out)
        if a.review:
            render(r, os.path.join(a.review, cfg["id"]))


if __name__ == "__main__":
    main()
