#!/usr/bin/env python3
"""The arcade announcer: every line, and how it is made. Run again to remake or replace them.

    pip install kokoro-onnx soundfile numpy scipy pyworld
    python3 windows/tools/announcer.py --models DIR          # DIR holds kokoro-v1.0.onnx and voices-v1.0.bin
    python3 windows/tools/announcer.py --models DIR --asr DIR --only fall

The voice is Kokoro-82M (Apache 2.0), models from github.com/thewh1teagle/kokoro-onnx, release model-files-v1.0:
a blend of three of its American voices. It is our own voice for the kind of booming announcer a 1990s cabinet had;
it imitates no performer and no other game. Kokoro will not shout, so each line is said several ways and the WORLD
vocoder turns it into a shout: deep, the tune swung wide, the key vowel drawn out, a long glide down, a rasp on the
peaks and an octave under it. Then a worn, overdriven speaker in a wooden box: clipping, crackle, a torn-cone buzz, hum
and hiss. The most animated telling is kept; with --asr (a sherpa-onnx Whisper folder) it must also be understood.

There is a second announcer, a woman, made the same way with --who her (her files go in voice/her, and she says
every line he does). Her blend is of three of the American women, pitched and shaped as a woman's shout.

A file is GROUP_N.ogg. The game picks among the takes of a group, so adding takes needs no code.
"""
import argparse, difflib, os, re, sys, zlib
import numpy as np
import scipy.signal as sig
import soundfile as sf
import pyworld as pw

BLEND = {"am_michael": .6, "am_santa": .25, "am_fenrir": .15}
# where the shout puts the formants: (as spoken, as heard), in Hz. The mouth opens, so the first goes up a little; the
# rest sit a tenth low, a big man with a big chest
FORMANTS = ((0, 0), (150, 145), (300, 315), (600, 645), (900, 935), (1500, 1390), (2500, 2260), (4000, 3600), (12000, 12000))
PITCH = 120     # Hz, the middle of every line; the stressed syllable goes well above and the end well below
OCTAVE = (.28, .45)  # how much of an octave under: ordinary lines, the big ones
LIMITS = (72, 300)   # Hz, no lower and no higher
# her: the same, a woman's throat and chest
HER = {"BLEND": {"af_bella": .5, "af_sarah": .3, "af_heart": .2},
       "FORMANTS": ((0, 0), (300, 310), (600, 625), (900, 935), (1500, 1480), (2500, 2440), (4000, 3900), (12000, 12000)),
       "PITCH": 225, "OCTAVE": (.07, .12), "LIMITS": (135, 540),
       # what she has to be asked for to be understood, where his spelling will not do
       "SAY": {"mountain_bruson_1": "Broo-zon!", "mountain_grindelwald_1": "Grinndel-vald!", "mountain_ladole_1": "La Dole!",
               "mountain_zermatt_1": "Zurr-matt!", "mountain_amberwood_1": "Amber, Wood!", "mountain_cedarchute_1": "Cedar, Shoot!",
               "mountain_schistribs_1": "Shist, Ribs!", "mountain_chamoisstair_1": "Shammy Stair!", "dropin_4": "Send it!",
               "combo_1": "Kom-bo!", "pass_4": "What, a move!", "goal_1": "Gohl!", "career_1": "Kuh-reer!", "rival_2_1": "Bass-tee-on!",
               "rival_3_1": "Dacks!", "rival_6_1": "Tah-ma!"}}
SAY = {}              # nothing for him
RATE = 48000
LUFS = -7.8     # about 8 dB over the game's music at its default volume
CEILING = .84   # and nothing over -1 dBFS once decoded from Vorbis
BIG = ("title", "huge", "unbelievable", "amazing", "gold", "winner", "fall", "combo_max", "fall_big", "frost", "mountain_open")  # the echoing, doubled ones
FALLING = ("fall", "fall_big", "sketchy", "unlucky", "last", "tree", "net", "gate", "ko_me")                    # these drop further
COUNT = ("three", "two", "one", "go")                                                      # short and dry
# what the recogniser writes for the same sounds
SAME = [("write", "right"), ("metal", "medal"), ("their", "there"), ("1st", "first"), ("sauce", "saas"),
        ("sass", "saas"), ("haldan", "halden"), ("past him", "passed him"), ("indie", "indy")]

