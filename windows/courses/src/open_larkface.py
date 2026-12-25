# Larkspur Face: six pistes on one big face, shaped on a slope of the Vanoise. make_open.py.
import os, runpy
CREDITS = runpy.run_path(os.path.join(os.path.dirname(os.path.abspath(__file__)), "open_common.py"))["CREDITS"]
ZF = 6300
# Two great ribs make three countries: the West Bowl (Larch Road, Timber Run), the middle (Long Mile, Otter Gully) and
# the Back Valley (Anvil Face); Crow Ridge rides the western rib itself. Each run has its own thing:
# Larch Road a village, Long Mile five tabletops and a speed trap, Timber Run the logging camp and the road gap, Otter
# Gully the canyon, Crow Ridge the knife edge and the old cable station, Anvil Face the ice cave.
def R(name, grade, hw, pts, **kw):
    """pts = (z, x) or (z, x, half width)."""
    return dict(name=name, grade=grade, pts=[(q[0], q[1], q[2] if len(q) > 2 else hw + (3.0 if q[0] in (0, 5900, ZF) else 0)) for q in pts], **kw)


ROUTES = [
    R("Long Mile", "medium", 22, [(0, 0, 16), (500, 40), (1100, -15), (1700, -40), (2100, -5, 26), (2900, 0, 28), (3400, -30), (3950, 0, 24),
                                  (4900, 5, 26), (5500, 25), (5900, 0, 16), (ZF, 0, 16)],
      rollers=[(850, 1900, .9, 55.0), (3150, 3900, .8, 48.0)]),
    R("Larch Road", "easy", 11, [(0, 0), (130, -130), (330, -520), (385, -565), (440, -540), (650, -410), (870, -745), (925, -780), (980, -752),
                                 (1180, -560), (1420, -775), (1475, -810), (1530, -780), (1800, -590), (2100, -560), (2500, -740), (2850, -590),
                                 (3200, -650), (3600, -470), (3950, -300), (4180, -262, 7), (4300, -246, 7), (4420, -272, 7), (4490, -262, 7), (4520, -260, 20), (4580, -260, 20),
                                 (4610, -258, 7), (4700, -242, 7), (4790, -266, 7), (4860, -262, 9), (5350, -180), (5700, -55), (5900, -6), (ZF, 0)]),
    R("Timber Run", "medium", 6, [(0, 0, 10), (300, -200), (650, -420), (1000, -560), (1250, -630), (1400, -590), (1550, -650), (1700, -600),
                                  (1900, -650), (2100, -570), (2300, -650), (2450, -610), (2600, -680), (2750, -620), (3000, -660, 16),
                                  (3200, -600), (3500, -730), (3800, -640), (4100, -600), (4300, -620, 9), (4600, -650), (5100, -470),
                                  (5450, -260), (5700, -85), (5900, -10), (ZF, 0)]),
    R("Otter Gully", "hard", 8, [(0, 0, 10), (400, 130), (800, 220), (1200, 205), (1600, 170), (1900, 175), (2100, 205), (2300, 160), (2500, 130),
                                 (2700, 175), (2900, 210), (3100, 175), (3400, 165), (3900, 190), (4400, 225), (4700, 250), (5200, 180),
                                 (5550, 105), (5900, 8), (ZF, 0)],
      banks=[(300, 1500, 6.0), (3350, 4500, 7.0)]),
    R("Anvil Face", "expert", 12, [(0, 0), (260, 320), (650, 620), (1100, 730), (1600, 690), (2300, 740), (2900, 690), (3150, 700, 9), (3200, 700, 9), (3450, 705, 9),
                                   (3800, 690), (4200, 540), (4700, 256), (5050, 370), (5450, 255), (5900, 12), (ZF, 0)],
      moguls=[(1700, 2300, .28), (3900, 4350, .25)]),
    R("Crow Ridge", "hard", 6, [(0, 0, 10), (350, -130), (700, -255), (1100, -340), (1600, -333), (2000, -320), (2500, -330), (2900, -340),
                                (3400, -332), (3750, -230), (4100, -90), (4400, 100), (5000, 115), (5450, 55), (5900, -4), (ZF, 0)],
      lift=[(900, 3800, 11.0)]),
    # short ways across from one run to the next, so a mind can be changed half way down
    R("Miller's Cut", "medium", 7, [(1120, -18), (1260, 80), (1420, 190)]),
    R("Kite Link", "hard", 7, [(1960, -320), (2180, -200), (2420, -20)], lift=[(1660, 2360, 11.0)]),
    R("Ewe Gap", "expert", 7, [(2420, 738), (2720, 500), (3050, 330), (3320, 250), (3480, 186)]),
    R("Chapel Lane", "easy", 6, [(3850, -632), (4000, -500), (4120, -340), (4230, -260)]),
    # the way round the leap, for those who would rather not
    R("Packhorse Way", "easy", 8, [(4680, 3), (4790, -34), (4875, -40), (4960, -40), (5090, -10), (5180, 8)]),
]


