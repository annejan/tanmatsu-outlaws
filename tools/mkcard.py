#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: MIT
"""Make the folder for the SD card from your own copy of Outlaws.

    mkcard.py <game folder> <new folder> [--music=<folder>] [--no-music]

<game folder> has outlaws.lab, olgeo.lab and the other .lab files. <new folder>
gets tanmatsu.lab and music/: copy it to the SD card as /outlaws.

The music is taken from the folder music of the game folder, or from the one
that --music= names: one file for each track of the two CDs, trk02a to trk09b,
as .flac, .wav, .ogg, .mp3 or .m4a. trk02a is track 2 of the first disc, trk02b
of the second. The program ffmpeg makes Ogg Vorbis of them.

A track that is there already is not made again. The game folder is only read.
"""
import os
import re
import shutil
import subprocess
import sys

import pack

KINDS = (".flac", ".wav", ".ogg", ".mp3", ".m4a")


def tracks(folder):
    found = {}
    for name in sorted(os.listdir(folder)):
        base, kind = os.path.splitext(name.lower())
        if re.fullmatch(r"trk\d\d[ab]", base) and kind in KINDS:
            found.setdefault(base, os.path.join(folder, name))
    return found


def music(source, out):
    """True when all went well."""
    found = tracks(source) if os.path.isdir(source) else {}
    if not found:
        print(f"No music: {source} has no files like trk02a.flac. The game plays without it.")
        return False
    if not shutil.which("ffmpeg"):
        print("No music: the program ffmpeg is not installed. Install it and start this again.")
        return False
    os.makedirs(out, exist_ok=True)
    bad = 0
    for base, path in found.items():
        to = os.path.join(out, base + ".ogg")
        if os.path.exists(to):
            print(f"{base}.ogg is there already")
            continue
        part = to + ".part"
        done = subprocess.run(["ffmpeg", "-nostdin", "-v", "error", "-y", "-i", path, "-map", "0:a:0", "-map_metadata", "-1",
                               "-ac", "2", "-ar", "44100", "-c:a", "libvorbis", "-q:a", "4", "-f", "ogg", part])
        if done.returncode:
            print(f"{path}: ffmpeg could not convert this one")
            bad += 1
            if os.path.exists(part):
                os.remove(part)
            continue
        os.replace(part, to)
        print(f"{base}.ogg {os.path.getsize(to) / 1e6:.1f} MB")
    return not bad


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    options = [a for a in sys.argv[1:] if a.startswith("--")]
    if len(args) != 2 or any(o != "--no-music" and not o.startswith("--music=") for o in options):
        sys.exit(__doc__)
    game, out = args
    if not os.path.isdir(game):
        sys.exit(f"{game}: there is no such folder")
    if os.path.exists(out) and os.path.samefile(game, out):
        sys.exit("The new folder must be another one than the game's.")
    os.makedirs(out, exist_ok=True)
    pack.pack(game, os.path.join(out, "tanmatsu.lab"))
    ok = True
    if "--no-music" not in options:
        named = [o.split("=", 1)[1] for o in options if o.startswith("--music=")]
        places = named or [os.path.join(game, n) for n in os.listdir(game) if n.lower() == "music"]
        ok = music(places[-1] if places else os.path.join(game, "music"), os.path.join(out, "music"))
    print(f"\nCopy the folder {out} to the SD card. Its name there must be outlaws.")
    sys.exit(0 if ok else 1)


if __name__ == "__main__":
    main()