# group: the takes. "he" lines sit beside neutral ones in the same group, so the rider is "he" no more than half the time.
# A take is the caption, or (caption, what the model is asked to say).
LINES = {
    # ---- the title and its menus
    "title": ["Downhill!"],
    "idle": ["Insert snow to continue!", "The mountain is waiting!", "Come on, pick one!"],
    "choose": ["Choose your mountain!"],
    "jacket": ["Looking sharp!", "Very stylish!", "That's the one!"],
    "records": ["Records!"],
    "options": ["Options!"],
    "mode_score": ["Score run!"],
    "mode_race": ["Race!"],
    "mode_trial": ["Time trial!"],
    "mode_slalom": [("Slalom!", "Slah-lom!")],
    "mode_practice": ["Free practice!"],
    "mode_free": [("Freeride!", "Free ride!")],
    "mode_checkpoint": ["Checkpoint!"],
    "mode_knockout": ["Knockout!"],
    "mode_mad": ["Mad racing!"],
    "mode_tour": ["World tour!"],
    "mountain_halden": ["Halden!"],
    "mountain_bruson": [("Bruson!", "Brew-zon!")],
    "mountain_grindelwald": [("Grindelwald!", "Grindle-vald!")],
    "mountain_ladole": [("La Dôle!", "La Dole!")],
    "mountain_saasblue": [("Saas Glacier!", "Sahss Glacier!")],
    "mountain_saasblack": [("Saas Black!", "Sahss Black!")],
    "mountain_zermatt": [("Zermatt!", "Zair-matt!")],
    "mountain_lantern": ["Lantern Village!"],
    "mountain_amberwood": ["Amber Wood!"],
    "mountain_gulch": ["Pipeworks Gulch!"],
    "mountain_scrapyard": ["Scrapyard Park!"],
    "mountain_moonpipe": ["Moon Pipe!"],
    "mountain_powderbirch": ["Powder Birches!"],
    "mountain_ravenspines": ["Raven Spines!"],
    "mountain_cedarchute": ["Cedar Chute!"],
    "mountain_larchbends": ["Larch Bends!"],
    "mountain_longnight": ["Longnight Sweep!"],
    "mountain_schistribs": ["Schist Ribs!"],
    "mountain_cedarladder": ["Cedar Ladder!"],
    "mountain_chamoisstair": [("Chamois Stair!", "Shamwah Stair!")],
    "mountain_skyhook": [("Skyhook!", "Sky hook!")],
    "mountain_larkface": [("Larkspur Face!", "Lark, spur face!")],
    "mountain_longfall": ["The Long Fall!"],
    "mountain_longfall2": ["The Long Fall!"],
    "mountain_longfall3": ["The Long Fall!"],
    # ---- the special meter full, and a special landed
    "aurora": ["Aurora!", "Light it up!", "Glow complete!", "All lit up!"],
    "special": ["Signature move!", "Outrageous!"],
    # ---- the start
    "three": ["Three!"],
    "two": ["Two!"],
    "one": ["One!"],
    "go": [("Go!", "Goh!")],
    "dropin": ["Drop in!", "Riders ready, drop in!", "Here we go!", ("Send it!", "Send, it!")],
    # ---- landings, grabs, flips, spins
    "landed": ["Landed!", "Clean!", "Nice one!", "Lovely!"],
    "stomp": ["Stomped it!", "Right on the money!", "Smooth as you like!"],
    "huge": ["Huge!", "Monster air!", "Sky high!", "Call air traffic control!"],
    "unbelievable": ["Unbelievable!", "Are you seeing this?", "That is outrageous!"],
    "grab": ["What a grab!", "Grab of the day!", "Hang on to it!"],
    "grab_melon": ["Melon!", "Juicy melon!"],
    "grab_indy": [("Indy grab!", "Indie grab!")],
    "grab_method": ["Method!", "Look at that method!"],
    "grab_stalefish": [("Stalefish!", "Stale fish!")],
    "grab_nose": ["Nose grab!"],
    "grab_tail": ["Tail grab!"],
    "grab_mute": [("Mute grab!", "Mute! Grab!")],
    "backflip": ["Backflip!", "Over he goes!", "Upside down!"],
    "frontflip": [("Front flip!", "Front flip!"), "Head first!"],
    "double_backflip": ["Double backflip!"],
    "double_frontflip": ["Double front flip!"],
    "triple": ["Triple flip!"],
    "spin_180": ["One eighty!"],
    "spin_360": ["Three sixty!"],
    "spin_540": ["Five forty!"],
    "spin_720": ["Seven twenty!"],
    "spin_900": ["Nine hundred!"],
    "spin_1080": ["Ten eighty!"],
    "spin_1260": ["Twelve sixty!"],
    "spin_1440": ["Fourteen forty!"],
    "grind": ["Grinding!", "On the rail!", "Slide it!"],
    "grind_long": ["He's still on it!", "Still going!", "This rail goes on forever!"],
    "combo": ["Combo!", "Linking them up!"],
    "combo_mega": ["Mega combo!"],
    "combo_max": ["Mountain-shaking combo!"],
    "combo_long": ["He's linking them!", "Don't stop now!", "The crowd can't count that fast!"],
    "switch": ["Backwards!", "Switch! Show off!", "Wrong way round!"],
    "boost": ["Boost!", "Turbo legs!", "Hold on tight!"],
    "sketchy": ["Ooh, just about!", "He'll take it!", "That'll do!", "Wobbly, but it counts!"],
    # ---- coming to grief
    "fall": ["Wipeout!", "Ouch!", "He didn't mean to do that!", "That's going to hurt tomorrow!",
             "Has anyone seen his hat?", "Snow for lunch!", "That was not the plan!", "Oh dear, oh dear!", "Up you get!"],
    "tree": ["Mind the tree!", "That tree was there first!", "Timber!"],
    "net": ["Straight into the net!", "Catch of the day!"],
    "gate": ["You missed the gate!", "Wrong side of that one!", "The gate is over there!"],
    # ---- racing
    "first": ["First place!", "Out in front!", "Top of the pile!"],
    "pass": ["He's passed him!", ("Straight past!", "Straight, past!"), "He's through!", "What a move!", "Clean past!"],
    "last": ["Last place, come on!", "Wake up at the back!", "Dead last, get a shift on!"],
    "final": ["Final stretch!", "Not far now!"],
    "photo": ["Photo finish!"],
    "rider_down": ["Rider down!", "Somebody's gone over!", "Down they go!"],
    "finish": ["Across the line!", "And that's the finish!"],
    # ---- results
    "amazing": ["Amazing score!", "What a run!"],
    "record": ["New record!", "That's a new best!"],
    "gold": ["Gold medal!"],
    "silver": ["Silver medal!"],
    "bronze": ["Bronze medal!"],
    "winner": [("Winner!", "Winner!!"), "We have a winner!"],
    "unlucky": ["Better luck next time!", "Have another go!", "So close, maybe!"],
    "goal": ["Goal!", "Job done!"],
    "snowman": [("Snowman!", "Snow man!")],
    # ---- the career: the rival's name as the screen opens, and what a season brings
    "career": ["Career!"],
    "rival_2": [("Bastien!", "Bass-tee-en!")],
    "rival_1": [("Yuna!", "Yoo-nah!")],
    "rival_3": ["Dax!"],
    "rival_6": [("Tama!", "Tah-mah!")],
    "promoted": ["Season passed!"],
    "champion": ["Champion!"],
    "unlocked": ["Something new!"],
    "points": ["Stat points!"],
    # ---- the hard falls (at speed or out of the air), and shoulders
    "fall_big": ["Wipe out!", "That's going to hurt!", "What a slam!", "They felt that one!", "Total demolition!"],
    "argy": ["There's some argy bargy!", "Elbows out!", "Shoulder to shoulder!", "No love lost there!"],
    "shove": ["Cheeky shove!", "Out of the way!"],
    "downed": ["Flattened!", "Sent packing!", "Straight into the snow!"],
    # ---- daring
    "near": ["That was close!", "By a whisker!", "Not a hair to spare!"],
    "big_air": ["Look at that air!", "Pack a parachute!", "Still going up!"],
    "nitro": ["Light the fuse!", "Full burner!", "Here comes the turbo!"],
    "frost": ["Frost complete!", "All five letters!"],
    "focus": ["Focus!", "Locked in!"],
    "crowd": ["Listen to that crowd!", "They love it!"],
    "fireworks": ["Fireworks!", "What a show!"],
    # ---- places lost, the knockout, and a mountain opened
    "passed": ["Overtaken!", "Snatched away!"],
    "ko_out": ["That's one out!", "One less on the hill!"],
    "ko_me": ["Knocked out!"],
    "mountain_open": ["New mountain unlocked!", "A new mountain awaits!"],
    # ---- pick-ups: what was in the box, using it, and being on either end of it
    "item_box": ["Goodie box!", "What's inside?"],
    "item_snowball": ["Three snowballs!"],
    "item_gum": ["Sticky boards!"],
    "item_slick": ["Oil slick!"],
    "item_wolf": ["Wolf!"],
    "item_candy": ["Candy cane!"],
    "use_snowball": ["Snowball away!"],
    "use_gum": ["Stuck fast!"],
    "use_slick": ["Watch your step!"],
    "use_wolf": ["Release the wolf!"],
    "use_candy": ["Sugar rush!"],
    "hit_them": ["Direct hit!", "Splat!"],
    "hit_me": ["Ooh, that stung!", "Right in the face!"],
    "wolf_near": ["Look behind you!"],
}


