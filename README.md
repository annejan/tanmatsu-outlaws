# Outlaws for the Tanmatsu

LucasArts' western shooter Outlaws (1997) on the [Tanmatsu](https://tanmatsu.cloud) badge: an ESP32-P4 without a
GPU. The engine is new. It uses the wall mathematics of [The Force Engine](https://github.com/luciusDXL/TheForceEngine)
and follows the rules that [OutlawsVR](https://github.com/outlawshub-arch/OutlawsVR) found in the game's files.

**This repository and the app hold nothing of the game. You need your own copy.**

| Version 0.1.0 | |
|---|---|
| In it | the campaign of nine levels, seven extra levels, all weapons and items, enemies, sound, the CDs' music, savegames |
| Not in it | the films between the levels, multiplayer, the training of the marshal, languages other than English |
| Played by hand on the badge | the first level, with the keyboard, a mouse and a controller |
| Tested by scripts only | all 16 levels on the PC; that the campaign can be played to its end was not tried |
| Speed | in the first level 45 to 58 pictures a second at 400x240, measured on the badge while it was played |

## The files on the SD card

One script makes the folder for the card from your game's folder. It needs Python 3.8 or later, and
[ffmpeg](https://ffmpeg.org/) for the music. It only reads the game's folder.

    git clone https://github.com/annejan/tanmatsu-outlaws
    cd tanmatsu-outlaws
    python3 tools/mkcard.py "<the game's folder>" outlaws

Then copy the new folder `outlaws` to the top of the SD card. It takes 125 MB:

    /outlaws/tanmatsu.lab                       68.7 MB: what the badge needs of the .lab files
    /outlaws/music/trk02a.ogg ... trk09b.ogg    15 tracks; without them there is no music

The game's folder, by edition:

| Edition | What to give the script | Tested? |
|---|---|---|
| Outlaws + Handful of Missions: Remaster, Steam | In Steam: right click on the game, Manage, Browse local files. The folder is `Outlaws Remastered`. | Yes, on Linux |
| The Remaster from another shop | The folder with `outlaws.lab` | No. It should hold the same files. |
| The older edition of Steam or GOG | The folder with `outlaws.lab`. Is there no folder `music` with files like `trk02a`? See "Music from another place". | No |
| The CDs of 1997 | Put the `.lab` files of both discs and of the installed game together in one new folder, and give that. The music is on the discs as audio tracks: see below. If both discs have a file of the same name, this cannot work yet. | No |

The script says which levels your copy does not have. The app shows them as "not on the card". On the PC the nine levels
of the campaign also ran without the Remaster's last patch file, `olpatch4.lab`, which may be close to the older editions.
If you try one of the untested editions, please open an issue and say how it went.

The script was not tried on Windows or macOS. On Windows it should be `py tools\mkcard.py "<the game's folder>" outlaws`.

You can also copy the game's own eleven `.lab` files to `/outlaws` (`outlaws`, `olgeo`, `olobj`, `oltex`, `olweap`,
`olsfx`, `oltaunt`, `olpatch1` to `olpatch4`). That takes 197 MB, and was tried on the PC only.

### Music from another place

`--music=<folder>` takes the tracks from a folder of your choice. Give each file the name `trk`, two digits, and `a` for
the first or `b` for the second disc: track 2 of the first disc is `trk02a.wav`. The game uses 02a to 08a and 02b to 09b.
FLAC, WAV, Ogg, MP3 and M4A will do.

## Keys

| | Badge or USB keyboard | Controller (USB) |
|---|---|---|
| Walk | Arrows, W and S | Left stick |
| Turn | Arrows, mouse | Right stick |
| Step aside | A and D | Left stick |
| Run | Shift | L1, or left stick down |
| Jump | Middle space bar | A |
| Crouch, swim down | C | B |
| Open, push | E, Enter | X |
| Fire | Left space bar | Right trigger |
| The other way to fire | Right space bar | Left trigger |
| Load the weapon | R | Y |
| Weapon | 1 to 9, Q: next | R1: next, Select: before |
| Choose an item | I | D-pad left and right |
| Use the item | U | D-pad up |
| Lantern | L | D-pad down |
| Look up and down | T and G, F: ahead | Right stick, its button |
| Menu | Esc | Start |
| Leave the game | Power button | In the menu |

"Keys" in the menu shows the same list.

## Savegames and settings

The game writes to `/outlaws` on the card: `outlaws.cfg` with the settings, `save0.ols` to `save8.ols` with the
savegames, up to about 0.5 MB each. It saves by itself in `save0.ols` at the start of a level and when you leave. "Go on" in the
start menu takes the newest savegame.

A savegame belongs to the level as your edition has it. With files of another edition the app refuses it, and says so.
Every savegame carries the number of its format. A later version of the app reads the format of 0.1.0, or shows "(of
another version)" and does not write over it by itself: an automatic one goes to `save0-other.ols`.

## When something goes wrong

After a crash the badge goes back to the launcher. Please open an issue with the level and what you did.
A file `/outlaws/startcheck.txt` with a number in it makes the app show the first level for that many seconds, write
`startcheck-done.txt` and leave.

## Build

    make submodules
    make badgelink                          # once: the tool that talks to the badge
    make build DEVICE=tanmatsu RELEASE=1    # needs ESP-IDF 6.0.2
    make install DEVICE=tanmatsu RELEASE=1
    make run DEVICE=tanmatsu RELEASE=1

Without `RELEASE=1` it is a test build, an app of its own beside the released one. It writes `outlaws-log.txt` to the
card, runs the measuring script `autorun.txt` when there is one, and writes a profile when it leaves.

The game also builds as a program for the PC without a window. It plays from a script and writes pictures; the commands are
at the top of `tools/host/host.cpp`.

    cmake -S tools/host -B build/host -DCMAKE_BUILD_TYPE=RelWithDebInfo
    cmake --build build/host
    build/host/outlaws <folder with the .lab files> <script> <folder for the pictures>

After a build for the badge, which fetches the badge's libraries, there is also `build/host/badge_test <folder>`: it drives
the app's menus, keys and savegames by a scripted keyboard, then by a scripted controller. The folder holds a copy of the
card's folder `outlaws`; the test writes and deletes savegames in it.

`NOTES.md` tells how the port works and what was measured, `SCOUT.md` what the game's files hold.

## Licence

The program as a whole is under the GNU General Public License, version 2 only.

| Part | Licence |
|---|---|
| The Force Engine (submodule, unchanged): walls, clipping, light | GPL-2.0-only |
| This port | MIT where a file has none of The Force Engine's code, else GPL-2.0; each file says which |
| Rules of the file formats, slopes, level scripts and enemies, from OutlawsVR | MIT |
| stb_vorbis by Sean Barrett | MIT |
| tanmatsu-port-kit (submodule) | MIT, BSD-2-Clause, Unlicense OR CC0-1.0; the menu's letters OFL-1.1 |

`LICENSE` has the details, also of the linked libraries. `tools/reuse-check.sh` checks that every file has a licence.

Outlaws is a trademark of Lucasfilm Ltd. This port is not made, endorsed or supported by Lucasfilm, LucasArts, Disney, the
makers of the Remaster, The Force Engine team or the makers of OutlawsVR.
