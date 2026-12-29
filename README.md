# Outlaws for the Tanmatsu

An engine for LucasArts' Outlaws (1997) on the Tanmatsu badge (ESP32-P4, no GPU). It plays the campaign and the extra
levels: outlaws, nine weapons, items, the lantern, the rifle's scope, sound, the CD's music, savegames. The same game also
builds as a program for the PC without a window, which plays from a script and writes pictures.

It is a test version: it has not run on a badge yet, and there are no cutscenes. `NOTES.md` says what is missing and what
was measured, `SCOUT.md` what the game's files hold.

You need your own copy of the game. Nothing of it is in this repository.

    git submodule update --init
    cmake -S tools/host -B build/host -DCMAKE_BUILD_TYPE=RelWithDebInfo
    cmake --build build/host
    build/host/outlaws <folder with outlaws.lab> <script> <folder for the pictures>

The commands of a script are at the top of `tools/host/host.cpp`.

## On the badge

`tools/pack.py` makes one file, `tanmatsu.lab`, of what the badge needs from the game's folder. On the SD card:

    /outlaws/tanmatsu.lab
    /outlaws/music/trk02a.ogg ... trk09b.ogg    the tracks of the two CDs, 44100 a second; without them it is silent

The game writes `outlaws.cfg` (the settings) and `save0.ols` to `save8.ols` there. `save0` is written by the game itself, at
the start of a level and when you leave; "Go on" in the start menu takes the newest one.

The menus, keys and savegames are tested on the PC by `tools/host/badge/badge_test.cpp`, by keys alone and by a gamepad
alone.

## Licence

GPL-2.0-only as a whole: walls, clipping and light are The Force Engine's (submodule, unchanged). The files that hold
none of its code are MIT. The rules of the file formats, of slopes and of the level scripts come from
[OutlawsVR](https://github.com/outlawshub-arch/OutlawsVR) (MIT, its copyright line is in each file that uses them).