def takes():
    for group, lines in LINES.items():
        for n, line in enumerate(lines, 1):
            caption, spoken = line if isinstance(line, tuple) else (line, line)
            yield f"{group}_{n}", caption, spoken


def biquad(kind, f, gain=0.0, q=.707):
    a = 10 ** (gain / 40)
    w = 2 * np.pi * f / RATE
    c, s = np.cos(w), np.sin(w)
    al = s / (2 * q)
    if kind == "peak":
        b = [1 + al * a, -2 * c, 1 - al * a]
        den = [1 + al / a, -2 * c, 1 - al / a]
    elif kind == "highshelf":
        r = 2 * np.sqrt(a) * al
        b = [a * ((a + 1) + (a - 1) * c + r), -2 * a * ((a - 1) + (a + 1) * c), a * ((a + 1) + (a - 1) * c - r)]
        den = [(a + 1) - (a - 1) * c + r, 2 * ((a - 1) - (a + 1) * c), (a + 1) - (a - 1) * c - r]
    return np.array(b) / den[0], np.array(den) / den[0]


def band(x, lo, hi):
    x = sig.sosfilt(sig.butter(2, lo, "highpass", fs=RATE, output="sos"), x)
    return sig.sosfilt(sig.butter(4, hi, "lowpass", fs=RATE, output="sos"), x)


