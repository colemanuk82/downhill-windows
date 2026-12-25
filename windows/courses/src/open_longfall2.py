# The Long Fall, stage 2 of 3, Blue Tongue: a glacier, its crevasse gullies, a cliff band with gaps. make_open.py.
import os, runpy, sys
import numpy as np
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "tools"))
import make_world as W
CREDITS = runpy.run_path(os.path.join(os.path.dirname(os.path.abspath(__file__)), "open_common.py"))["CREDITS"]
ZF = 6600


# the glacier's own curve, and the blue crevasse cut along part of it
PATHS = [dict(name="crevasse", pts=[(1500, -330, 6), (1650, -300, 6), (1800, -240, 6), (1950, -140, 6), (2100, -40, 6)])]
LINE = [(0, 0), (500, -60), (1300, -340), (1500, -330), (1650, -300), (1800, -240), (1950, -140), (2100, -40), (2300, 60), (3200, 260), (3420, 260), (4000, 80),
        (4600, -40), (5000, -130), (5500, 90), (6000, -40), (ZF, 0)]
JUMPS = [(-40, 700), (-200, 1150), (250, 1400), (80, 2350), (-300, 2400), (220, 2950), (280, 3180), (-560, 2000), (600, 1900), (50, 4350),
         (-370, 4700), (300, 4900), (-60, 5350), (200, 5900), (-500, 5700)]
KEEP = [(x, z, 45) for x, z in JUMPS] + [(-220, z, 90) for z in range(1400, 2350, 90)] + [(-430, z, 100) for z in range(2500, 2850, 80)] \
    + [(x, z, 60) for x, z in [(-560, 2720), (-600, 2800), (-590, 2940), (-550, 3060)]]


# where the lip of the cliff doors lies at x = 260, as cliffband(3420, ..., wave=45, seed=29) draws it
_n = W.Noise(29)
GATE_Z = float(3420 + 45 * _n(np.array([260 / 130.0]), np.array([3.0]))[0] + 11.25 * _n(np.array([260 / 37.0]), np.array([9.0]))[0])


def shape(f, rng):
    f.benches(75.0, 300.0, seed=8)
    # the ice river, curving
    f.spur([(450, 0, 260, -8), (1300, -350, 330, -36), (2300, 40, 360, -40), (3200, 280, 310, -30), (4200, 60, 260, -20), (5200, -80, 180, -8)],
           ends=(500, 500))
    # moraines along its banks, a way round the icefall on either side
    f.spur([(700, -330, 50, 8), (1300, -700, 60, 18), (2300, -360, 60, 18), (3100, -90, 55, 12)], p=1.3, soft=False, ends=(250, 250), wander=12, seed=3)
    f.spur([(700, 330, 50, 8), (1300, 20, 60, 16), (2300, 420, 60, 20), (3100, 600, 55, 14)], p=1.3, soft=False, ends=(250, 250), wander=12, seed=4)
    # great walls, and the Nunatak that splits the lower glacier
    f.spur([(300, -720, 160, 40), (1500, -840, 200, 90), (2800, -700, 300, 98), (3900, -640, 220, 80), (5200, -600, 180, 50), (5900, -600, 120, 0)],
           ends=(600, 450), wander=24, seed=41, saddles=[(2000, .4, 150)])
    f.spur([(200, 640, 150, 40), (1200, 560, 220, 100), (2200, 800, 220, 90), (3200, 760, 200, 70), (4000, 700, 180, 30)],
           ends=(600, 450), wander=24, seed=42)
    f.spur([(3800, 120, 90, 20), (4600, 110, 250, 115), (5300, 180, 240, 95), (6000, 260, 130, 0)], ends=(500, 450), wander=18, seed=43,
           saddles=[(4850, .45, 130)])
    # crevasse gullies slanting across the ice
    for z, x0, x1 in [(900, -300, 40), (1100, 120, -150), (1250, -150, -450), (1750, 80, 300), (2250, 320, 40), (2450, -200, 100),
                      (2500, 350, 120), (2900, 100, 400)]:
        f.ridge([(z, x0), (z + 190, x1)], -6, 17, ends=60, soft=True, wander=5, seed=z % 61)
    # the icefall: a step across the ice and a crowd of seracs standing in it
    f.cliffband(2700, -230, 420, 6, gaps=[(-170, 8, 30), (80, 20, 46), (340, 6, 30)], wave=30, seed=51)
    for _ in range(90):
        x, z = rng.uniform(-200, 420), rng.uniform(2560, 2880)
        if abs(x - 80) > 26 and not (20 < x < 220 and 2710 < z < 2900):      # the game's own seracs stand in that box
            f.knob(x, z, rng.uniform(4, 8), rng.uniform(5, 10), rng.uniform(3.0, 6.0))
    # the cliff doors
    f.cliffband(3420, -650, 660, 8, gaps=[(-420, 5, 36), (-180, 11, 40), (260, 24, 52), (430, 4, 34), (560, 15, 42)], wave=45, seed=29)
    f.cliffband(3760, -420, 0, 4, gaps=[(-300, 8, 26), (-90, 14, 30)], wave=25, seed=37)
    f.cliffband(5150, -520, -160, 5, gaps=[(-430, 6, 30), (-260, 13, 36)], wave=20, seed=38)
    for rows in [[(3600, -330, 25, -5), (4400, -200, 60, -12), (5000, -330, 40, -5)], [(3700, 420, 25, -5), (4500, 520, 55, -11), (5200, 420, 30, -4)],
                 [(4500, -250, 30, -5), (5100, -100, 70, -14), (5700, -250, 40, -5)], [(5300, 620, 30, -5), (5900, 450, 55, -10), (6200, 200, 30, -3)]]:
        f.spur(rows, p=1.3, soft=False, ends=(180, 200), wander=16, seed=int(rows[0][0]) % 97)
    for x, z in JUMPS:
        f.roll(x, z + 22, 38, 3.4)
    f.clutter(rng, 350, ZF - 380, dict(rib=5, rocks=4, lip=3, gut=2), keep=KEEP, step=(105.0, 120.0), rocky=True)
    f.play(rng, 260, ZF - 330, keep=KEEP + [(x, z, 45) for z, x, _ in PATHS[0]["pts"]] + [(-300, 1520, 50), (-340, 1400, 50)])


