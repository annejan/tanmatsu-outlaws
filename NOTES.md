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
