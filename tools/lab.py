#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: MIT
"""List or extract Outlaws LAB archives.

lab.py ls <game folder|file.lab>             name, size, archive (all copies)
lab.py types <game folder>                   sizes per archive and file type
lab.py x <game folder|file.lab> <out> <name|*.ext>...   extract; patches win
"""
import collections, fnmatch, os, struct, sys

ORDER = ["olpatch4", "olpatch3", "olpatch2", "olpatch1", "olobj", "oltex", "olweap", "olgeo",
         "outlaws", "olsfx", "oltaunt"]
# The remaster's own archives; not in the default order because of their size.
REMASTER = ["olremaster1", "olsfxhd", "oltaunthd"]


def read_dir(path):
    with open(path, "rb") as f:
        magic, _version, count, pool_size = struct.unpack("<4sIII", f.read(16))
        assert magic == b"LABN", path
        entries = f.read(16 * count)
        pool = f.read(pool_size)
    for i in range(count):
        name, offset, size, kind = struct.unpack_from("<III4s", entries, i * 16)
        yield pool[name:pool.index(b"\0", name)].decode("latin1"), offset, size, kind


def archives(root):
    if os.path.isfile(root):
        return [root]
    names = ORDER + (REMASTER if "OL_REMASTER" in os.environ else [])
    there = {n.lower(): os.path.join(root, n) for n in os.listdir(root)}  # a CD may say OUTLAWS.LAB
    return [there[n + ".lab"] for n in names if n + ".lab" in there]


def main():
    cmd, root = sys.argv[1:3]
    if cmd == "ls":
        for a in archives(root):
            for n, _, s, _ in read_dir(a):
                print(f"{s:9d} {os.path.basename(a)[:-4]:12s} {n}")
    elif cmd == "types":
        os.environ["OL_REMASTER"] = "1"
        for a in archives(root):
            t = collections.defaultdict(lambda: [0, 0])
            for n, _, s, _ in read_dir(a):
                e = t[n.rsplit(".", 1)[-1].upper()]
                e[0] += 1
                e[1] += s
            print(os.path.basename(a), " ".join(f"{k}:{c}/{s//1024}K" for k, (c, s) in
                                                 sorted(t.items(), key=lambda x: -x[1][1])))
    elif cmd == "x":
        out, pats = sys.argv[3], [p.upper() for p in sys.argv[4:]]
        os.makedirs(out, exist_ok=True)
        seen = set()
        for a in archives(root):
            with open(a, "rb") as f:
                for n, o, s, _ in read_dir(a):
                    u = n.upper()
                    if u in seen or "/" in u or "\\" in u or not any(fnmatch.fnmatchcase(u, p) for p in pats):
                        continue
                    seen.add(u)
                    f.seek(o)
                    with open(os.path.join(out, u), "wb") as g:
                        g.write(f.read(s))
        print(len(seen), "files")


if __name__ == "__main__":
    main()
