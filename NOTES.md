# NOTES

## Where it stands

A PC program without a window (`tools/host`) loads any campaign level from the owner's files, draws it at 400x200 in 256
colours, runs its script (INF) and lets a player's body walk through it. Nothing has run on the badge.

## Sources

| What | Commit | Licence | Use |
|---|---|---|---|
| The Force Engine v1.22.420 | cc25205c, submodule, unchanged | GPL-2.0-only | wall clipping, sorting, camera, light: 8 files |
| The Force Engine, branch `outlaws` | 6eb608f6 | GPL-2.0-only | read only: slope planes, LAB reader |
| OutlawsVR | 6e194c9e | MIT | file formats, texture rules, slopes, INF rules, body numbers |

The last two are read in `ref/`, which git ignores.

## Decisions

- **The game's level is our own structure, not TFE's.** TFE's `RSector` has no second adjoin, no vertical adjoin and no
  slope, and its loader reads another format. Only the wall mathematics is TFE's (`wall_process()`, `wall_mergeSort()`,
  camera, `computeLighting()`); the drawing of columns, sloped spans, openings, fences, sky and sprites is new.
- **A sector is drawn into a window**: a top and a bottom row for each column. A wall cuts each column in ceiling, wall
  and floor; each opening (adjoin, second adjoin, vertical adjoin) is a window for the next sector. Slopes, rooms above
  rooms and water need nothing more than that.
- **Textures**: by column, the bottom pixel first, cropped, at most the size that the level counts in.
- **The script moves the level itself**: heights, corners, texture offsets and light are changed in `ol_level`, and the
  renderer and the collision read them from there. No second copy.
- **The player is a circle** (radius 1.3, height 5.8, eye 5.2 units) that asks which sectors it touches through the
  openings that it fits.

## Rules found by running into them

- A door without a script (sector flag 0x100) has no wall marked as moving: all its corners move, and those of the hole
  in the room around it. The hideout's RHSECRET has the leaf marked and its hole not.
- A door that swings toward the player pushes the player aside. If there is no room it waits.
- Spin angles count against the clock, seen from above; the yaw of an object with the clock.

## Results (PC, 2026-12-29)

- **Holes**: every usable sector, 8 directions, drawn twice with another colour under it; what differs was not drawn. 0
  holes in 10 of 12 levels checked last; TRAIN 12 of 2408 views (a few pixels), CIVLWAR2 49 of 5064, mostly sectors whose
  textures are not in the archives (13 names).
- **Doors** (`doors`): from 2.5 units before each side, with every key: push, wait 4 s, walk. TOWN and TOWNEX 94 of 98
  open, HIDEOUT 44 of 47. The rest are pushed into a tight corner, too low to walk through (HALL1), or worked by a switch
  or a message (the mill, the cliff, the train, where they also shut again by themselves). All of TOWN's can be walked
  through.
- **Walking by chance** (`roam`): 10 minutes from 60 places in each of 16 levels: never outside a sector, no leaps. In
  CIVLWAR2 39 ticks of 18,000 with a wall more than 0.15 units inside the player, in the others 0 to 10.
- **The mine lift** (MINER): button, bottom door shuts, 72 units up with the player, top door opens, walk out. All by the
  level's own script.
- **Water**: fall in, drift with the current, swim up, climb out (CANYON).
- The address and undefined-behaviour sanitizers find nothing in `roam` and `doors` of HIDEOUT, TOWN, MILL, WHARF, MINER,
  CIVLWAR2 and TRAIN.

Nothing was compared with the original game: the pictures were judged by eye, the rules by OutlawsVR's source.

## Missing

Enemies, weapons, pickups, HUD, sound, music, menus, saves, the level flow. In what is there:

- INF: VELOCITY_X/Y/Z and EXPLODE do nothing; messages to objects (`!#id`) are not sent; the animated textures' sounds
  are not played.
- Objects do not stop the player; sprites on moving platforms move, other objects do not fall.
- 3DO models are not drawn.
- WHARF's water is purple under its red light; not compared.
- The numbers of the walk, the water and the crouch are the files' and OutlawsVR's; the feel was not tried by hand. There is
  no window and no keyboard yet.

## Lessons for the skill

- A cut-down engine can lend one function: The Force Engine's wall clipping and sorting link without its level, memory
  and game code when unused functions go with `-ffunction-sections -Wl,--gc-sections` and its profiler header is
  shadowed. Source: `components/outlaws/sources.cmake`, `shim/`, ad42c7c. Badge: no. Belongs: scaffold/patching.md.
- Count undrawn pixels by drawing the view twice with two clear colours and comparing. One colour that "is never used"
  gave false holes: the art used it. Source: `tools/host/host.cpp`, `undrawn()`. Badge: no. Belongs: diagnostics.md.
- A walk by chance (random places, headings, jumps, pushes) with three counters (outside every sector, wall inside the
  body, leaps) runs 10 minutes of play in a second and found the too low sloped ceilings and a rounding error in the
  headroom. Pictures would not have shown them. Source: `tools/host/host.cpp`, `roam()`. Badge: no. Belongs:
  diagnostics.md.
- Test every door from both sides by program and print only those that fail: the list showed at once that doors without a
  script have no wall marked as moving, and that the hand chose the wrong one of two openings. Source:
  `tools/host/host.cpp`, `doors()`. Badge: no. Belongs: diagnostics.md.
- A remaster on Steam can hold the whole old game beside the new art: 197 MB of 1997 archives in 7.4 GB. Source:
  `SCOUT.md`, "The data". Badge: no. Belongs: choosing.md.
- A project for another engine (OutlawsVR, Unreal, MIT) is worth reading for its rules when no source port exists: file
  formats, script semantics and body numbers were usable at once, its engine code not at all. Source: `SCOUT.md`,
  `components/outlaws/ol_inf.cpp`. Badge: no. Belongs: choosing.md.