def compress(x, threshold=-24.0, ratio=8.0, attack=.001, release=.06):
    x = x / (np.max(np.abs(x)) + 1e-9)
    ka, kr = np.exp(-1 / (attack * RATE)), np.exp(-1 / (release * RATE))
    env, e = np.empty_like(x), 0.0
    for i, v in enumerate(np.abs(x).tolist()):
        k = ka if v > e else kr
        e = k * e + (1 - k) * v
        env[i] = e
    db = 20 * np.log10(env + 1e-9)
    return x * 10 ** (-np.maximum(0, db - threshold) * (1 - 1 / ratio) / 20)


def drive(x):
    """The sound board and the amplifier: x peaks near 1. A 12 kHz, 9.5 bit copy mixed in, then lopsided clipping."""
    low = sig.resample_poly(x, 1, 4)
    crunch = np.repeat(np.round(low * 362) / 362, 4)[: len(x)]  # 362 steps a side: about 9.5 bits; held, not smoothed
    x = .72 * x + .38 * np.pad(crunch, (0, len(x) - len(crunch)))
    up = sig.resample_poly(x, 2, 1)
    up = np.where(up > 0, np.tanh(3.8 * up), .72 * np.tanh(3.1 * up))
    up = np.clip(up, -.62, .93)  # the peaks square off
    return sig.resample_poly(up - np.mean(up), 1, 2)


def speaker(x):
    """A small cone in a wooden box."""
    x = sig.sosfilt(sig.butter(2, 180, "highpass", fs=RATE, output="sos"), x)  # low enough to keep his chest
    x = sig.sosfilt(sig.butter(4, 5500, "lowpass", fs=RATE, output="sos"), x)
    x = sig.lfilter(*biquad("peak", 210, 4.5, 1.2), x)    # his chest
    x = sig.lfilter(*biquad("peak", 330, 3.0, 2.2), x)    # the box
    x = sig.lfilter(*biquad("peak", 1750, 4.0, 1.1), x)   # the cone's hump
    return sig.lfilter(*biquad("peak", 3000, 2.0, 1.4), x)


def room(x, big):
    """The box's own reflections and a little arcade; the big calls ring round a dark hall and come back twice."""
    x = np.concatenate([x, np.zeros(int((1.0 if big else .16) * RATE))])
    y = x.copy()
    taps = [(2.3, .22), (5.1, -.16), (8.7, .10), (64, .13)]
    if big:
        taps += [(230, .24), (460, .12)]
    for ms, g in taps:
        d = int(ms * RATE / 1000)
        y[d:] += g * (band(x, 200, 3000) if ms > 100 else x)[:-d]
    t = np.arange(int((.9 if big else .16) * RATE)) / RATE
    ir = np.random.default_rng(7).standard_normal(len(t)) * np.exp(-t / (.24 if big else .04))
    ir[: int(.018 * RATE)] = 0
    ir = band(ir, 220, 2600 if big else 4200)
    ir /= np.sqrt(np.sum(ir ** 2))
    return y + (.20 if big else .07) * sig.fftconvolve(x, ir)[: len(x)]


