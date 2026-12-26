# The Long Fall, stage 1 of 3, The Crown: a Chugach summit ridge, spines, couloirs and bowls. make_open.py.
import os, runpy
import numpy as np
CREDITS = runpy.run_path(os.path.join(os.path.dirname(os.path.abspath(__file__)), "open_common.py"))["CREDITS"]
ZF = 6600
DROPS = [("Eagle Step", 34, -690, 8), ("The Pulpit", 30, -410, 4), ("Crown Point", 26, 0, 0), ("Cold Saddle", 32, 250, -3), ("The Horn", 30, 480, -5),
         ("Raven Gate", 36, 710, -8)]


# paths the signatures follow: z, x, half width
PATHS = [dict(name="chute", pts=[(1600, -600, 6), (1900, -640, 6), (2200, -575, 6), (2500, -630, 6), (2800, -590, 6)]),
         dict(name="arch", pts=[(4340, 70, 6), (4520, 70, 6), (4640, 70, 6)])]
LINE = [(0, 0), (300, 40), (900, 90), (1500, 20), (1900, -80), (2300, 90), (2700, -60), (3100, 100), (3500, 0), (4000, 90), (4350, 70),
        (4520, 70), (4700, 70), (5000, 80), (5800, 40), (ZF, 0)]
JUMPS = [(-20, 620), (40, 1180), (-100, 1520), (30, 2120), (620, 1500), (-650, 1350), (110, 3020), (-20, 3700), (700, 3350), (-700, 3300),
         (60, 4180), (90, 4920), (-40, 5500), (650, 4650)]
KEEP = [(x, z, 45) for x, z in JUMPS] + [(-600, z, 70) for z in range(1650, 2850, 80)] + [(70, z, 55) for z in range(4330, 4800, 60)]


def shape(f, rng):
    f.benches(80.0, 280.0, seed=5)
    # the ridge itself: teeth between the places to stand
    for x, h, w in [(-850, 26, 90), (-560, 22, 55), (-240, 30, 60), (130, 18, 40), (370, 24, 45), (600, 28, 50), (860, 34, 100)]:
        f.knob(x, -6, w, 70, h)
    # two great ribs make three valleys, each with a saddle across
    f.spur([(900, -330, 120, 20), (1700, -300, 220, 95), (2700, -340, 240, 115), (3600, -290, 230, 105), (4500, -330, 200, 80), (5400, -380, 160, 0)],
           ends=(750, 450), wander=24, seed=21, saddles=[(2450, .55, 140), (4000, .4, 120)])
    f.spur([(1100, 360, 120, 20), (2000, 400, 210, 90), (3000, 350, 240, 110), (4100, 420, 220, 100), (5000, 380, 190, 70), (5900, 430, 150, 0)],
           ends=(750, 450), wander=24, seed=22, saddles=[(3150, .55, 140), (4700, .4, 130)])
    # spine field under the crest, fanning out from the teeth
    for x0, z0, x1, z1, h in [(-545, 60, -640, 1150, 16), (-535, 250, -470, 760, 11), (-250, 60, -330, 1150, 18), (-225, 200, -150, 850, 12),
                              (-190, 420, -215, 1100, 9), (350, 60, 270, 1180, 16), (385, 220, 400, 720, 10), (395, 60, 520, 1300, 17),
                              (590, 90, 690, 950, 13), (575, 380, 600, 1250, 9), (-850, 80, -760, 900, 12), (-700, 300, -800, 1400, 14),
                              (100, 450, 190, 1300, 11), (-90, 700, -10, 1500, 10), (760, 200, 830, 1250, 12)]:
        f.ridge([(z0, x0), ((z0 + z1) / 2, (x0 + x1) / 2 + 18), (z1, x1)], h, 34, ends=170, p=1.3, wander=11, seed=int(abs(x0) + z1) % 71)
    for x, z0, z1 in [(-60, 160, 900), (650, 120, 800)]:
        for side in (-1, 1):
            f.ridge([(z0, x + side * 34), (z1, x + 40 + side * 40)], 15, 30, ends=150, p=1.2, wander=4, seed=5)
    # the Cauldron, and the hanging bowl above its cliff lip in the east valley
    f.spur([(150, 140, 90, 0), (500, 150, 190, -28), (900, 120, 230, -30), (1400, 60, 90, -6)], ends=(200, 300))
    f.spur([(1200, 700, 100, -6), (1650, 690, 230, -34), (2050, 680, 250, -30), (2250, 700, 200, -8)], ends=(200, 120))
    f.cliffband(2230, 560, 840, 8, gaps=[(610, 5, 30), (700, 13, 36), (800, 8, 32)], wave=26, seed=31)
    # the Gutter Snake winding down the middle, and the gullies that feed it
    f.spur([(1500, 80, 40, -6), (1900, -80, 55, -14), (2300, 100, 50, -13), (2700, -70, 70, -16), (3100, 110, 45, -12), (3500, 0, 60, -10),
            (3900, 60, 30, -4)], p=1.3, soft=False, ends=(200, 250), wander=10, seed=23)
    for rows in [[(1700, -200, 22, -6), (2100, -30, 30, -8), (2380, 90, 20, -4)], [(2500, 220, 22, -6), (2900, 60, 34, -9), (3180, 100, 20, -4)],
                 [(4700, -150, 30, -6), (5200, 40, 60, -13), (5700, 140, 40, -5)], [(4300, 720, 30, -5), (5100, 640, 90, -18), (5900, 420, 50, -4)],
                 [(3900, -700, 30, -5), (4700, -600, 80, -16), (5600, -380, 40, -5)], [(5300, -720, 30, -5), (5900, -480, 60, -11), (6200, -250, 30, -3)]]:
        f.spur(rows, p=1.3, soft=False, ends=(180, 200), wander=16, seed=int(rows[0][0]) % 97)
    # cliffs with a small, a medium and a brave way through
    f.cliffband(3450, -260, 260, 7, gaps=[(-170, 5, 30), (10, 18, 46), (180, 8, 34)], wave=34, seed=17)
    f.cliffband(2900, 635, 860, 5, gaps=[(660, 12, 34), (780, 6, 30)], wave=24, seed=33)
    f.cliffband(4150, -880, -560, 6, gaps=[(-790, 7, 30), (-660, 14, 40)], wave=28, seed=35)
    f.cliffband(5250, -140, 200, 4, gaps=[(-60, 10, 26), (110, 6, 26)], wave=16, seed=36)
    for x, z in JUMPS:
        f.roll(x, z + 22, 38, 3.4)
    f.clutter(rng, 300, ZF - 380, dict(rib=6, rocks=4, lip=2, gut=2), keep=KEEP, step=(105.0, 115.0), rocky=True)
    f.play(rng, 260, ZF - 330, keep=KEEP)
    # rock spines beside the natural line, left then right then both, so there is always a wall at hand
    lz, lx = np.array(LINE, float).T
    for i, z in enumerate(range(330, ZF - 500, 190)):
        for side in ((-1,), (1,), (-1, 1))[i % 3]:
            off = 30 + 8 * (i % 2)
            x0, x1 = (float(np.interp(v, lz, lx)) + side * off for v in (z, z + 110))
            if any(np.hypot(x0 - a, z + 55 - b) < r + 30 for a, b, r in KEEP):
                continue
            was = f.add.copy()
            f.ridge([(z, x0 + side * 9), (z + 55, (x0 + x1) / 2), (z + 110, x1 + side * 7)], 7.5, 17, ends=45, p=1.25, wander=3, seed=i % 61 + 3)
            f.bare |= f.add - was > .5                      # bare rock: the easing leaves it standing
            for zz in np.arange(z + 18, z + 100, 11):
                f.stones.append((float(np.interp(zz, [z, z + 110], [x0, x1])) + rng.uniform(-2, 2), float(zz), float(rng.uniform(1.3, 3.2))))


