# Adding a course

A course is one config file in `src/`, baked from free terrain data into `<id>.dhc` (grids, line, trees, rocks),
`<id>.course` (the text the game reads) and `<id>.json` (metadata and statistics).

## 1. Get the data (into one folder)
* Bare-ground terrain (DTM) and surface model with canopy (DSM), 0.5 or 1 m GeoTIFF tiles, one projected CRS in metres.
  Switzerland: swissALTI3D and swissSURFACE3D Raster (attribution "(c)swisstopo").
* A coarse surround DEM reaching about 35 km: Copernicus GLO-30 (keep its two attribution texts).

Holes in the DSM are tolerated: trees there are borrowed statistically from known forest at a like altitude.
The DTM should reach about 1.1 km either side of the run; beyond its edge the coarse DEM takes over.

## 2. Write `src/<id>.toml` (copy `src/bruson.toml`)
| key | meaning |
|---|---|
| `id`, `name`, `place` | file name and on-screen names |
| `level` | `Easy`, `Medium`, `Hard` or `Expert`. Shown in the game, and sorts the list |
| `rules.*` | what the level allows; see TRACKS.md. Leave out for Medium |
| `seed` | optional random seed |
| `edition` | raise by one when a course is re-laid: old bests and ghosts stop counting |
| `extend.grade`, `.anchor`, `.smooth` | made-up pitch where the real ground is too flat: see TRACKS.md |
| `source.dtm`, `.dsm`, `.coarse` | file globs, relative to `--terrain` |
| `source.epsg` | CRS of the DTM and DSM |
| `line.start`, `line.finish` | easting, northing. Leave both out to search |
| `line.search_box`, `line.search_bearing` | `[e0, n0, e1, n1]` for the start and `[from, to]` compass degrees, when searching |
| `line.length`, `line.drop` | target length and `[min, max]` drop (search only) |
| `line.half_width` | `[z, metres]` pairs, 8.5 to 14 |
| `snow.treeline` | absolute height in metres |
| `light.sun`, `light.sunfar` | `[elevation, compass bearing]`; let it rake across the run |
| `features.drop_names` | three to five, capitals, two words at most |
| `features.drop_heights` | wind lip heights, 1.2 to 2.6 |
| `features.kickers` | kicker sites wanted (the second is the twin pair); fewer are placed if the ground has no room |
| `credits.lines` | attribution printed by the game |

## 3. Bake and check
    python3 windows/tools/bake_course.py windows/courses/src/<id>.toml --terrain DIR --out windows/courses --review DIR
Needs numpy, scipy, rasterio, pyproj, Python 3.11+, and matplotlib for `--review`. About 20 s, 60 s with pictures.
The script prints every course rule with pass or FAIL. When searching, copy the printed `start`/`finish` you like into
the config. Look at the review pictures (plan, long profile, cross sections, two views).

## 4. Ride test
Copy `<id>.dhc`, `<id>.course`, `<id>.json` beside the game in `courses/` and run `Downhill.exe --test --course <id>`.
It should report no rescues and nearly every gate with and without tricks.

## What the baker does for you
Groomed corridor and start bench, finish run-out, gate, kicker, fork and drop placement (no gates before a lip,
in the air or on a landing), trees, rocks, far mountains and bare-rock mask.