def loudness(x):
    for b, a in (biquad("highshelf", 1682, 4.0), sig.butter(2, 38, "highpass", fs=RATE)):
        x = sig.lfilter(b, a, x)
    n = int(.05 * RATE)
    p = np.array([np.mean(x[i:i + n] ** 2) for i in range(0, max(1, len(x) - n), n)])
    p = p[p > p.max() * .1]
    return -.691 + 10 * np.log10(np.mean(p) + 1e-12)


def limit(x):
    look = int(.002 * RATE)
    need = np.minimum(1, CEILING / (np.abs(x) + 1e-9))
    from scipy.ndimage import minimum_filter1d, uniform_filter1d
    g = uniform_filter1d(minimum_filter1d(need, 2 * look + 1), look)
    return np.clip(x * g, -CEILING, CEILING)


def trim(x, floor, pad):
    loud = np.flatnonzero(np.abs(x) > floor * np.max(np.abs(x)))
    return x[max(0, loud[0] - pad): loud[-1] + pad]


def squash(x, gain):
    """Up to the ceiling and rounded off there, which is where most of the loudness comes from."""
    x = x * gain
    knee = .5
    a = np.abs(x)
    return np.where(a < knee, x, np.sign(x) * (knee + (CEILING - knee) * np.tanh((a - knee) / (CEILING - knee))))


def crackle(x, name, tick):
    """A worn speaker: pops and fizz that ride with the voice, a torn cone that buzzes on the peaks, hum and hiss."""
    rng = np.random.default_rng(zlib.crc32(name.encode()))
    n = len(x)
    t = np.arange(n) / RATE
    box = np.ones(int(.01 * RATE)) / int(.01 * RATE)
    env = np.sqrt(sig.fftconvolve(x ** 2, box, "same").clip(0))
    env /= env.max() + 1e-9
    pops = np.zeros(n)
    for at in np.flatnonzero(rng.random(n) < 75 / RATE * env ** 2):
        size = int(rng.integers(8, 70))
        burst = rng.standard_normal(size) * np.exp(-np.arange(size) / (size / 4))
        burst *= rng.uniform(.25, .6) / (np.abs(burst).max() + 1e-9)
        pops[at: at + size] += burst[: n - at]
    on = np.clip((env - .4) / .3, 0, 1)
    fizz = sig.sosfilt(sig.butter(2, [1800, 5000], "bandpass", fs=RATE, output="sos"), rng.standard_normal(n))
    flap = np.sign(np.sin(2 * np.pi * 115 * t))
    x = x + pops + on * (.10 * fizz * (flap > 0) + .09 * np.abs(x) * flap)
    gate = np.minimum(1, np.minimum(t / .004, (t[-1] - t) / .06))  # opens with the line, shuts just after it
    hiss = sig.sosfilt(sig.butter(2, 2500, "highpass", fs=RATE, output="sos"), rng.standard_normal(n))
    x = x + gate * (.010 * np.sin(2 * np.pi * 50 * t) + .012 * np.sin(2 * np.pi * 100 * t) + .007 * hiss)
    if tick:  # a scratchy volume pot as he leans on it
        lead = np.zeros(int(.045 * RATE))
        for ms, g in ((2, .5), (13, .25), (19, .4)):
            at = int(ms * RATE / 1000)
            lead[at: at + 90] += g * rng.standard_normal(90) * np.exp(-np.arange(90) / 22)
        x = np.concatenate([lead, x])
    return x


def cabinet(x, sr, name, group):
    big, count = group in BIG, group in COUNT
    x = sig.resample_poly(x, RATE, sr)
    x = sig.sosfilt(sig.butter(2, 110, "highpass", fs=RATE, output="sos"), x)
    x = compress(x)
    x /= np.percentile(np.abs(x), 99.3) + 1e-9
    x = trim(x, .03, int(.003 * RATE))
    x *= 1 + .7 * np.exp(-np.arange(len(x)) / (.06 * RATE))  # he hits the first syllable
    x = speaker(drive(x))
    x = trim(room(x, big), .012 if big else .03, int(.004 * RATE))
    gain = 1.0
    for _ in range(7):
        gain *= 10 ** ((LUFS - loudness(squash(x, gain))) / 20)
    x = crackle(squash(x, gain), name, not count and zlib.crc32(name.encode()) % 3 == 0)
    x = limit(x)
    fade = int(.002 * RATE)
    out = int((.12 if big else .03) * RATE)
    x[:fade] *= np.linspace(0, 1, fade)
    x[-out:] *= np.linspace(1, 0, out)
    return x.astype(np.float32)


def save(path, y):
    """Vorbis overshoots what was clipped: turn down until the file itself stays under -1 dBFS."""
    for _ in range(8):
        sf.write(path, y, RATE, format="OGG", subtype="VORBIS")
        top = np.max(np.abs(sf.read(path)[0]))
        if top <= .89:
            break
        y = y * (.87 / top)


