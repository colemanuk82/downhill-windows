# The Long Fall, stage 3 of 3, Sea Woods: forest, stream gullies, an empty hamlet, out on to the frozen sound. make_open.py.
import os, runpy
import numpy as np
CREDITS = runpy.run_path(os.path.join(os.path.dirname(os.path.abspath(__file__)), "open_common.py"))["CREDITS"]
ZF = 6400
# two valleys that join below the hamlet, the gullies that feed them, and the paths the signatures follow
STREAMS = [[(500, -430), (1300, -520), (2000, -380), (2650, -450), (3200, -330), (3800, -260), (4700, -60), (5400, -20), (6000, 30)],
           [(500, 420), (1300, 510), (2000, 430), (2650, 330), (3200, 400), (3800, 250), (4700, 40), (5400, -20)],
           [(1500, -760), (2100, -650), (2550, -460)], [(2900, 760), (3300, 410)], [(3600, -730), (4200, -240)]]
PATHS = [dict(name="pipe", pts=[(z, x, 6) for z, x in [(2200, -400), (2450, -470), (2700, -420), (2950, -350), (3200, -300), (3450, -330)]])]
# the hamlet: a lane with houses close on both sides, ridden through. z, x, yaw, width, depth, height
def lane(z):
    return float(np.interp(z, [4500, 4640, 4780], [-70.0, -48.0, -34.0]))


HOUSES = [(float(z), round(lane(z) + side * (12.0 + (i % 3) * .5), 1), 9 + (i * 37 + side) % 7 - 3, 6 + i % 2, 7 + (i + side) % 3, 3.6 + .5 * ((i * 3 + side) % 4))
          for i, z0 in enumerate((4530, 4563, 4596, 4629, 4662, 4695, 4728)) for side in (-1, 1) for z in (z0 + side * 5,)]
FENCES = [("fence", z, lane(z) + side * 7.4, z + 16, lane(z + 16) + side * 7.4) for z, side in
          ((4540, 1), (4574, -1), (4608, 1), (4642, -1), (4676, 1), (4710, -1))]
# the harbour at the finish: boat sheds and huts on the shore either side, and a jetty running out beside the line
HARBOUR = [(6318, -46, 6, 7, 9, 3.8), (6346, -58, -8, 6, 8, 3.4), (6376, -44, 3, 8, 12, 4.4), (6330, 42, -5, 6, 7, 3.6), (6362, 52, 10, 9, 11, 4.6),
           (6392, 40, -4, 5, 6, 3.0)]
JETTY = [("box", 6322, -26, 6362, -26), ("box", 6364, -26, 6398, -28), ("fence", 6326, -34, 6356, -34), ("pipe", 6340, 26, 6384, 26)]
JUMPS = [(-420, 900), (430, 900), (-60, 1600), (500, 2100), (-700, 2500), (60, 2700), (380, 3550), (-150, 3950), (0, 4350), (-380, 4450),
         (40, 5150), (-200, 5500), (250, 5750)]
KEEP = [(x, z, 45) for x, z in JUMPS] + [(-50, 4640, 170), (660, 1560, 90), (90, 6200, 90), (380, 3000, 90), (0, 6350, 90)] + [(-390, z, 80) for z in range(2250, 3500, 90)] \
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
    # the frozen waterfall: a straight wall across the creek for the game to hang its ice on, and a smaller drop beside it
    f.cliffband(3000, 345, 415, 16, wave=0, seed=71, carry=170, edge=(24, 16))
    f.cliffband(3000, 432, 476, 5, wave=2, seed=72, carry=90, edge=(12, 8))
    f.cliffband(2150, 80, 300, 5, gaps=[(130, 8, 30), (250, 5, 28)], wave=24, seed=41)
    f.cliffband(3600, -700, -450, 4, gaps=[(-580, 12, 28)], wave=20, seed=43)
    f.cliffband(1900, -260, -80, 5, gaps=[(-170, 7, 28)], wave=18, seed=45)
    # the sound: ripples the wind has left, and pressure ridges where the ice has buckled, to jump
    for z in range(5880, 6300, 34):
        for x in (-230, -150, -70, 20, 170, 250):
            f.knob(x + rng.uniform(-25, 25), z + rng.uniform(-8, 8), rng.uniform(22, 34), 3.2, rng.uniform(.4, .8))
    for x, z in [(-190, 5940), (-60, 6010), (30, 6075), (-130, 6120), (10, 6185), (-55, 6255), (190, 6030), (200, 6170), (-210, 6260)]:
        f.knob(x, z, 13, 5.0, rng.uniform(1.8, 2.5))
    for x, z in JUMPS:
        f.roll(x, z + 22, 38, 3.6)
    f.clutter(rng, 350, ZF - 650, dict(rib=2, rocks=2, lip=2, gut=2), keep=KEEP, step=(140.0, 160.0))
    f.play(rng, 260, ZF - 650, keep=KEEP, wide=800.0)