MAP = dict(
    id="longfall2", name="The Long Fall", place="Chugach, Alaska", level="Expert", stage="2 of 3|Blue Tongue", next="longfall3", hidden=1,
    join_in=True, join_out=True, where=dict(lat=61.20, lon=-146.25, heading=180), finish=ZF, side=900, seed=63, relief=.22,
    grades=[[0, -.22], [500, -.22], [700, -.36], [950, -.36], [1200, -.16], [1800, -.17], [2100, -.32], [2350, -.17], [2650, -.48], [2850, -.45],
            [3050, -.16], [3300, -.20], [3500, -.50], [3850, -.45], [4100, -.17], [4400, -.34], [4650, -.34], [4900, -.16], [5200, -.36],
            [5500, -.34], [5800, -.17], [6200, -.22], [ZF + 900, -.22]],
    shape=shape, feather=5, detail=.9, ribs=1.4,
    line=LINE, paths=PATHS,
    # the camp, and a second start above the Giant's Stride facing its bridge (which also lays a line of descent over the gorge)
    drop_at=[("Blue Tongue", 265, -30, -7), ("Stride Edge", 2600, -440, 50)],
    gorges=[dict(name="The Giant's Stride", z=2640, gap=52, x0=-520, x1=-330, bx=-362, bw=7, depth=60, lift=8.0, jump=-430.0, need=28,
                 out=[(2710, -548), (2790, -592), (2900, -600), (3020, -575), (3150, -520)])],
    caves=[("The Blue Crevasse", "crevasse", 1620, 1920, 12, 10)], cave_drop={"The Blue Crevasse": 3.0}, leads=("The Blue Crevasse",),
    # the game's own things: the plane, the seracs of the icefall, the two towers of the Great Gate, on even ground
    marks=["plane 4750 -440 12 The Lost Plane", "icefall 2730 2880 40 200 The Icefall", "towers %.0f 260 44 34 The Great Gate" % GATE_Z],
    pads=[(4750, -440, 12, 45, 55, 24), (2805, 120, 0, 75, 75, 80)],
    gates=[(40, 0), (ZF - 14, 0)], gate_n="2", gate_ok=(2, 2),
    kicks=[(z, x, 2.0, 13, 3.4) for x, z in JUMPS] + [(2640, -430.0, 4.0, 15, 9.0)],
    secrets=[(1000, -640), (2350, 620), (3500, 300), (5250, -800)],
    features=[("Blue Tongue", 1000, -200, 150), ("The Cracks", 2000, 190, 90), ("The Icefall", 2720, 90, 130), ("Iron Door", 3420, 430, 60),
              ("The Great Gate", 3420, 260, 90), ("Moraine Alley", 1700, -640, 90), ("The Lost Plane", 4750, -440, 70), ("The Nunatak", 4700, 110, 150)],
    rocks=1.2, treeline=lambda H: float(H(0.0, ZF)) - 60,
    light=dict(sun=[11, 215], sunfar=[14, 220], mood="golden"),
    mean="0.22..0.30", mean_ok=(.22, .30), credits=CREDITS)
