# The Long Fall, stage 3 of 3, Sea Woods: forest, stream gullies, an empty hamlet, out on to the frozen sound. make_open.py.
import os, runpy
CREDITS = runpy.run_path(os.path.join(os.path.dirname(os.path.abspath(__file__)), "open_common.py"))["CREDITS"]
ZF = 6400
# two valleys that join below the hamlet, the gullies that feed them, and the paths the signatures follow
STREAMS = [[(500, -430), (1300, -520), (2000, -380), (2650, -450), (3200, -330), (3800, -260), (4700, -60), (5400, -20), (6000, 30)],
           [(500, 420), (1300, 510), (2000, 430), (2650, 330), (3200, 400), (3800, 250), (4700, 40), (5400, -20)],
           [(1500, -760), (2100, -650), (2550, -460)], [(2900, 760), (3300, 410)], [(3600, -730), (4200, -240)]]
PATHS = [dict(name="pipe", pts=[(z, x, 6) for z, x in [(2200, -400), (2450, -470), (2700, -420), (2950, -350), (3200, -300), (3450, -330)]])]
# z, x, yaw, width, depth, height
HOUSES = [(4520, 40, 12, 8, 6, 4.5), (4555, -45, -20, 6, 5, 3.8), (4600, 62, 5, 7, 6, 4.2), (4640, -20, 30, 11, 7, 5.5), (4690, 45, -8, 6, 5, 3.6),
          (4700, -62, 18, 7, 6, 4.0), (4750, 15, -28, 8, 6, 4.4), (4580, -90, 8, 6, 8, 4.0), (4660, 95, -15, 7, 7, 4.2)]
# the old mine: sheds and the winding house; then a ship fast in the sea ice
MINE = [(1500, 690, 0, 9, 14, 6.0), (1540, 640, 25, 6, 8, 4.0), (1620, 700, -10, 7, 10, 4.5)]
SHIP = [(6200, 90, 14, 11.0, 46.0, 6.0), (6214, 93, 14, 7.0, 12.0, 10.0)]
JUMPS = [(-420, 900), (430, 900), (-60, 1600), (500, 2100), (-700, 2500), (60, 2700), (380, 3550), (-150, 3950), (0, 4350), (-380, 4450),
         (40, 5150), (-200, 5500), (250, 5750)]
KEEP = [(x, z, 45) for x, z in JUMPS] + [(0, 4640, 170), (690, 1560, 110), (90, 6200, 90)] + [(-390, z, 80) for z in range(2250, 3500, 90)] \
    + [(x, z, 60) for x, z in [(640, 1200), (640, 1320), (620, 1440), (600, 1700), (590, 1800)]]


def shape(f, rng):
    f.benches(60.0, 300.0, seed=13)
    f.spur([(500, -430, 140, -8), (1300, -520, 250, -28), (2000, -380, 260, -32), (2650, -450, 220, -26), (3200, -330, 240, -28),
            (3800, -260, 230, -26), (4700, -60, 260, -20), (5900, 30, 200, -6)], ends=(300, 500))
    f.spur([(500, 420, 140, -8), (1300, 510, 250, -28), (2000, 430, 270, -32), (2650, 330, 220, -26), (3200, 400, 240, -28),
            (3800, 250, 230, -26), (4700, 40, 260, -18), (5400, -20, 150, -4)], ends=(300, 500))
    # the rib between them, broken half way, and the outer walls
    f.spur([(800, 0, 120, 15), (1600, -40, 230, 85), (2600, -60, 240, 95), (3400, 30, 230, 85), (4300, 0, 150, 0)], ends=(600, 450), wander=20,
           seed=61, saddles=[(2350, .5, 130), (3150, .35, 110)])
    f.spur([(400, -830, 150, 30), (2000, -850, 200, 80), (3600, -780, 220, 90), (5200, -700, 180, 40), (5800, -700, 120, 0)], ends=(500, 500), wander=20, seed=62)
    f.spur([(400, 830, 150, 30), (2200, 860, 200, 80), (3800, 720, 220, 90), (5200, 660, 180, 40), (5800, 660, 120, 0)], ends=(500, 500), wander=20, seed=63)
    for i, st in enumerate(STREAMS):
        f.ridge(st, -9 if i < 2 else -7, 34 if i < 2 else 24, ends=220 if i < 2 else 120, soft=True, wander=4 if i == 0 else 12, seed=8 + i)
    # the frozen waterfall in the east creek, and smaller rock steps
    f.cliffband(3000, 290, 470, 8, gaps=[(315, 4, 28), (430, 9, 34)], wave=10, seed=71)
    f.cliffband(2150, 80, 300, 5, gaps=[(130, 8, 30), (250, 5, 28)], wave=24, seed=41)
    f.cliffband(3600, -700, -450, 4, gaps=[(-580, 12, 28)], wave=20, seed=43)
    f.cliffband(1900, -260, -80, 5, gaps=[(-170, 7, 28)], wave=18, seed=45)
    for x, z in JUMPS:
        f.roll(x, z + 22, 38, 3.6)
    f.clutter(rng, 350, ZF - 650, dict(rib=2, rocks=2, lip=2, gut=2), keep=KEEP, step=(140.0, 160.0))
    f.play(rng, 260, ZF - 650, keep=KEEP, wide=800.0)


