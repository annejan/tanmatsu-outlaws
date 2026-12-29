#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: MIT
"""Make tanmatsu.lab: the files of Outlaws that the badge needs, in one archive.

    pack.py <game folder> <out.lab> [LEVEL ...] [--no-sounds] [--without=<old.lab>]

Without a level: all of the campaign and the single missions. A file goes in
when a level names it, or a file that a level names does, and so on. The rest
of the list below goes in when no level is asked for: weapons, fonts, texts.
Left out: other languages, the taunts of multiplayer (what the outlaws shout
is in the same archive and goes in), its maps, the high resolution art, and
the levels' second copy in binary form. Every file begins
at a multiple of 512 bytes, so the card's controller reads it at once.

With --without only the files whose names the old archive does not have: as
tanmatsu2.lab beside it, a small copy in the place of a whole one.

Standard library only. It writes nothing but <out.lab>.
"""
import os
import re
import struct
import sys

import lab

LEVELS = ["HIDEOUT", "TOWN", "TRAIN", "CANYON", "MILL", "SIMMS", "MINER", "CLIFF", "RANCH",
          "TOWNEX", "CIVLWAR1", "CIVLWAR2", "WHARF", "ICECAVES", "VILLA", "OFFICE"]
TEXTS = {"LVT", "OBT", "INF", "ITM", "ATX", "PHY", "MSC", "RCS", "RCA", "TXT", "MSG", "LST"}
WHOLE_TYPES = ("PHY", "LAF", "MSG", "RCS", "RCA", "MSC", "LST")  # small, for the whole game
# The pictures of the game's own menus (ol_menu.cpp): no file names them.
MENUS = ("NMM", "MD220C", "MC220", "LOADMENU", "SAVEMENU", "VOLUMES", "NC2", "SMD216", "PARCH1")
SKIP = {"LVB", "OBB", "CHK", "RCM", "VER"}
# How files name each other without a type.
GUESS = {"LVT": ("PCX",), "ATX": ("PCX",), "OBT": ("ITM", "NWX"), "INF": ("WAV", "ITM"), "ITM": ("ITM", "WAV", "NWX", "PCX", "3DO"),
         "RCS": ("LVT", "PCX"), "RCA": ("LVT", "PCX")}


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    if len(args) < 2:
        sys.exit(__doc__)
    old = [a.split("=", 1)[1] for a in sys.argv[1:] if a.startswith("--without=")]
    pack(args[0], args[1], [a.upper() for a in args[2:]], "--no-sounds" not in sys.argv, old)


def pack(root, out, levels=(), sounds=True, without=()):
    files = {}  # name: archive, offset, size, type
    taunts = set()  # only when an item names them
    for path in lab.archives(root):
        taunt = os.path.basename(path).lower().startswith("oltaunt")
        for name, offset, size, kind in lab.read_dir(path):
            name = name.upper()
            if name not in files:
                files[name] = (path, offset, size, kind)
                if taunt:
                    taunts.add(name)
    if not files:
        sys.exit(f"no .lab files in {root}")

    def data(name):
        path, offset, size, _ = files[name]
        with open(path, "rb") as f:
            f.seek(offset)
            return f.read(size)

    whole = not levels
    want, todo = set(), []

    def add(name):
        kind = name.rsplit(".", 1)[-1]
        if name in files and name not in want and kind not in SKIP and (sounds or kind != "WAV"):
            want.add(name)
            todo.append(name)

    missing = [level for level in levels or LEVELS if level + ".LVT" not in files]
    if missing and (levels or "HIDEOUT" in missing):
        sys.exit(f"not in these .lab files: {', '.join(missing)}")
    if missing:
        print(f"Levels that this copy of the game does not have: {', '.join(missing)}")
    for level in levels or LEVELS:
        for kind in ("LVT", "OBT", "INF", "ITM", "MSC", "PHY"):
            add(f"{level}.{kind}")
    if whole:
        for name in MENUS:
            add(name + ".PCX")
        for name in files:
            if name.endswith(tuple("." + t for t in WHOLE_TYPES)) or (name.endswith(".ITM") and name[0] in "IN"):
                add(name)
        for name, (path, *_rest) in files.items():
            if name in taunts:
                continue
            if os.path.basename(path).lower().startswith("olweap") or name.endswith((".NWX", ".WAV", ".ITM")):
                add(name)
    while todo:
        name = todo.pop()
        kind = name.rsplit(".", 1)[-1]
        if kind not in TEXTS:
            continue
        for word in set(re.findall(rb"[^\s,;:\"]+", data(name))):
            word = word.decode("latin1").upper()
            if "." in word:
                add(word)
            for guess in GUESS.get(kind, ()):
                add(f"{word}.{guess}")

    for old in without:
        want -= {n.upper() for n, *_ in lab.read_dir(old)}
    names = sorted(want)
    pool, entries = b"", []
    for name in names:
        entries.append(len(pool))
        pool += name.encode("latin1") + b"\0"
    at = 16 + 16 * len(names) + len(pool)
    table, places = b"", []
    for name, where in zip(names, entries):
        at = (at + 511) // 512 * 512
        size = files[name][2]
        places.append(at)
        table += struct.pack("<III4s", where, at, size, files[name][3])
        at += size
    with open(out + ".part", "wb") as f:
        f.write(struct.pack("<4sIII", b"LABN", 0x10000, len(names), len(pool)) + table + pool)
        for name, place in zip(names, places):
            f.write(b"\0" * (place - f.tell()))
            f.write(data(name))
    os.replace(out + ".part", out)
    kinds = {}
    for name in names:
        k = kinds.setdefault(name.rsplit(".", 1)[-1], [0, 0])
        k[0] += 1
        k[1] += files[name][2]
    print(f"{out}: {len(names)} files, {os.path.getsize(out) / 1e6:.1f} MB")
    print("  " + ", ".join(f"{k} {n} ({b / 1e6:.2f} MB)" for k, (n, b) in sorted(kinds.items(), key=lambda x: -x[1][1])))


if __name__ == "__main__":
    main()
