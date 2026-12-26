#!/usr/bin/env python3
"""Gathers what goes into the setup, and nothing else, into one folder. Runs on Linux or on Windows.

    python3 stage.py --build DIR --dlls DIR --songs DIR --out DIR
    python3 stage.py --build DIR --dlls DIR --no-songs --out DIR

--build: where windows/build.sh put Downhill.exe (its courses and voice are taken from there)
--dlls:  where NVIDIA's DLLs lie (the folder the game runs from)
--songs: the music folder with the songs, packed into music.dat by musicpack.py
--no-songs: leave the soundtrack out. The setup then removes an old music.dat
The output folder must be new or empty.
"""
import argparse, os, re, shutil, sys

HERE = os.path.dirname(os.path.abspath(__file__))
WIN = os.path.dirname(HERE)
TOP = os.path.dirname(WIN)
sys.path.insert(0, os.path.join(WIN, "tools"))
import musicpack

DLLS = ["sl.interposer.dll", "sl.common.dll", "sl.dlss.dll", "sl.dlss_g.dll", "sl.reflex.dll", "sl.pcl.dll",
        "nvngx_dlss.dll", "nvngx_dlssg.dll", "NvLowLatencyVk.dll"]


def names(folder, *ends):
    return sorted(f for f in os.listdir(folder) if f.lower().endswith(ends))


def main():
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    a.add_argument("--build", required=True)
    a.add_argument("--dlls", required=True)
    a.add_argument("--out", required=True)
    g = a.add_mutually_exclusive_group(required=True)
    g.add_argument("--songs")
    g.add_argument("--no-songs", action="store_true")
    o = a.parse_args()
    if os.path.isdir(o.out) and os.listdir(o.out):
        sys.exit(o.out + " is not empty")

    want, missing = [], []  # (source, name in the setup)

    def take(src, to):
        if os.path.isfile(src) and os.path.getsize(src):
            want.append((src, to))
        else:
            missing.append(to + "  (looked for " + src + ")")

    take(os.path.join(o.build, "Downhill.exe"), "Downhill.exe")
    for f in DLLS:
        take(os.path.join(o.dlls, f), f)
    # every mountain and every line of the announcer that the source has: a stale or half-built folder is caught
    maps = names(os.path.join(WIN, "courses"), ".course")
    for f in maps:
        for n in (f, f[:-7] + ".dhc"):
            take(os.path.join(o.build, "courses", n), "courses/" + n)
    for f in names(os.path.join(WIN, "voice"), ".ogg") + ["lines.txt"]:
        take(os.path.join(o.build, "voice", f), "voice/" + f)
    for f in names(os.path.join(WIN, "voice", "her"), ".ogg"):  # the second announcer
        take(os.path.join(o.build, "voice", "her", f), "voice/her/" + f)
    take(os.path.join(TOP, "LICENSE"), "LICENSE.txt")
    take(os.path.join(WIN, "third_party", "FONTS.txt"), "FONTS.txt")
    take(os.path.join(WIN, "third_party", "AUDIO.txt"), "AUDIO.txt")
    for f in names(os.path.join(HERE, "licenses"), ".txt", ".md"):
        take(os.path.join(HERE, "licenses", f), "licenses/" + f)
    if missing:
        sys.exit("not staged, these are missing:\n  " + "\n  ".join(missing))

    for src, to in want:
        dest = os.path.join(o.out, to)
        os.makedirs(os.path.dirname(dest), exist_ok=True)
        shutil.copyfile(src, dest)
    credits = open(os.path.join(TOP, "CREDITS.md"), encoding="utf-8").read()
    listing = open(os.path.join(WIN, "MUSIC.md"), encoding="utf-8").read()
    links = re.findall(r"https://pixabay\.com/music/[^)\s]+", listing)
    if any(u not in credits for u in links):
        credits += "\n## The songs, all from Pixabay\n\n" + "\n".join(l for l in listing.splitlines() if l.startswith("|")) + "\n"
    open(os.path.join(o.out, "CREDITS.txt"), "w", encoding="utf-8", newline="\r\n").write(credits)
    os.makedirs(os.path.join(o.out, "music"), exist_ok=True)
    shutil.copyfile(os.path.join(HERE, "add-songs.txt"), os.path.join(o.out, "music", "Add your songs here.txt"))
    if o.songs:
        musicpack.pack(o.songs, os.path.join(o.out, "music.dat"), os.path.join(WIN, "MUSIC.md"))

    sizes = {}
    for root, dirs, files in os.walk(o.out):
        for f in files:
            rel = os.path.relpath(os.path.join(root, f), o.out).replace("\\", "/")
            group = rel.split("/")[0] + "/" if "/" in rel else rel
            sizes[group] = sizes.get(group, 0) + os.path.getsize(os.path.join(root, f))
    for k in sorted(sizes, key=lambda k: -sizes[k]):
        print("%10.2f MB  %s" % (sizes[k] / 1e6, k))
    print("%10.2f MB  in all, %d mountains, %s the soundtrack" % (sum(sizes.values()) / 1e6, len(maps), "with" if o.songs else "WITHOUT"))


if __name__ == "__main__":
    main()
