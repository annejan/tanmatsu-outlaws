#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: MIT
"""Make the folder for the SD card from your own copy of Outlaws.

    mkcard.py <game folder> <new folder> [--music=<folder>] [--no-music]
                                         [--no-films] [--only-films]

<game folder> has outlaws.lab, olgeo.lab and the other .lab files. <new folder>
gets tanmatsu.lab, music/ and films/: copy it to the SD card as /outlaws.

The music is taken from the folder music of the game folder, or from the one
that --music= names: one file for each track of the two CDs, trk02a to trk09b,
as .flac, .wav, .ogg, .mp3 or .m4a. trk02a is track 2 of the first disc, trk02b
of the second. The program ffmpeg makes Ogg Vorbis of them.

The films are taken from the folder movies of the Remaster. ffmpeg makes files of
them that the badge can play, some 500 MB together, and that takes long. The game
plays without them, with some of them, and with them added later: --no-films
leaves them out, --only-films makes nothing else in the same <new folder>.

What is there already is not made again. The game folder is only read.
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


def folder_of(game, name):
    """The folder of that name in the game folder, in small letters or capitals."""
    for n in os.listdir(game):
        if n.lower() == name and os.path.isdir(os.path.join(game, n)):
            return os.path.join(game, n)
    return os.path.join(game, name)


def subtitles(path, to):
    """The .srt file in the letters that the game's fonts have."""
    with open(path, "rb") as f:
        text = f.read().decode("utf-8-sig", "replace")
    for old, new in (("\u2018", "'"), ("\u2019", "'"), ("\u201c", '"'), ("\u201d", '"'), ("\u2013", "-"), ("\u2014", "-"), ("\u2026", "...")):
        text = text.replace(old, new)
    with open(to, "wb") as f:
        f.write(re.sub(r"<[^<>]*>", "", text).encode("latin-1", "replace"))


def english(path):
    """The number of the English sound track among the sound tracks."""
    if shutil.which("ffprobe"):
        said = subprocess.run(["ffprobe", "-v", "error", "-select_streams", "a", "-show_entries", "stream_tags=language", "-of", "csv=p=0", path],
                              capture_output=True, text=True).stdout.split()
        for i, language in enumerate(said):
            if language.startswith("en"):
                return i
    return 0


def films(source, out):
    """Films for the badge's JPEG decoder: whole blocks of 16 pixels, 4:2:0,
    the usual Huffman tables. True when all went well."""
    names = sorted(n for n in os.listdir(source) if n.lower().endswith(".webm")) if os.path.isdir(source) else []
    if not names:
        print(f"No films: {source} has none. Only the Remaster has them; the game plays without.")
        return True
    if not shutil.which("ffmpeg"):
        print("No films: the program ffmpeg is not installed. The game plays without; add them later with --only-films.")
        return True
    os.makedirs(out, exist_ok=True)
    bad = 0
    for name in names:
        path, base = os.path.join(source, name), os.path.splitext(name)[0]
        to = os.path.join(out, base.lower() + ".avi")
        text = [n for n in os.listdir(source) if n.lower() == base.lower() + ".srt"]
        if text:
            subtitles(os.path.join(source, text[0]), os.path.join(out, base.lower() + ".srt"))
        if os.path.exists(to):
            print(f"{base.lower()}.avi is there already")
            continue
        part = to + ".part"
        done = subprocess.run(["ffmpeg", "-nostdin", "-v", "error", "-y", "-i", path, "-map", "0:v:0", "-map", f"0:a:{english(path)}?", "-map_metadata", "-1",
                               "-vf", "scale=640:480:force_original_aspect_ratio=decrease:flags=lanczos,pad=640:480:-1:-1", "-r", "12",
                               "-c:v", "mjpeg", "-pix_fmt", "yuvj420p", "-huffman", "default", "-q:v", "5",
                               "-c:a", "adpcm_ima_wav", "-ar", "22050", "-ac", "2", "-f", "avi", part])
        if done.returncode:
            print(f"{path}: ffmpeg could not convert this one")
            bad += 1
            if os.path.exists(part):
                os.remove(part)
            continue
        os.replace(part, to)
        print(f"{base.lower()}.avi {os.path.getsize(to) / 1e6:.1f} MB", flush=True)
    return not bad


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    options = [a for a in sys.argv[1:] if a.startswith("--")]
    if len(args) != 2 or any(o not in ("--no-music", "--no-films", "--only-films") and not o.startswith("--music=") for o in options):
        sys.exit(__doc__)
    game, out = args
    if not os.path.isdir(game):
        sys.exit(f"{game}: there is no such folder")
    if os.path.exists(out) and os.path.samefile(game, out):
        sys.exit("The new folder must be another one than the game's.")
    os.makedirs(out, exist_ok=True)
    ok = True
    if "--only-films" not in options:
        pack.pack(game, os.path.join(out, "tanmatsu.lab"))
        if "--no-music" not in options:
            named = [o.split("=", 1)[1] for o in options if o.startswith("--music=")]
            ok = music(named[-1] if named else folder_of(game, "music"), os.path.join(out, "music"))
    if "--no-films" not in options:
        ok = films(folder_of(game, "movies"), os.path.join(out, "films")) and ok
    print(f"\nCopy the folder {out} to the SD card. Its name there must be outlaws.")
    sys.exit(0 if ok else 1)


if __name__ == "__main__":
    main()