def shape(f, rng):
    f.benches(70.0, 300.0, seed=19, ease=500.0)
    # the two dividing ribs, each with a saddle to slip through
    f.spur([(500, -300, 170, 55), (1100, -340, 220, 100), (2000, -320, 230, 105), (2900, -340, 220, 95), (3500, -332, 200, 75), (4100, -410, 150, 0)],
           ends=(800, 350), wander=0, seed=2, saddles=[(2190, .8, 170)])
    f.spur([(700, 450, 150, 50), (1500, 470, 210, 90), (2500, 480, 220, 100), (3500, 480, 210, 90), (4050, 470, 180, 65), (4600, 520, 150, 0)],
           ends=(800, 350), wander=22, seed=4, saddles=[(2760, .8, 200)])
    # lower down: ribs that keep the runs apart
    f.spur([(4300, -440, 90, 30), (5000, -360, 130, 55), (5600, -330, 90, 20)], ends=(450, 300), wander=16, seed=6)
    f.spur([(4500, 520, 120, 40), (5100, 520, 160, 60), (5800, 420, 100, 20)], ends=(450, 300), wander=16, seed=8)
    f.spur([(1900, 340, 60, 14), (2600, 370, 70, 22), (3300, 330, 60, 12)], p=1.3, soft=False, ends=(300, 250), wander=10, seed=9)
    # bowls and side gullies
    f.spur([(700, -620, 120, -12), (1500, -640, 260, -30), (2400, -600, 230, -26), (3300, -560, 120, -8)], ends=(400, 500))
    f.spur([(300, 560, 130, -10), (1100, 640, 220, -28), (2000, 660, 190, -18), (2800, 640, 110, -6)], ends=(400, 500))
    f.spur([(2600, -820, 30, -6), (3100, -640, 55, -12), (3700, -520, 40, -7)], ends=(250, 250), wander=18, seed=12)
    f.spur([(3300, 820, 30, -6), (4000, 620, 70, -16), (4600, 340, 40, -8)], ends=(250, 250), wander=18, seed=13)
    f.spur([(4600, -700, 40, -8), (5200, -560, 90, -18), (5800, -200, 40, -6)], ends=(300, 250), wander=20, seed=14)
    f.spur([(1000, 40, 50, -7), (1500, 20, 100, -15), (2100, -90, 40, -6)], ends=(250, 250), wander=14, seed=15)
    # Anvil: ledges; elsewhere natural lips; cornices along the knife edge
    for x, z, w in [(725, 900, 60), (715, 1400, 70), (730, 2500, 65), (700, 2900, 55), (640, 3900, 60), (-800, 3900, 55), (-760, 2200, 50),
                    (360, 5500, 50), (130, 3650, 40), (-330, 1450, 22), (-325, 2350, 22), (-340, 3100, 22)]:
        f.roll(x, z, w, 3.0)
    f.cliffband(2700, -920, -800, 7, gaps=[(-850, 7, 30)], wave=18, seed=11)
    f.cliffband(4380, 600, 830, 6, gaps=[(690, 5, 28), (790, 11, 34)], wave=14, seed=23)
    f.cliffband(1250, 790, 860, 4, gaps=[(825, 8, 26)], wave=8, seed=25)


def street(z):
    import numpy as np
    r = next(q for q in ROUTES if q["name"] == "Larch Road")["pts"]
    from scipy.interpolate import PchipInterpolator
    return float(PchipInterpolator([q[0] for q in r], [q[1] for q in r])(z))


