#!/usr/bin/env python3
"""Packs the game's soundtrack into music.dat, which Music.h reads (readPack).

    python3 musicpack.py MUSIC_FOLDER music.dat [--music-md windows/MUSIC.md]

Only songs listed in windows/MUSIC.md go in: any other file stops the tool. tracks.txt gives titles and artists
("file.mp3 | Title | Artist"). The songs' bytes are copied unchanged. music.dat is for the installer only, never for git.

"DHM1", u32 count; per song u16 length + file name, u16 length + title, u16 length + artist (UTF-8),
u64 offset from the start of the file, u64 size; then the songs. Little endian.
"""
import argparse, os, re, struct, sys

PLAYABLE = (".mp3", ".ogg", ".wav", ".flac")
IGNORED = ("desktop.ini", "thumbs.db", ".ds_store")


def listed(path):
    """Pixabay number -> (title, artist), from the table in MUSIC.md"""
    songs = {}
    for line in open(path, encoding="utf-8"):
        m = re.match(r"\|\s*\[(.+?)\]\(https://pixabay\.com/\S+?\)\s*\|\s*(.+?)\s*\|\s*(\d+)\s*\|", line)
        if m:
            songs[m[3]] = (m[1], m[2])
    return songs


def labels(folder):
    out = {}
    for d in (folder, os.path.join(folder, "menu")):
        p = os.path.join(d, "tracks.txt")
        if os.path.isfile(p):
            for line in open(p, encoding="utf-8-sig", errors="replace"):
                f = [x.strip() for x in line.split("|")]
                if len(f) >= 2 and f[0] and not f[0].startswith("#"):
                    out[f[0].lower()] = (f[1], f[2] if len(f) > 2 else "")
    return out  # entries for files that are not there are simply never asked for


def collect(folder, songs):
    found, wrong = {}, []
    for root, dirs, files in os.walk(folder):
        for name in files:
            rel = os.path.relpath(os.path.join(root, name), folder).replace("\\", "/")
            top = rel.split("/")
            if name.lower() in IGNORED or name.lower() == "tracks.txt":
                continue
            stem, ext = os.path.splitext(name)
            m = re.search(r"(?:^|-)(\d+)$", stem)
            number = m[1] if m else None
            here = len(top) == 1 or (len(top) == 2 and top[0].lower() == "menu")
            if not here or ext.lower() not in PLAYABLE or number not in songs:
                wrong.append(rel + ": not a song listed in MUSIC.md")
            elif number in found:
                wrong.append(rel + ": the same song twice")
            else:
                found[number] = os.path.join(root, name)
    return found, wrong


def check(path, sources=None):
    """The reader's own rules (Music.h, readPack): one bad entry drops the whole pack. Returns the names."""
    length = os.path.getsize(path)
    names = []
    with open(path, "rb") as f:
        def take(n):
            b = f.read(n)
            if len(b) != n:
                raise ValueError("the pack ends early")
            return b

        def word():
            return take(struct.unpack("<H", take(2))[0]).decode("utf-8")

        magic, count = struct.unpack("<4sI", take(8))
        if magic != b"DHM1" or count > 4096:
            raise ValueError("not a pack")
        table = []
        for _ in range(count):
            name, title, artist = word(), word(), word()
            offset, size = struct.unpack("<QQ", take(16))
            if offset > length or size > length - offset or not 0 < size < 1 << 28:
                raise ValueError("bad entry: " + name)
            if not name or "\0" in name or "/" in name or "\\" in name or not name.lower().endswith(PLAYABLE):
                raise ValueError("bad name: " + name)
            table.append((name, offset, size))
            names.append(name)
        if len({n.lower() for n in names}) != len(names):
            raise ValueError("two songs of one name")
        for name, offset, size in table:
            if sources:
                f.seek(offset)
                with open(sources[name], "rb") as s:
                    if take(size) != s.read():
                        raise ValueError("bytes differ: " + name)
    return names


def pack(folder, out, music_md, quiet=False):
    songs = listed(music_md)
    if not songs:
        sys.exit("no songs found in " + music_md)
    found, wrong = collect(folder, songs)
    if wrong:
        sys.exit("nothing packed:\n  " + "\n  ".join(wrong))
    for n, (title, artist) in songs.items():
        if n not in found:
            print("missing: %s by %s (%s)" % (title, artist, n))
    if not found:
        sys.exit("no songs in " + folder)
    told = labels(folder)
    entries = []
    for number, path in sorted(found.items(), key=lambda kv: os.path.basename(kv[1]).lower()):
        name = os.path.basename(path)
        title, artist = told.get(name.lower(), songs[number])
        words = [s.encode("utf-8") for s in (name, title, artist)]
        entries.append((name, path, words, os.path.getsize(path)))
    head = 8 + sum(sum(2 + len(w) for w in e[2]) + 16 for e in entries)
    with open(out, "wb") as f:
        f.write(struct.pack("<4sI", b"DHM1", len(entries)))
        offset = head
        for name, path, words, size in entries:
            for w in words:
                f.write(struct.pack("<H", len(w)) + w)
            f.write(struct.pack("<QQ", offset, size))
            offset += size
        for name, path, words, size in entries:
            with open(path, "rb") as s:
                f.write(s.read())
    check(out, {e[0]: e[1] for e in entries})
    if not quiet:
        print("%s: %d songs, %.1f MB, checked" % (out, len(entries), os.path.getsize(out) / 1e6))
    return len(entries)


if __name__ == "__main__":
    a = argparse.ArgumentParser()
    a.add_argument("folder")
    a.add_argument("out")
    a.add_argument("--music-md", default=os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "MUSIC.md"))
    n = a.parse_args()
    pack(n.folder, n.out, n.music_md)