# ------------------------------------------------------------------ the shout

def analyse(x, sr):
    x = trim(x.astype(np.float64), .02, int(.01 * sr))
    f0, t = pw.harvest(x, sr, f0_floor=60, f0_ceil=450, frame_period=5)
    sp = pw.cheaptrick(x, f0, t, sr)
    ap = pw.d4c(x, f0, t, sr)
    spec = np.abs(np.fft.rfft(x)) ** 2
    f = np.fft.rfftfreq(len(x), 1 / sr)
    bright = 10 * np.log10(spec[(f > 1000) & (f < 4000)].sum() / (spec[(f > 100) & (f <= 1000)].sum() + 1e-12) + 1e-12)
    return f0, sp, ap, bright


def shape(take, big, count, end):
    """The shout's time and tune: the key vowel drawn out and swelling, then a slow fall of `end` semitones."""
    f0, sp, ap, _ = take
    power = sp.sum(axis=1)
    # no dawdling: a quiet gap longer than 30 ms is cut to that
    keep, run = [], 0
    for i, q in enumerate(power < power.max() * 6e-4):
        run = run + 1 if q else 0
        if run <= 6:
            keep.append(i)
    f0, sp, ap, power = f0[keep], sp[keep], ap[keep], power[keep]
    n, voiced = len(f0), f0 > 0
    if not voiced.any():
        return f0, sp, ap
    smooth = np.convolve(power * voiced, np.ones(11) / 11, "same")
    mid = int(np.argmax(smooth))
    lo, hi = mid, mid
    while lo > max(0, mid - 18) and voiced[lo - 1] and smooth[lo - 1] > .25 * smooth[mid]:
        lo -= 1
    while hi < min(n - 1, mid + 18) and voiced[hi + 1] and smooth[hi + 1] > .25 * smooth[mid]:
        hi += 1
    hold = 1.2 if count else 2.3 if big else 1.6
    long = max(1, int((hi - lo + 1) * hold))
    at = np.concatenate([np.arange(lo), np.linspace(lo, hi, long), np.arange(hi + 1, n)])
    i = np.round(at).astype(int)
    f0, sp, ap = f0[i].copy(), sp[i].copy(), ap[i]
    sp[lo: lo + long] *= (10 ** (.35 * np.sin(np.linspace(0, np.pi, len(sp[lo: lo + long])))))[:, None]  # it swells
    v = f0 > 0
    t = np.arange(len(f0), dtype=float)
    st = 12 * np.log2(np.where(v, f0, 1.0))
    median = np.median(st[v])
    new = np.clip(1.5 * (st - median), -6, 6)
    rise = np.clip((t - (lo - 10)) / (long / 3 + 10), 0, 1)
    new += 5.0 * np.sin(rise * np.pi / 2) ** 2
    turn = lo + long * .45
    after = np.clip((t - turn) / max(8.0, len(t) - turn), 0, 1)
    new -= after * (5.0 + end * after)  # off the peak, then down and down
    first = np.flatnonzero(v)[:10]
    new[first] -= np.linspace(4, 0, len(first))  # up into it, fast
    new += 12 * np.log2(PITCH * (1.06 if big else 1)) - np.median(new[v])
    new += .45 * np.convolve(np.random.default_rng(3).standard_normal(len(t) + 4), np.ones(5) / 5, "valid")
    f0[v] = np.clip(2 ** (new[v] / 12), *LIMITS)
    return f0, sp, ap


def shout(shaped, sr, big):
    f0, sp, ap = shaped
    bins = np.arange(sp.shape[1])
    hz = bins * sr / 2 / (len(bins) - 1)
    was, now = zip(*FORMANTS)
    source = np.interp(hz, now, was) / (sr / 2) * (len(bins) - 1)
    lift = np.interp(hz, [0, 120, 180, 300, 500, 1000, 4000, 7000, 12000], [0, 2, 3, 2, 0, 8, 8, 5, 4])  # dB: chest, then edge
    sp = np.ascontiguousarray([np.interp(source, bins, row) for row in sp]) * 10 ** (lift / 10)
    ap = np.ascontiguousarray([np.interp(source, bins, row) for row in ap])
    y = rasp(pw.synthesize(f0, sp, ap, sr, frame_period=5), f0, sr)
    low = pw.synthesize(f0 / 2, sp, ap, sr, frame_period=5)  # an octave under him
    low = sig.sosfilt(sig.butter(2, 800, "lowpass", fs=sr, output="sos"), low)
    y += OCTAVE[big] * low[: len(y)] * np.std(y) / (np.std(low) + 1e-9)
    if big:  # a second of him, a shade sharp and a moment late
        z = rasp(pw.synthesize(f0 * 1.018, sp, ap, sr, frame_period=5), f0, sr)
        d = int(.021 * sr)
        y = np.pad(y, (0, d))
        y[d:] += .34 * z[: len(y) - d]
    return y