def village():
    """Houses close on both sides of a winding street on Larch Road, with a square half way down it."""
    out = []
    for i, z in enumerate((4205, 4228, 4252, 4276, 4300, 4324, 4348, 4373, 4398, 4423, 4448, 4473, 4630, 4655, 4680, 4705, 4730, 4755)):
        for side in (-1, 1):
            if (i * 2 + side) % 11 == 0:
                continue
            zz = z + side * 4
            turn = float(__import__("math").degrees(__import__("math").atan((street(zz + 8) - street(zz - 8)) / 16)))
            w = 6.0 + i % 2
            out.append((float(zz), street(zz) + side * (11.6 + (i + side) % 3 * .6), round(turn + ((i * 37 + side) % 9) - 4), w,
                        8.0 + (i + side) % 4, 3.6 + .5 * ((i * 3 + side) % 4)))
    return out + [(4550.0, street(4550) - 29, 90.0, 9.0, 16.0, 6.5), (4548.0, street(4548) + 27, -90.0, 8.0, 12.0, 5.0)]   # inn and hall


# (the three left out of the houses stood where a rider comes down off the roof before)
def village_rails():
    """Garden fences along the street, and a way up on to five of the roofs."""
    out = [("fence", "Larch Road", z, z + 20, side * 7.6) for z, side in ((4208, 1), (4256, -1), (4304, 1), (4352, -1), (4400, 1), (4448, -1),
                                                                            (4634, 1), (4682, -1), (4730, 1))]
    for h in village()[5:-2:7]:
        z, x, w, d, high = h[0], h[1], h[3], h[4], h[5]
        ridge = round(high + w * .24 + .25, 2)
        out += [("log", z - d / 2 - 28, x, z - d / 2, x, .32, ridge), ("roof", z - d / 2, x, z + d / 2, x, ridge, ridge)]
    return out + [("box", "Larch Road", 4535, 4566, -9.0), ("rail", "Larch Road", 4540, 4571, 9.0)]


def logs():
    """Fallen timber along the slalom, and the sawn stacks at the camp with a rail along the top of each."""
    out = [("log", "Timber Run", z, z + 22, side) for z, side in ((1330, 2.5), (1830, -2.5), (2380, 2.5), (3580, -2.0), (4720, 2.5))]
    return out + [("log", "Timber Run", z, z + 26, side) for z, side in ((2960, -9.0), (3040, 9.0))]


def density(x, z, noise):
    import numpy as np
    from bake_course import ss
    wood = ss(-.3, .2, noise(x / 85.0, z / 85.0) + .1)
    p = .42 * wood * ss(1500, 2500, z + 260 * noise(x / 210.0, z / 210.0 + 40))
    r = ROUTES[2]["pts"]                                             #                                              # the Timber Run is cut through thick wood
    d = np.abs(x - np.interp(z, [q[0] for q in r], [q[1] for q in r]))
    p = np.maximum(p, .75 * (1 - ss(45, 95, d)) * ss(500, 900, z) * (1 - ss(5300, 5600, z)) * ss(-.7, -.2, noise(x / 40.0 + 7, z / 40.0)))
    p *= 1 - .85 * ss(.15, .5, noise(x / 150.0 + 3, z / 330.0 + 9))      # glades
    p *= ss(30, 60, np.abs(x + 258) + 1000 * ((z < 4180) | (z > 4780)))  # the village
    p *= ss(26, 46, np.hypot(x + 660, (z - 3000) * .6))                  # the logging camp
    return p * (1 - ss(ZF - 60, ZF + 40, z) * (1 - ss(60, 110, np.abs(x))))