MAP = dict(
    id="longfall", name="The Long Fall", place="Chugach, Alaska", level="Expert", stage="1 of 3|The Crown", next="longfall2", join_out=True,
    # medals of the whole descent: `Downhill.exe --test --course longfall` prints them; measure again after any change to a stage
    whole=(3.415, 3.265, 1.362, 1.645),
    where=dict(lat=61.25, lon=-146.05, heading=240), finish=ZF, side=900, seed=52, relief=.22, crest=-.35,
    grades=[[0, -.14], [70, -.34], [220, -.55], [700, -.52], [900, -.20], [1200, -.22], [1450, -.48], [1800, -.45], [2100, -.17], [2400, -.18],
            [2650, -.50], [2950, -.48], [3200, -.18], [3550, -.20], [3750, -.46], [4100, -.17], [4600, -.18], [4850, -.42], [5200, -.40],
            [5500, -.17], [5900, -.22], [ZF + 900, -.22]],
    shape=shape, feather=5, detail=1.1, ribs=2.2,
    line=LINE, paths=PATHS,
    canyons=[("chute", 1700, 2700, 5.0, 13.0, 10.0)],
    caves=[("The Snow Arch", "arch", 4500, 4545, 14, 9)], arches=("The Snow Arch",),
    gates=[(40, 0), (ZF - 14, 0)], gate_n="2", gate_ok=(2, 2),
    drop_at=[DROPS[2]] + DROPS[:2] + DROPS[3:],
    kicks=[(z, x, 1.9, 13, 3.4) for x, z in JUMPS],
    secrets=[(520, -820), (1150, 820), (3520, -560), (4700, -690), (2420, 600)],
    features=[("The Organ Pipes", 520, -190, 110), ("Widow's Slot", 420, -40, 60), ("The Cauldron", 750, 130, 120), ("The Crystal Chute", 2000, -630, 90),
              ("The Hanging Bowl", 1800, 690, 150), ("Gutter Snake", 2300, 100, 80), ("The Long Wall", 3450, 0, 110), ("The Spine Field", 900, 450, 130)],
    rocks=1.6, treeline=lambda H: float(H(0.0, ZF)) - 300,
    light=dict(sun=[14, 205], sunfar=[17, 210], mood="golden"),
    mean="0.22..0.32", mean_ok=(.22, .32), credits=CREDITS)