def density(x, z, noise):
    import numpy as np
    from bake_course import ss
    wood = ss(-.3, .2, noise(x / 75.0, z / 75.0) + .22)
    p = .85 * wood * ss(380, 1400, z + 220 * noise(x / 190.0, z / 190.0 + 40))
    p *= 1 - .9 * ss(.15, .45, noise(x / 130.0 + 3, z / 300.0 + 9))                 # glades
    for s in STREAMS:
        d = np.abs(x - np.interp(z, [q[0] for q in s], [q[1] for q in s]))
        p *= 1 - (1 - ss(20, 42, d))
    p *= ss(70, 160, np.hypot(x * .9, z - 4640))                                     # the hamlet's fields
    p *= 1 - ss(ZF - 420, ZF - 180, z + 90 * noise(x / 60.0, z / 60.0 + 3))            # the shore
    p *= ss(40, 100, np.hypot(x - 660, (z - 1560) * .6))                             # the mine yard
    return p


MAP = dict(
    id="longfall3", name="The Long Fall", place="Chugach, Alaska", level="Expert", stage="3 of 3|Sea Woods", hidden=1, join_in=True,
    where=dict(lat=61.05, lon=-146.6, heading=255), finish=ZF, side=850, seed=74, relief=.2, anchor=ZF + 150.0, lift=3.0,
    grades=[[0, -.22], [700, -.22], [900, -.33], [1300, -.33], [1550, -.15], [1900, -.16], [2150, -.34], [2600, -.33], [2900, -.15], [3150, -.16],
            [3450, -.31], [3750, -.30], [4000, -.15], [4300, -.27], [4650, -.15], [4950, -.27], [5450, -.26], [5900, -.15], [ZF, -.15],
            [ZF + 80, -.03], [ZF + 900, 0.0]],
    shape=shape, feather=5, detail=1.0, ribs=1.2,
    line=[(0, 0), (500, -150), (1300, -500), (2000, -390), (2700, -420), (3200, -320), (3800, -260), (4700, -40), (5400, -20), (ZF, 0)],
    paths=PATHS, canyons=[("pipe", 2300, 3300, 7.0, 15.0, 11.0)],
    extras=[("wreck", 6200, None, 90.0, 14)],
    gates=[(40, 0), (ZF - 14, 0)], gate_n="2", gate_ok=(2, 2),
    kicks=[(z, x, 1.9, 13, 3.4) for x, z in JUMPS],
    rails=[("log", 1900, -440, 1940, -432), ("log", 3900, -255, 3936, -240), ("fence", 4480, -15, 4525, -15), ("roof", 4610, 25, 4640, 25),
           ("pipe", 6150, 45, 6200, 58), ("rail", 1180, 640, 1240, 640), ("rail", 1250, 638, 1340, 625), ("rail", 1360, 622, 1420, 620),
           ("box", 1660, 600, 1720, 590), ("rail", 1760, 590, 1840, 585)],
    houses=HOUSES + MINE + SHIP,
    secrets=[(1750, 700), (3000, -760), (4780, -110), (6050, 620)],
    features=[("Black Spruce Drop", 2150, 190, 90), ("Otter Creek", 1300, -520, 80), ("The Stream Pipe", 2750, -410, 110), ("The Old Mine", 1500, 660, 110),
              ("Frozen Falls", 3000, 380, 90), ("The Empty Hamlet", 4640, 0, 130), ("Halfway Glades", 3400, 30, 110), ("The Icebound Ship", 6200, 90, 70),
              ("The Frozen Sound", 6330, -60, 100)],
    trees=dict(density=density, spacing=5.4, height=[6.0, 15.0]), rocks=.6,
    treeline=lambda H: float(H(0.0, 700.0)), river=lambda H: float(H(0.0, 7000.0)),
    light=dict(sun=[7, 228], sunfar=[10, 232], mood="dusk"),
    mean="0.19..0.24", mean_ok=(.19, .24), crowd=60, credits=CREDITS)
