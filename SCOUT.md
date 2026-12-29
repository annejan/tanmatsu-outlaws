# SCOUT: Outlaws (LucasArts, 1997) on the Tanmatsu

Each claim has a mark: **[M]** measured or counted from the owner's files or from code that ran, **[R]** read in source
code, **[G]** a guess or an estimate.

## Judgement

**Feasible.** The picture, the memory and the data are within reach of the badge. The hard part is not the renderer. It
is the game itself: The Force Engine (TFE) has no Outlaws game code at all, so enemies, weapons, inventory, pickups,
bosses, menus, saves and the level flow must be written. OutlawsVR has almost all of those rules under MIT, but
interwoven with Unreal and with VR.

It is a much larger port than Dark Forces was: there the game was finished and we made it fit. Here we finish the game.

Hardest parts, in order:

1. Enemies, bosses and weapons (rules exist, code must be written again without Unreal).
2. One renderer that does slopes, two adjoins in one wall and vertical adjoins, at a good speed.
3. Speed of sloped floors and of outdoor levels with up to 1.8 times the walls of Dark Forces.

## The data

The Steam build is 24246185, complete (StateFlags 4), 7.4 GB, 157 files [M].

- `outlaws.lab`, `olgeo.lab`, `olobj.lab`, `oltex.lab`, `olweap.lab`, `olsfx.lab`, `oltaunt.lab`, `olpatch1.lab` to
  `olpatch4.lab`: 197 MB together, the 8-bit game: PCX textures with palettes, NWX sprites, LVT/LVB levels [M]. That
  they are the 1997 files is likely (version file "2.0 MD, RC 6"), not checked against a 1997 disc [G]. `olpatch4`
  has the levels again, saved by another version of the editor, and new textures: a later patch [M].
- `olremaster1.lab` (2.8 GB) is the new art: 337 SPX and 1445 HDX files [M]. The two that I opened are "SPRX"
  containers in BC7 with mipmaps, for example 208x296 for a sprite frame [M]. The badge does not need it. `olsfxhd`,
  `oltaunthd`: new sounds, not needed.
- `*.kpf`: menus and extras of the remaster, 2.6 GB. Not opened, not needed.
- `music/`: 15 FLAC files, 3819 s together; the one looked at is 44100 Hz stereo [M]. `movies/`: 12 films, 1365 s; the
  one looked at is VP9 640x480 at 12 pictures a second [M].

What the card needs:

| Files | Size | Note |
|---|---|---|
| the 11 LAB files | 197 MB | `olsfx` and `oltaunt` are 51 MB of it; unused maps in it do no harm |
| music | 340 MB as FLAC | or convert to MP3/Ogg, about 45 MB at 96 kbit/s [G] |
| films | 1.3 GB as they are | the P4 cannot decode VP9 in time [G]; convert on the PC, or skip. The story can be played without them |

The campaign is in `OUTLAWS.RCS` [M]: hideout, town (LEVELHD names townex beside it, probably for the hard setting [G]),
train, canyon, mill, simms, miner, cliff, ranch, with a film before each. The extra missions are RCA files: civlwar1
and 2, icecaves, villa, wharf, and the marshal training (office; the `sh*` levels probably follow it [G]).

### The levels [M]

Dark Forces' largest level has 449 sectors and 3648 walls, its smallest 218 and 2015.

