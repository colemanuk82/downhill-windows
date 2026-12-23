#!/usr/bin/env python3
"""Find descents worth riding in a coarse elevation model.

    python3 find_lines.py DEM.tif [DEM2.tif ...] --at LAT,LON --radius 3 --length 1450 --grade 0.35 0.45 --max 0.75

Tries every straight line of the given length around the point, in 36 directions, and prints the best few: always
downhill, never too steep, with as much roll as possible. Works on Copernicus GLO-30 tiles (EPSG:4326), whose 30 m
cells hide small cliffs, so treat the answer as a short list for bake_course.py and not as a course.
Needs numpy, rasterio and pyproj.
"""
import argparse
import numpy as np
import rasterio
from pyproj import Transformer
from rasterio.windows import from_bounds

ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
ap.add_argument("dem", nargs="+")
ap.add_argument("--at", required=True, help="LAT,LON of the middle of the search")
ap.add_argument("--radius", type=float, default=3, help="kilometres")
ap.add_argument("--length", type=float, default=1450, help="metres, start to finish")
ap.add_argument("--grade", type=float, nargs=2, default=(.35, .45), help="mean grade: drop over length, from and to")
ap.add_argument("--min", type=float, default=.08, help="flattest 100 m allowed")
ap.add_argument("--max", type=float, default=.75, help="steepest 100 m allowed")
ap.add_argument("--epsg", type=int, default=2056, help="CRS for the printed coordinates")
ap.add_argument("--best", type=int, default=4)
a = ap.parse_args()
lat, lon = map(float, a.at.split(","))
to = Transformer.from_crs(4326, a.epsg, always_xy=True)
found = []
for path in a.dem:
    with rasterio.open(path) as d:
        b, rlat = d.bounds, a.radius / 111.2
        rlon = rlat / np.cos(np.radians(lat))
        pad = a.length / 111200 * 1.6
        box = (max(lon - rlon - pad, b.left), max(lat - rlat - pad, b.bottom), min(lon + rlon + pad, b.right), min(lat + rlat + pad, b.top))
        if box[0] >= box[2] or box[1] >= box[3]:
            continue
        w = from_bounds(*box, d.transform)
        h, t = d.read(1, window=w), d.window_transform(w)
    my, mx = -t.e * 111200, t.a * 111320 * np.cos(np.radians(lat))
    rows, cols = h.shape
    J, I = np.mgrid[1:rows - 1:2, 1:cols - 1:2]
    near = np.hypot((t.f + J * t.e - lat) * 111.2, (t.c + I * t.a - lon) * 111.32 * np.cos(np.radians(lat))) < a.radius
    J, I = J[near], I[near]
    steps = np.arange(0, a.length + 1, 50)
    for bearing in range(0, 360, 10):
        dx, dy = np.sin(np.radians(bearing)) / mx, -np.cos(np.radians(bearing)) / my
        ok = (J + a.length * dy > 1) & (J + a.length * dy < rows - 2) & (I + a.length * dx > 1) & (I + a.length * dx < cols - 2)
        j, i = J[ok], I[ok]
        if not len(j):
            continue
        p = np.stack([h[np.rint(j + s * dy).astype(int), np.rint(i + s * dx).astype(int)] for s in steps])
        g, mean = (p[:-2] - p[2:]) / 100, (p[0] - p[-1]) / steps[-1]
        good = (mean > a.grade[0]) & (mean < a.grade[1]) & (g.min(0) > a.min) & (g.max(0) < a.max)
        score = .8 * g.std(0) + g.min(0)
        for q in np.flatnonzero(good):
            e, n = to.transform(t.c + (i[q] + .5) * t.a, t.f + (j[q] + .5) * t.e)
            found.append((score[q], e, n, bearing, p[0, q], p[-1, q], g[:, q].min(), g[:, q].max()))
found.sort(reverse=True)
kept = []
for f in found:
    if all(np.hypot(f[1] - k[1], f[2] - k[2]) > 500 for k in kept):
        kept.append(f)
    if len(kept) == a.best:
        break
print(f"{len(found)} lines")
for s, e, n, bearing, top, end, lo, hi in kept:
    fe, fn = e + a.length * np.sin(np.radians(bearing)), n + a.length * np.cos(np.radians(bearing))
    print(f"start [{e:.0f}, {n:.0f}]  finish [{fe:.0f}, {fn:.0f}]  bearing {bearing:3d}  {top:.0f} to {end:.0f} m, drop {top - end:.0f} m, grade {lo:.2f} to {hi:.2f}")