def rasp(y, f0, sr):
    """A strained throat: every other cycle weaker, and a rough flutter near 70 Hz, where he is loudest."""
    pitch = np.interp(np.arange(len(y)) / sr, np.arange(len(f0)) * .005, f0)
    box = np.ones(int(.02 * sr)) / int(.02 * sr)
    env = np.sqrt(sig.fftconvolve(y ** 2, box, "same").clip(0))
    on = np.clip((env / (env.max() + 1e-9) - .25) / .5, 0, 1) * (pitch > 60)
    half = np.sin(np.cumsum(np.pi * pitch / sr))  # half the pitch
    noise = np.random.default_rng(5).standard_normal(len(y))
    rough = sig.sosfilt(sig.butter(2, [50, 95], "bandpass", fs=sr, output="sos"), noise)
    rough /= np.std(rough) + 1e-9
    return y * (1 + on * (.28 * half + .13 * np.clip(rough, -2, 2)))


def spread(f0):
    st = 12 * np.log2(f0[f0 > 0])
    return float(np.percentile(st, 95) - np.percentile(st, 5)) if len(st) > 4 else 0.0


def stretched(model, text):
    """The phonemes with the stressed vowel drawn out: "Laaanded!"."""
    ph = model.tokenizer.phonemize(text, "en-us")
    vowels = "aeiouɑæɐəɛɪʊʌɔɜᵻɚ"
    k = ph.find("ˈ")
    while 0 <= k < len(ph) and ph[k] not in vowels:
        k += 1
    if k < 0 or k >= len(ph):
        return None
    return ph[: k + 1] + "ːː" + ph[k + 1:]


def tellings(model, voice, group, spoken):
    """Every way the line is tried, the most animated first; plainer ones at the end in case none is understood."""
    loud = spoken.replace("!", "!!")
    said = [(spoken, 1.15, False), (loud, 1.15, False), (loud, 1.3, False), (loud.upper(), 1.2, False)]
    if stretched(model, loud):
        said.append((stretched(model, loud), 1.25, True))
    big, count = group in BIG, group in COUNT
    ends = [7.0, 4.0] if group in FALLING else [4.0, 1.5]  # semitones more, after the drop from the peak
    wild, plain_ = [], []
    for text, speed, phonemes in said:
        x, sr = model.create(text, voice=voice, speed=speed * (1.1 if count else 1), lang="en-us", is_phonemes=phonemes)
        take = analyse(x, sr)
        for end in ends:
            shaped = shape(take, big, count, end)
            secs, f0 = len(shaped[0]) * .005, shaped[0]
            score = spread(f0) + .35 * take[3] + 0
            score -= 40 * max(0, secs - .62) if count else 2 * max(0, secs - 2.0)
            wild.append((score, shaped, sr, f"x{speed} {'held' if phonemes else text} end{end:.0f}"))
    for speed in (.95, 1.1, 1.3):  # less done to the time and tune
        x, sr = model.create(loud, voice=voice, speed=speed, lang="en-us")
        f0, sp, ap, _ = analyse(x, sr)
        plain_.append((0, (f0, sp, ap), sr, f"x{speed} plainer"))
    return sorted(wild, key=lambda w: -w[0]), plain_


def quickly(model, voice, group, spoken):
    """The same shout, but one telling at a time, so that it can stop at the first that is understood (--quick)."""
    loud = spoken.replace("!", "!!")
    big, count = group in BIG, group in COUNT
    ends = [7.0, 4.0] if group in FALLING else [4.0, 1.5]
    held = stretched(model, loud)
    said = [(loud, 1.15, False, ends[0]), (held, 1.25, True, ends[0]), (loud.upper(), 1.2, False, ends[0]), (spoken, 1.15, False, ends[1])]
    for text, speed, phonemes, end in said:
        if text:
            x, sr = model.create(text, voice=voice, speed=speed * (1.1 if count else 1), lang="en-us", is_phonemes=phonemes)
            yield (0, shape(analyse(x, sr), big, count, end), sr, f"x{speed} {'held' if phonemes else text} end{end:.0f}"), group
    for speed, treat in ((1.1, group), (.95, "dry")):
        x, sr = model.create(loud, voice=voice, speed=speed, lang="en-us")
        yield (0, analyse(x, sr)[:3], sr, f"x{speed} plainer"), treat