| Level | Sectors | Walls | Sloped floors / ceilings | Vertical adjoins | Second adjoins | Objects | Textures, cropped |
|---|---|---|---|---|---|---|---|
| HIDEOUT (first) | 434 | 3817 | 23 / 32 | 8 | 48 | 489 | 0.9 MB |
| TOWN | 611 | 6177 | 30 / 48 | 12 | 177 | 436 | 1.0 MB |
| TOWNEX | 635 | 6475 | 32 / 48 | 12 | 292 | 450 | 1.0 MB |
| TRAIN | 689 | 5700 | 0 | 0 | 502 | 265 | 1.9 MB |
| CANYON | 191 | 1995 | 73 / 30 | 42 | 61 | 655 | 0.6 MB |
| MILL | 611 | 5779 | 34 / 4 | 150 | 30 | 352 | 1.1 MB |
| SIMMS | 332 | 3680 | 30 / 60 | 10 | 147 | 290 | 1.1 MB |
| MINER | 504 | 4675 | 54 / 46 | 2 | 186 | 540 | 0.5 MB |
| CLIFF | 370 | 3691 | 77 / 53 | 30 | 40 | 429 | 1.1 MB |
| RANCH | 684 | 6081 | 52 / 22 | 0 | 215 | 440 | 1.3 MB |
| CIVLWAR2 (extra) | 915 | 7587 | 75 / 32 | 18 | 235 | 553 | below 2 MB |
| WHARF (extra) | 820 | 8048 | 106 / 77 | 62 | 75 | 570 | below 2 MB |

- 45 of the 640x480 PCX files hold a wall picture of 32x64 to 128x64 in the corner. As they are they take 11 MB in
  TOWN; cropped, about 0.2 MB.
- INF: 1765 classes: STANDARD trigger 421, MORPH_MOVE 287, SCROLL_FLOOR 273, MOVE_FLOOR 197, MORPH_SPIN 173,
  MOVE_CEILING 124, CHANGE_LIGHT 66, SINGLE 59, VELOCITY 57, SCROLL_WALL 56, EXPLODE 24, SLOPE 13, others 15.
- ITM: 606 items. FUNC: BGY_New 132 (the plain enemies share one function), Gen_New 126 (generators of effects,
  sounds, items), Inv_* about 145, 9 weapon handlers, some 20 bosses and people with their own function.
- Sprites: 338 NWX files, 21 MB, each frame has one cell. 3559 cells are stored by column, 605 by row.
- Sounds: 1475 WAV files, nearly all 11025 Hz mono, 8 or 16 bits.
- Colour maps: the one looked at is a PCX of 256x128: four banks (normal, red, blue, yellow) of 32 light levels, the
  same use as Dark Forces' CMP files.

## What The Force Engine does for Outlaws

Its `outlaws` branch (6eb608f, 2025-09-01) is older than the v1.22.420 of our Dark Forces port, and a comparison of the
two trees [R] shows only this:

- `rslope.cpp`: 90 lines that keep a slope's plane; the level loader reads SLOPEDFLOOR and SLOPEDCEILING. The game's
  renderer and collision do not use them. `outlawsMain.cpp` is stubs. No LVT reader in the game's level loader.
- `labArchive.cpp` reads LAB files (also in v1.22.420). The rest differs because the branch is behind.

So: use v1.22.420, not the branch. What the engine gives us is the Jedi engine of 1995: sector and wall structures, wall
clipping and sorting, the lighting, moving walls, INF elevators and triggers, collision, the memory regions.

| Part | State in TFE [R] | Work |
|---|---|---|
| LAB, PCX, NWX | LAB reader; PCX and NWX not in the game code | small, formats known |
| LVT (text) | not in the game code | small. LVB (binary) is not needed: every campaign level has an LVT |
| Slopes | plane only, in the branch | renderer, collision, sprites on slopes |
| Second adjoin (DADJOIN) | not in the renderer | a wall with two openings; collision |
| Vertical adjoin (VADJOIN) | not in the renderer | floor or ceiling as a window; falling through, water |
| Floors that are not 64x64 | no: masks are fixed at 64 | new span loop with texture angle and size |
| INF | Dark Forces' set; same grammar | keys (OBJECT), wall ids, VELOCITY, SLOPE_*, EXPLODE, messages by id |
| ITM, OBT | none | small reader; each FUNC is game code |
| Enemies, weapons, inventory | only Dark Forces' | write; rules from OutlawsVR |
| Music, films | iMuse; no CD tracks seen | a track player with the MSC cues; films last or never |
| Menus, map, HUD, saves | Dark Forces' | write |

## What OutlawsVR gives (6e194c9, 2026-11-10, MIT)

197,951 lines [M]. I read the format readers, the level and geometry rules, the INF header and the start of the INF
runtime, and the head of the enemy code; not the rest.

