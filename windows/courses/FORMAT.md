# The course file, NAME.dhc

This is the brief Bruson was built to, so the numbers are for a Medium run of 1.45 km. Longer runs, up to 7 km, have a longer near grid (to finish + 850 m), more gates, more kickers and up to 80,000 trees. Where this differs from `tools/bake_course.py`, the script is right.

Local frame (metres). Origin = start point on the ground. z = straight down the chord from start to finish, x = to the rider's RIGHT
(bearing of z is theta, bearing of x is theta + 90 deg), y = up, relative to the start's height. No mirroring: this is the real place.
E = E0 + z*sin(theta) + x*cos(theta);  N = N0 + z*cos(theta) - x*sin(theta).   (bearing clockwise from grid north, EPSG:2056)

## Output file: windows/courses/NAME.dhc (little endian, packed, no padding)
| field | type | notes |
|---|---|---|
| magic | 4 bytes | `DHC1` |
| near.x0, near.z0, near.cell | 3 x f32 | cell = 2.0; suggested x -1100..1100, z -500..2300 (limit to lidar cover; fill outside with GLO-30, feathered) |
| near.nx, near.nz | 2 x i32 | columns (x), rows (z) |
| near.lo, near.step | 2 x f32 | height y = lo + step * value |
| near data | nx*nz x u16 | row major, row = z |
| far.n | i32 | 2048 |
| far.x0, far.z0, far.cell | 3 x f32 | must be -19000, -2000, 36000/2048 |
| far.lo, far.step | 2 x f32 | |
| far data | n*n x u16 | GLO-30 resampled with a cubic filter, y relative to the start |
| far cliff | n*n x u8 | 0..255 = how bare of snow the rock is (steep ground and convex ribs shed snow, gullies and benches hold it). Follow the end of World::buildRange() in src/World.h: about 36 % of ground above the tree line should be bare |
| line.n | i32 | 5900 for runs up to 1.56 km, else 2 * (finish + 1340) |
| line.xc | n x f32 | centre line x at z = -160 + 0.5*i |
| line.hw | n x f32 | half width of the ridden corridor there, 8.5 to 14 |
| trees.n | i32 | |
| trees | n x (f32 x, f32 z, f32 height) | from canopy height local maxima, sorted by z |
| rocks.n | i32 | |
| rocks | n x (f32 x, f32 z, f32 size) | size 0.5..2.6, where the lidar shows boulders/outcrops |

Also written: windows/courses/NAME.json with theta, E0, N0, start height, z of finish, gates, kickers, drops and statistics.

## The line
* z from 0 to Z_FINISH (about 1400 to 1500), and valid data from z = -160 to 2790 (hold/extrapolate xc smoothly outside the run).
* |xc| <= 100, |d xc/dz| <= 0.28, radius of curvature >= 70 m, C1-smooth. Follow the natural fall line and natural gullies/rolls so that the
  ground is roughly level ACROSS the corridor (that matters most: the rider slides sideways on cross slope).
* The near grid is the snow surface, not the summer ground: smooth the DTM as a 1-2 m snowpack would (gaussian sigma about 3 m off the line), remove
  buildings, roads cut into the slope, lift pylons and ditches, and inside the corridor (|x-xc| < hw, feathered to 0 at hw + 14 m) smooth more
  (sigma about 7 m) and reduce cross slope as a groomer would, keeping the long profile real. Never sharper than a 60 m radius along the line
  except at natural lips. Every point of the run must descend: along-line grade between -0.12 and -0.75, no uphill before the finish.
  After the finish ease to about -0.12 by z = Z_FINISH + 60 for a run-out 80 m long, feathered into the real ground.
* Halden for comparison: 1424 m long, 586 m drop, half width 9 to 14 m, grades 0.35 to 0.46 with rolls, centre line swinging about +/-29 m.

## Furniture (json)
* gates: 21 to 24 of {z, dx}: z spacing 35 to 105 m, first at about z = 60, last within 25 m of the finish; dx in [-5, 5], |x change| between
  successive gates gentle enough at 20-28 m/s. None within 12 m after or 14 m before a kicker lip.
* kickers: 5 or 6 of {z, dx, h, L, hw} like KICKS in src/World.h (h 1.3 to 2.5, L 12 to 14, hw 2.6 to 3.4). A kicker needs 25 m of straight
  approach and a landing at least 0.30 steep for the 45 m after it, with no gate or tree in it.
* one fork: a gate index whose next feature is a pair of kickers side by side (dx about +5 and -5.6), as at gate 8 in Halden.
* drops: 3 of {z, h, L}: places where the real profile rolls over from flatter to steeper; the game builds a wind lip of height h (1.2 to 2.6) over
  approach length L (about 20) there. Steepest long landing for the last one.
* Remove trees nearer than 4.5 m to the gate line, and all trees inside |x-xc| < hw + 1.5 except about 15 to 20 "islands" well clear of the line.

# Open mountains: the .course lines

Everything here is read only with `open 1`. z and x are metres in the course's own frame; x is absolute except where it says dx, which is from the line's centre `xc`.

| line | what it is |
|---|---|
| `open 1` | ridden anywhere, no corridor |
| `side 850` | how far either side of x = 0 |
| `route Larch Road\|easy` then `rp Z X HW` | a named, groomed run (easy, medium, hard, expert) and its points, z rising |
| `drop_at NAME\|Z\|X\|YAWDEG` | a place the helicopter leaves you; the first is the default |
| `feature NAME\|Z\|X\|R` | a named place, found by coming within R |
| `secret Z X` | a hidden cairn |
| `stage 1 of 3\|NAME`, `next ID`, `hidden 1` | one long descent over several courses, joined in cloud: the last 110 m of one and the first 90 m of the next are the same shoulder, centred on x = 0 |
| `whole R P S N` | first stage only: the whole descent's best time, best time without tricks, best score and best score without flips, each as a multiple of the first stage's own. `--test` on that stage measures them and prints the line; medals are made from it |
| `cave Z0 X0 Z1 X1 WIDTH HEIGHT NAME` then `cp Z X` | a tunnel: the survey holds the trench, the game lays the roof |
| `canyon Z0 Z1 FLAT R H ROUTE NAME` | halfpipe riding along a shaped gully; spaces in ROUTE are written `_` |
| `gorge Z GAP X0 X1 BRIDGE_X BRIDGE_W NAME` | a cut across the way, with a bridge laid over it |
| `ship Z X YAW NAME` | an old ship held in the ice, bow along YAW (degrees, 0 = +z). Hull 52 m x 11 m; the game lays a snow ramp from 52 m behind the middle on to the stern, and the deck runs to a drop off the bow at +24 m. Wants even ground, clear for 70 m before and 75 m after |
| `plane Z X YAW NAME` | a wrecked cargo plane, 44 m x 36 m: ride through the hull, or off the torn wing 8 m to its right |
| `mine Z X YAW NAME` | a headframe, winding house and ore track, 44 m x 32 m; the track's near rail can be ground |
| `icefall Z0 Z1 X0 X1 NAME` | ice towers of 3-10 m with lanes between |
| `frozenfall Z X WIDTH HEIGHT NAME` | ice hung on a cliff of the survey found within 25 m of Z |
| `towers Z X GAP HEIGHT NAME` | two rock towers, their middles GAP apart |
| `speedtrap Z X`, `crowd_at Z X N` | a measured point, and people standing about |

`kick`, `rail` and `house` stay as on the other mountains, with dx from the centre line, which may be hundreds of metres. No steepening, width changes, ruts or bumps are added to an open mountain.