MAP = dict(
    id="larkface", name="Larkspur Face", place="Vanoise, French Alps", level="Medium",
    where=dict(lat=45.385, lon=6.645, heading=0), finish=ZF, side=850, seed=41, relief=.22,
    grades=[[0, -.14], [60, -.22], [220, -.45], [900, -.37], [1500, -.30], [2000, -.45], [2700, -.36], [3400, -.30], [4100, -.44], [4800, -.36],
            [5600, -.31], [6150, -.24], [ZF, -.14], [ZF + 70, -.06], [ZF + 900, -.05]],
    shape=shape, detail=1.0, ribs=1.6, routes=ROUTES, main="Long Mile",
    # only where every run passes: the top, Home and the finish
    gates=[(40, 0), (5900, 0), (ZF - 14, 0)], gate_n="3..4", gate_ok=(3, 4),
    kicks=[("Long Mile", z, 2.6, 15, 7.0) for z in (2150, 2320, 2490, 2660, 2830)]        # the five tabletops
    + [(4876, 4.0, 4.0, 14, 7.0), ("Long Mile", 420, 1.6, 12, 3.4), ("Long Mile", 5250, 1.6, 12, 3.4), ("Timber Run", 820, 1.5, 12, 3.0), ("Timber Run", 2990, 2.0, 13, 3.0),
       ("Timber Run", 4285, 2.4, 14, 4.0), ("Timber Run", 4900, 1.8, 12, 3.0), ("Otter Gully", 520, 1.5, 12, 3.0), ("Otter Gully", 4560, 1.7, 12, 3.0),
       ("Anvil Face", 780, 1.8, 13, 3.2), ("Anvil Face", 2620, 2.3, 14, 3.0), ("Anvil Face", 4850, 2.0, 13, 3.0), ("Crow Ridge", 1440, 1.6, 12, 3.0),
       ("Crow Ridge", 2340, 2.1, 13, 3.0), ("Crow Ridge", 3090, 1.9, 13, 3.0), ("Crow Ridge", 5150, 1.7, 12, 3.0), (1900, -740, 2.0, 13, 3.0),
       (1700, 830, 1.8, 12, 3.0), (5150, -20, 1.6, 12, 3.0)],
    rails=logs() + village_rails()
    + [("rail", "Long Mile", 700, 740, -8.0), ("box", "Long Mile", 3400, 3435, 10.0), ("rail", "Long Mile", 5980, 6028, 0.0),
       ("pipe", "Crow Ridge", 2760, 2806, 2.5), ("pipe", "Crow Ridge", 2815, 2861, -2.5)],
    houses=[h for h in village() if round(h[0]) not in (4280, 4477, 4701)] + [(3000.0, -672.0, 0, 5, 10, 1.6), (3040.0, -640.0, 8, 5, 10, 1.8), (2985.0, -636.0, -12, 7, 9, 4.0),       # the logging camp
                        (2740.0, -352.0, 0, 6, 8, 5.5)],                                                                        # the cable station
    gorges=[dict(name="Magpie Leap", z=4876, gap=36, x0=-50, x1=45, bx=-40, bw=6, depth=30, lift=4.0, jump=4.0, need=24,
                 out=[(4918, -62), (4975, -78), (5060, -76), (5140, -48), (5210, -6)])],
    canyons=[("Otter Gully", 1600, 3200, 8.0, 17.0, 12.0)],
    caves=[("The Ice Cave", "Anvil Face", 3230, 3400, 14, 9)],
    roads=[("Timber Run", 4300)],
    extras=[("speedtrap", 4750, "Long Mile", 0.0), ("crowd_at", 4550, "Larch Road", 0.0, 60)],
    secrets=[(560, -760), (1300, 800), (2150, -255), (2750, 450), (3300, -790), (3700, 800), (4500, -800), (4900, 620), (5650, 330)],
    features=[("Larch Village", 4480, -260, 140), ("The Speed Trap", 4750, 5, 60), ("The Five Tables", 2480, -3, 120),
              ("The Logging Camp", 3000, -660, 80), ("The Road Gap", 4300, -620, 50), ("The Knife Edge", 1900, -325, 90),
              ("Old Cable Station", 2770, -340, 70), ("The Anvil", 2000, 715, 100), ("Whisper Glades", 3300, -760, 90), ("Old Ewe Cliff", 2700, -860, 70), 
               ("Cold Kitchen", 1700, -470, 90), ("The Larch Elbows", 1200, -680, 150), ("Sunset Chimney", 4380, 700, 80),
              ("Ewe's Saddle", 2150, -325, 80), ("Kite Gap", 2750, 480, 80)],
    trees=dict(density=density, spacing=5.6, height=[6.0, 14.0]), rocks=.8,
    treeline=lambda H: float(H(0.0, 2000.0)),
    light=dict(sun=[24, 140], sunfar=[26, 140], mood="day"),
    mean="0.32..0.42", mean_ok=(.32, .42), credits=CREDITS)
