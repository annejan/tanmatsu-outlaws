# Outlaws for the Tanmatsu

An engine for LucasArts' Outlaws (1997), on the way to the Tanmatsu badge. For now it is a program for the PC without a
window: it loads the levels, draws them at 400x200 in 256 colours without a GPU, and walks through them by a script.

There is no game yet: no enemies that act, no weapons, no sound. `SCOUT.md` says what is there and what is missing;
`NOTES.md` has the decisions and the results.

You need your own copy of the game. Nothing of it is in this repository.

    git submodule update --init
    cmake -S tools/host -B build/host -DCMAKE_BUILD_TYPE=RelWithDebInfo
    cmake --build build/host
    build/host/outlaws <folder with outlaws.lab> <script> <folder for the pictures>

The commands of a script are at the top of `tools/host/host.cpp`.

## Licence

GPL-2.0-only as a whole: walls, clipping and light are The Force Engine's (submodule, unchanged). The files that hold
none of its code are MIT. The rules of the file formats, of slopes and of the level scripts come from
[OutlawsVR](https://github.com/outlawshub-arch/OutlawsVR) (MIT, its copyright line is in each file that uses them).
