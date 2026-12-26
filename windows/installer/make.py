#!/usr/bin/env python3
"""Writes what Downhill.nsi needs from a staging folder, and runs makensis. See build.sh."""
import argparse, hashlib, os, re, shutil, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))


def version():
    h = open(os.path.join(HERE, "..", "Version.h")).read()
    return re.search(r'define DH_VERSION "([\d.]+)"', h)[1]


def sha(path):
    d = hashlib.sha256()
    with open(path, "rb") as f:
        while b := f.read(1 << 20):
            d.update(b)
    return d.hexdigest()


def nsis(s):  # a path inside quotes in the script
    return s.replace("$", "$$")


def main():
    a = argparse.ArgumentParser()
    a.add_argument("stage")
    a.add_argument("out", nargs="?", default=".")
    a.add_argument("--update-from", help="make the small update for those who have this version or later")
    a.add_argument("--from-manifest", help="maps-<that version>.txt, written when it was built")
    a.add_argument("--amd64", action="store_true", help="a 64-bit setup program, for testing under 64-bit Wine only")
    a.add_argument("--as-version", help="for testing the updates: number the setup so")
    o = a.parse_args()
    v = o.as_version or version()
    stage = os.path.abspath(o.stage)
    files = []
    for root, dirs, fs in os.walk(stage):
        for f in fs:
            files.append(os.path.relpath(os.path.join(root, f), stage).replace("\\", "/"))
    files.sort()
    if "Downhill.exe" not in files:
        sys.exit(stage + " is not a staging folder (see stage.py)")
    for f in files:
        if '"' in f or f.startswith(("/", "..")):
            sys.exit("odd file name: " + f)
    # what an update may leave out: the mountains and the soundtrack
    big = {f: sha(os.path.join(stage, f)) for f in files if f.startswith("courses/") or f == "music.dat"}
    retired = [l.strip() for l in open(os.path.join(HERE, "retired.txt")) if l.strip() and not l.startswith("#")]
    for r in retired:
        if ".." in r or ":" in r or r.startswith("\\") or r.lower().startswith("music\\"):
            sys.exit("odd line in retired.txt: " + r)

    left_out, music = set(), "include" if "music.dat" in files else "none"
    name = "Downhill-Setup-%s.exe" % v
    if o.update_from:
        if not o.from_manifest:
            sys.exit("--update-from needs --from-manifest")
        old = dict(reversed(l.split("  ", 1)) for l in open(o.from_manifest).read().splitlines() if l)
        head = old.pop("version", None)
        if head != o.update_from or tuple(map(int, o.update_from.split("."))) >= tuple(map(int, v.split("."))):
            sys.exit("the manifest is not that of an earlier version %s" % o.update_from)
        maps = {f: h for f, h in big.items() if f.startswith("courses/")}
        if maps != {f: h for f, h in old.items() if f.startswith("courses/")}:
            sys.exit("the mountains have changed since %s: only the full setup will do" % o.update_from)
        left_out = set(maps)
        if "music.dat" in big and old.get("music.dat") == big["music.dat"]:
            left_out.add("music.dat")
            music = "keep"
        name = "Downhill-Update-%s-from-%s.exe" % (v, o.update_from)

    work = os.path.join(os.path.abspath(o.out), ".work-" + v)
    os.makedirs(work, exist_ok=True)
    put, gone, dirs = [], [], set()
    for f in files:
        win = f.replace("/", "\\")
        folder = os.path.dirname(f).replace("/", "\\")
        if folder:
            dirs.add(folder)
        gone.append('Delete "$INSTDIR\\%s"' % nsis(win))
        if f in left_out or f == "music.dat" or folder == "music":  # those two have rules of their own in Downhill.nsi
            continue
        put.append('SetOutPath "$INSTDIR%s"\nFile "%s"' % ("\\" + nsis(folder) if folder else "", nsis(os.path.join(stage, f))))
    put += ['Delete "$INSTDIR\\%s"' % nsis(r) for r in retired]
    gone += ['Delete "$INSTDIR\\%s"' % nsis(r) for r in retired]
    if "music.dat" not in files:
        gone.append('Delete "$INSTDIR\\music.dat"')
    gone += ['RMDir "$INSTDIR\\%s"' % nsis(d) for d in sorted(dirs, key=len, reverse=True)]  # only if empty
    open(os.path.join(work, "files.nsh"), "w", encoding="utf-8-sig").write("\n".join(put) + "\n")
    open(os.path.join(work, "unfiles.nsh"), "w", encoding="utf-8-sig").write("\n".join(gone) + "\n")

    total = sum(os.path.getsize(os.path.join(stage, f)) for f in files)
    bring = sum(os.path.getsize(os.path.join(stage, f)) for f in files if f not in left_out)
    out = os.path.join(os.path.abspath(o.out), name)
    defs = {"VERSION": v, "OUTFILE": out, "STAGE": stage, "WORK": work, "MUSIC_" + music.upper(): "",
            "TOTAL_KB": total // 1024, "NEED_KB": bring // 1024 + 50000,
            "ICON": os.path.join(HERE, "..", "Downhill.ico")}
    if o.update_from:
        defs["FROM"] = o.update_from
    if o.amd64:
        defs["AMD64"] = ""
    make = shutil.which("makensis") or sys.exit("makensis is not installed (apt install nsis)")
    subprocess.run([make, "-V2", "-INPUTCHARSET", "UTF8"] + ["-D%s=%s" % kv for kv in defs.items()] + [os.path.join(HERE, "Downhill.nsi")], check=True)
    shutil.rmtree(work)
    manifest = os.path.join(os.path.abspath(o.out), "maps-%s.txt" % v)
    if not o.update_from:
        with open(manifest, "w", newline="\n") as m:
            m.write("%s  version\n" % v + "".join("%s  %s\n" % (h, f) for f, h in big.items()))
    print("%s  %.1f MB (%.1f MB installed)" % (out, os.path.getsize(out) / 1e6, total / 1e6))
    print("sha256  " + sha(out))
    if not o.update_from:
        print(manifest + "  keep this: it is needed to make a small update later")


if __name__ == "__main__":
    main()