NUMBERS = [("fourteen forty", "1440"), ("twelve sixty", "1260"), ("ten eighty", "1080"), ("nine hundred", "900"),
           ("seven twenty", "720"), ("five forty", "540"), ("three sixty", "360"), ("one eighty", "180"),
           ("three", "3"), ("two", "2"), ("one", "1")]


def plain(s):
    s = s.lower().replace("ô", "o").strip(" .!?")
    if s in ("to", "too"):
        s = "two"
    for heard, meant in SAME:
        s = s.replace(heard, meant)
    for words, digits in NUMBERS:
        s = s.replace(words, digits)
    return re.sub(r"[^a-z0-9]", "", s)


def recogniser(folder):
    import sherpa_onnx
    f = lambda name: os.path.join(folder, name)
    asr = sherpa_onnx.OfflineRecognizer.from_whisper(
        encoder=f("small.en-encoder.int8.onnx"), decoder=f("small.en-decoder.int8.onnx"),
        tokens=f("small.en-tokens.txt"), num_threads=2, language="en")

    def hear(x):
        y = sig.resample_poly(x, 1, 3)
        y = np.concatenate([np.zeros(4800), y, np.zeros(4800)]).astype(np.float32)
        s = asr.create_stream()
        s.accept_waveform(16000, y)
        asr.decode_stream(s)
        return s.result.text.strip()
    return hear


def main():
    here = os.path.dirname(os.path.abspath(__file__))
    ap = argparse.ArgumentParser()
    ap.add_argument("--models", required=True)
    ap.add_argument("--asr")
    ap.add_argument("--only", help="names beginning with any of these, separated by commas")
    ap.add_argument("--who", choices=("him", "her"), default="him")
    ap.add_argument("--missing", action="store_true", help="only the lines with no file yet")
    ap.add_argument("--quick", action="store_true", help="fewer tellings: the first understood is kept")
    ap.add_argument("--out")
    args = ap.parse_args()
    if args.who == "her":
        globals().update(HER)
    if not args.out:
        args.out = os.path.join(here, "..", "voice", "her" if args.who == "her" else "")
    from kokoro_onnx import Kokoro
    model = Kokoro(os.path.join(args.models, "kokoro-v1.0.onnx"), os.path.join(args.models, "voices-v1.0.bin"))
    voice = sum(model.get_voice_style(n) * w for n, w in BLEND.items()) / sum(BLEND.values())
    hear = recogniser(args.asr) if args.asr else None
    os.makedirs(args.out, exist_ok=True)
    doubts = []
    for name, caption, spoken in takes():
        if args.only and not name.startswith(tuple(args.only.split(","))):
            continue
        group = name.rsplit("_", 1)[0]
        if args.missing and os.path.exists(os.path.join(args.out, name + ".ogg")):
            continue
        spoken = SAY.get(name, spoken)
        best = None
        if args.quick:
            tried = quickly(model, voice, group, spoken)
        else:
            wild, plainer = tellings(model, voice, group, spoken)
            tried = [(w, group) for w in (wild[:7] + plainer if hear else wild[:1])]
            tried += [(w, "dry") for w in plainer + wild[:4]] if hear else []  # last resort: no hall, no double
        for (_, shaped, sr, how), treat in tried:
            y = cabinet(shout(shaped, sr, treat in BIG), sr, name, treat)
            if not hear:
                best = (1, y, "", how)
                break
            save(os.path.join(args.out, name + ".ogg"), y)  # what is heard is the file as shipped, Vorbis and all
            heard = hear(sf.read(os.path.join(args.out, name + ".ogg"), dtype="float32")[0])
            score = max(difflib.SequenceMatcher(None, plain(t), plain(heard)).ratio() for t in (caption, spoken))
            if not best or score > best[0]:
                best = (score, y, heard, how)
            if score > (.9 if args.quick else .97):
                break
        score, y, heard, how = best
        save(os.path.join(args.out, name + ".ogg"), y)
        if score < (.9 if args.quick else .97):
            doubts.append((name, caption, heard, round(score, 2)))
        print(f"{name:24} {len(y) / RATE:4.2f} s  {heard:28} {how}", flush=True)
    if not args.only and args.who == "him":
        with open(os.path.join(args.out, "lines.txt"), "w", encoding="utf-8") as f:
            f.write("# The announcer's lines. Put a file of the same name here (.ogg, .mp3, .wav or .flac) to replace one,\n"
                    "# or add GROUP_N files to give him more to say.\n")
            f.writelines(f"{name} | {caption}\n" for name, caption, _ in takes())
    print("not understood as written:", len(doubts))
    for d in doubts:
        print("  ", *d, sep=" | ")


if __name__ == "__main__":
    main()