- **Can be used almost as it is** (C++ with Unreal's containers and strings): `OutlawsFormats` (PCX, NWX, LAF fonts,
  ATX, 3DO, ITM), `OutlawsLevel` (LVT, OBT, slopes, texture frames of sloped floors), `OutlawsInf` and
  `OutlawsInfRuntime` (1525 lines: elevators, triggers, keys, scrolls, lights, slope elevators, messages).
- **Rules to write again**: `OutlawsGeometry` (which band of a wall gets which texture, offset and sky), `OutlawsEnemy`
  (states, decision matrix, defaults, difficulty; 29 lines cite addresses in the original program), weapons (their
  numbers come from the ITM files), generators, bosses, damage, secrets, level end.
- **Not useful**: hands, held guns, co-op, matches, the menus.
- How complete: its INF class list has every class that the levels use [R]. Enemies, bosses, items and the campaign are
  there by its README ("v0.95, public beta"); I did not test it.
- Some behaviour was changed on purpose for VR (enemy pace, taunts). The comments say where.

## Licence

TFE is GPL-2.0-only, so the app is GPL-2.0-only, with OutlawsVR's MIT parts and notice inside [R]. As with Dark Forces
there is ESP-IDF's Apache-2.0 beside it; the owner accepted that for that port. OutlawsVR says that no code from TFE or
LawMaker is in it [R].

Another way exists: a renderer and collision of our own with OutlawsVR's rules would make an MIT app without TFE. It is
more work now, and TFE's wall sorting and clipping are proven on the badge. Files that take nothing from TFE can be MIT
from the start, which keeps this open.

## Memory on the badge (32 MB PSRAM)

| Part, for TOWNEX | Size |
|---|---|
| Textures, 8 bits, cropped | 1.0 MB [M] |
| Sprites, compressed as in the file | 2.4 MB, weapons 0.8 MB [M] |
| Sounds | 3.6 MB + 0.6 MB [M], less when loaded at first use |
| Sectors and walls (300 bytes a wall) | about 2.5 MB [G] |
| Engine, picture buffers, stacks | 5 to 7 MB [G]; Dark Forces leaves 15.8 to 19 MB free without its file cache [R, its NOTES.md] |
| **Total** | **about 17 MB [G]** |

MINER has the most sprites (4.7 MB) and sounds (6.4 MB) of the campaign: about 20 MB. It fits, with room for the 6 MB
file cache that made Dark Forces load two to three times faster.

## Speed

Dark Forces draws 400x200 at the limit of 60 pictures a second; its slowest measured view takes 13.8 ms [R, measured on
the badge, tanmatsu-darkforces NOTES.md].

Against that: up to 1.8 times the walls, wide outdoor views, textures up to 256x256 that miss the cache more, and sloped
floors with a division every few pixels. Estimate: 25 to 40 pictures a second at 400x200, the worst outdoor views near
20 [G]. The first thing to measure on the badge is a still camera in HIDEOUT, TOWN and CANYON.

After the PC build: a view visits 10 to 500 sectors, and more than 1,500 from one roof in TOWNEX that looks over the whole
town. On the PC a picture takes 0.11 to 0.16 ms on average for each level; the worst of all views took 2.1 ms (that
roof) and 0.3 to 1.3 ms in the other levels [M]. So the worst view costs about ten times the average: on the badge the
number of sectors must have a limit, or the far ones a cheaper way. A PC time says nothing about PSRAM; the estimate
stays a guess.

## The way there

Steps 1 and 2 are done on the PC (see NOTES.md).

1. PC build without a window: open the LAB files, load HIDEOUT, draw walls, floors, sky and sprites; then slopes, second
   and vertical adjoins; compare all levels for holes.
2. Walking with collision, slopes, water; INF: doors, lifts, switches.
3. The same renderer on the badge with a fixed camera: speed and memory. **Decide here whether to go on.**
4. Weapons, enemies, pickups, keys, HUD. Then sounds and music. Then menus, saves, the campaign.