def density(x, z, noise):
    from bake_course import ss
    wood = ss(-.3, .2, noise(x / 75.0, z / 75.0) + .22)
    p = .85 * wood * ss(380, 1400, z + 220 * noise(x / 190.0, z / 190.0 + 40))
    p *= 1 - .9 * ss(.15, .45, noise(x / 130.0 + 3, z / 300.0 + 9))                 # glades
    for s in STREAMS:
        d = np.abs(x - np.interp(z, [q[0] for q in s], [q[1] for q in s]))
        p *= 1 - (1 - ss(20, 42, d))
    p *= 1 - (1 - ss(24, 60, np.abs(x - np.interp(z, [4500, 4640, 4780], [-70, -48, -34])))) * ss(4440, 4500, z) * (1 - ss(4780, 4850, z))                                     # the hamlet's fields
    p *= 1 - ss(ZF - 420, ZF - 180, z + 90 * noise(x / 60.0, z / 60.0 + 3))            # the shore
    p *= ss(30, 80, np.hypot(x - 660, (z - 1570) * .6))                             # the mine yard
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
    # the game's own things: the ship in the ice, the mine and the frozen waterfall, on even ground
    marks=["ship 6200 90 14 The Icebound Ship", "mine 1560 660 0 The Old Mine", "frozenfall 3000 380 40 16 Frozen Falls"],
    pads=[(6200, 90, 14, 70, 75, 20), (1560, 660, 0, 26, 40, 22), (4640, -50, 8, 150, 150, 24), (6355, 0, 0, 50, 45, 66)],
    gates=[(40, 0), (ZF - 14, 0)], gate_n="2", gate_ok=(2, 2),
    kicks=[(z, x, 1.9, 13, 3.4) for x, z in JUMPS],
    rails=[("log", 1900, -440, 1940, -432), ("log", 3900, -255, 3936, -240),
           ("rail", 1180, 640, 1240, 640), ("rail", 1250, 638, 1340, 625), ("rail", 1360, 622, 1420, 620),
           ("box", 1660, 600, 1720, 590), ("rail", 1760, 590, 1840, 585)] + FENCES + JETTY,
    houses=HOUSES + HARBOUR,
    secrets=[(1750, 700), (3000, -760), (4780, -110), (6050, 620)],
    features=[("Black Spruce Drop", 2150, 190, 90), ("Otter Creek", 1300, -520, 80), ("The Stream Pipe", 2750, -410, 110), ("The Old Mine", 1560, 660, 110),
              ("Frozen Falls", 3000, 380, 90), ("The Empty Hamlet", 4640, 0, 130), ("Halfway Glades", 3400, 30, 110), ("The Icebound Ship", 6200, 90, 70),
              ("The Frozen Sound", 6060, -90, 130), ("Sea Woods Harbour", 6355, 0, 60)],
    trees=dict(density=density, spacing=5.4, height=[6.0, 15.0]), rocks=.6,
    treeline=lambda H: float(H(0.0, 700.0)), river=lambda H: float(H(0.0, 7000.0)),
    light=dict(sun=[7, 228], sunfar=[10, 232], mood="dusk"),
    mean="0.19..0.24", mean_ok=(.19, .24), crowd=60, credits=CREDITS)
