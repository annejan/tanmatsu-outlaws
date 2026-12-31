# NOTES

## Where it stands

The whole campaign with its menus and films, on the PC without a window (`tools/host`) and as the badge's app, which is tested on
the PC on a scripted badge (`tools/host/badge`). It was measured and played by hand on the badge: see "On the badge".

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

Nothing was compared with the running original: the pictures were judged by eye, the rules by OutlawsVR's source.

## On the badge (2026-12-29)

**The measuring run** (`tools/bench/measure.txt`, a build between b9179a0 and 2023306, without outlaws, no sound), at
400x240 unless said otherwise, pictures a second:

| View | | View | |
|---|---|---|---|
| HIDEOUT start | 55.9 | TOWN worst | 54.3 |
| HIDEOUT front | 43.1 | CANYON worst | 58.9 |
| HIDEOUT field | 38.7 (47.8 at 320x192) | CANYON walk | 91.6 |
| HIDEOUT barn | 55.5 | TOWNEX roof | 20.6 (24.4 at 320x192) |
| HIDEOUT worst | 38.0 (48.7 at 320x192) | HIDEOUT walk | 77.0 |

Levels load in 0.9 (CANYON) to 2.75 s (TOWNEX), of that 0.4 to 0.7 s reading. Least free: 22.6 MB of PSRAM, 135 KB of
internal RAM. No late refresh of the panel. Drawing uses one core. Three pictures from the badge against the PC's: 77, 12
and 50 of 96,000 pixels differ, by a texel at an edge.

**Played by hand**, build 905cd5c: "It played well . . also with mouse and controller". From its log, HIDEOUT in real play,
16 to 47 outlaws awake: 44.6 to 57.7 pictures a second, game 2.1 to 3.4 ms, draw 10 to 15.8 ms, 0 gaps in the music, sound
at most 6 % and music 11 to 38 % of a core, load 2.3 s (1.9 s the second time), `save0.ols` 230 KB in 0.2 s, written at the
level's start and when leaving. Not known: what they did in detail, whether "Go on" was tried, other levels, the volume of
music against effects.

**The roof of TOWNEX** took 46 ms to draw: 1626 windows into only 103 different sectors, one of them 205 times, and more
than half of the windows are one column wide. Each worked out the sector's walls and things again (13 ms for 6 sprites).
Now that is done once for a picture. 196 pictures of 16 levels are the same bytes as before; on the PC the roof takes 1.49
in place of 2.02 ms and the field of HIDEOUT 0.72 in place of 0.84. Not measured on the badge yet.

## The game part

Health, pockets, pickups, nine weapons, outlaws with their states, sounds, the bar, restart, next level. The address and
undefined-behaviour sanitizers find nothing in 16 levels at "good" and "ugly", 150 s each with a test player that cannot
die (`bot`). That test player gets stuck often: in SIMMS it killed nobody in 140 s, and OFFICE has no outlaws at all.

Two archives beside each other (`tanmatsu.lab` of the first upload and `tanmatsu2.lab` from `pack.py --without=`) give
the same results and the same sound, bit for bit, as the original archives over all 16 levels.

Rules that are guesses, not taken from the game or from OutlawsVR:

- Which things block the player: radius over 0 and height over 1.5.
- An empty gun reloads when the trigger is pulled (the original only clicks); the time to change weapons.
- Dynamite: first trigger throws it lit, second unlit; how the stick bounces. The knife hits at once, no flight is drawn.
- Tools only need to be carried. Health is at least 5 at the start of a new level. A level ends 3 s after its boss dies.
- How sound falls off with distance; how often a ricochet is heard. The place of the cards above the bar.
- Outlaws that stand feel for the floor every eighth tick, unless it moves.
- The scope: the other trigger looks through it and back, three times nearer, the ring over the whole screen. The original
  shows a small round picture in the ring.
- The lantern burns one of oil in 3 s. Keys and tools work by being carried; "use" with one chosen is the hand.
- The elixir sounds like the bag: its item file names `swallow.wav`, which none of the game's archives has.

## Music

A level's LVT names an MSC file: cues, each with CD tracks and a jump. The last character of a track's label is the disc
(`2`: the second, else the first), so that TOWN plays trk08a, trk06a, trk03a and begins again. The start menu plays trk03a.
A task of low priority on the second core reads 32 KB at a time and decodes with stb_vorbis (its memory: 190 KB of a fixed
256 KB) into a ring of 1.5 s; the audio task only adds the ring to the effects. Against ffmpeg's decoder the samples differ
by 1 of 32768 at most. On the PC 2 ms of work for a second of music; on the badge 11 to 38 % of the second core.

## Savegames

A savegame is the level's state over a fresh load of the level: heights, corners, walls, animated textures, objects,
the script's elevators and triggers, outlaws, the weapon, pockets, the player, the random number. One function per module
counts, writes and reads (`ol_state.h`). 104 to 448 KB. The file has a version, the numbers of sectors, walls, objects and
elevators, and a checksum over all; it is written beside the old one, which goes when the new one is whole. Smoke and other
short effects do not come along.

Checked in 16 levels, after 60 s of fights each: save, load, save again gives the same bytes, also after another level was
loaded between; and 20 s of play after two loads give the same bytes again (in OFFICE by a fixed walk: the test player
keeps a memory of its own). 40 files with changed bytes and a right checksum: 10 refused, 30 loaded, nothing that the
sanitizers mind.

**The format's number is 2 from 0.1.0 on**, and players' files count from then on. The head has 64 bytes: magic, number,
size, checksum, the level's edition, what the list shows. When a module's state changes, `VERSION` in `ol_save.cpp` goes
up; the module reads the older one too by `OlState::version`, or `OLDEST` goes up with it. The menu shows a file that it
cannot read as "(of another version)", never as "(empty)", asks before it is written over, and does not choose it by
itself. `badge_test` holds the number: a change of the format fails there.

**The level's edition** is a checksum over the parsed level: corners, walls, openings, the objects' numbers. Sizes of the
files would not do: an earlier `tools/pack.py` left out the comments of the level files. Saves of all 16 levels written
with that archive load with a new one and with the game's own folder; a save made without `olpatch4.lab` is refused.

**The picture of a saved game** (0.2.0: 282x214 in 8 bits with its colours, 61 KB) stands behind the state, with a mark and
a checksum of its own. The number stays 2: 0.1.0 reads `size` bytes of state and does not look further, and a file without
a picture shows its level's name in the menu's window. 16 saves that the code of v0.1.0 wrote load in `badge_test`.
The other way was tried on the PC too, with 0.2.0's files on the card: 0.2.0 plays each of the 16 levels for 20 s and saves
with a picture; the program built from v0.1.0 loads all 16, saves the same state byte for byte, and after 20 s more of
play by the same script it is in the same state as 0.2.0 (host commands `save <name> picture` and `load`).

## The menus

`ol_menu.cpp` draws them, `port/ol_menus.cpp` asks the player. The original was not seen running. From the files: the
pictures, the fonts, the pointer, the words (`LOCAL.MSG`, under "main menu", "difficulty menu", "pause options menu"), the
places of the boxes, the window and the sliders, and GOOD, BAD, UGLY as the difficulty. Guesses, by the form of the
pictures and the words that fit them:

| Picture | Used for |
|---|---|
| NMM: ornaments left, the train | main menu |
| MD220C: a camp fire | difficulty |
| MC220: a yellow desert | the menu in the game, options, questions |
| LOADMENU, SAVEMENU: nine boxes and a black window | load, save |
| VOLUMES: five sliders | volumes: master, movie, effects, taunts, music |
| NC2: 14 small boxes | other options |
| SMD216: two framed lists; a multiplayer page there, it seems | choosing a level, which the original does not have |
| PARCH1: plain paper | controls, waiting, messages |

The colours of the letters are ours too: the fonts have the shades 1 to 8 and no table for them. Dark red fitted the paper
and could not be read; now they are light with a dark edge, and the chosen row is darkened. Boxes that this port has no
use for are covered with paper from beside them.

The wanted posters (plain, captured, escaped, killed), the badges DEPUTY, SHERIFF and MARSHALL and OLWON are not used. No
text file names them. The five outlaws on the posters match the five missions of the Marshal Training, and the words
"You're a Deputy now!" speak of ranks: they belong to that mode, not to the story or the difficulty.

A card without these pictures, made by the tools of 0.1.0, gets the menus of 0.1.0 (`port/ol_plain_menus.cpp`).

## The films

Twelve in the Remaster, 640x480, 12 pictures a second, 1,365 s together. `tools/mkcard.py` makes Motion JPEG (4:2:0, `-q:v 5`,
the usual Huffman tables) with IMA ADPCM, 22,050 Hz, stereo: 581 MB together, the longest (IN_SHB, 414 s) 191 MB.

- Quality, on three samples of ten seconds, in KB a picture: dark 50, 34, 26, 20 at `-q:v` 3, 5, 7, 10; bright 37, 25, 19,
  16; fast 39, 28, 22, 17. One picture of each at 5 against the original: 33 to 35 dB; 7 is 1 dB less. Seen three times
  enlarged, 5 loses some fine hatching and has a little noise at hard lines.
- Order: `OUTLAWS.RCS` lists film, level, film; `ol_story.cpp` reads it. OP_CR, the opening credits, is not in the list:
  the app plays it first in a new main game. That is a guess. RAM, seven seconds, is not in the list either and not shown.
- The level is loaded and saved before its film: who leaves during a film goes on behind it.
- `ol_film.cpp` reads ahead (up to 24 pictures, 3 s of sound). The time of the film is the sound that was played.
- Passed over at once: no folder, no file, a file shorter than its head says. A picture that cannot be decoded ends the film.
- On the PC, IN_SHB gives 4,971 of 4,971 pictures, and the sound matches ffmpeg's decoder (correlation 0.999).

On the badge (6d4aa7e, a test build, 2026-12-29): the chip's decoder needs 3.48 ms for a picture, 3.80 ms at most, of the 83
ms that a picture may take. OP_CR: 101 pictures in 8.4 s, at 8.4 s of the film; IN_SHB: 72 in 6.0 s, at 6.0 s. Both were
skipped then, so no film was seen to its end there.

## The release build against the one that was played

905cd5c was played by hand. Since then in the app: walls and things worked out once for a picture (196 pictures the same
bytes); the savegame's head, the level's edition and what the lists say; the power button leaves from the lists; the
start check; the name. The release build itself has not run on a badge. `startcheck.txt` is there to try it: the app
shows the hideout for that many seconds and writes `startcheck-done.txt`.

## Editions of the game

- The Remaster's `olgeo.lab` holds the first four levels of the campaign and `olpatch1.lab` the other five; `olpatch4.lab`
  holds all of them again, and the extra levels. Without `olpatch4` the nine levels load and draw on the PC (9 pictures
  looked at), with 6 texture names that are in no archive. Whether an older edition looks like that is a guess.
- `OUTLAWS.RCS` counts mill, simms and so on as disc 2. The two discs may have each an `olgeo.lab` of its own: then
  copying both into one folder loses one. Needs somebody with the discs.

## Missing

- Breath and stamina. Outlaws that should appear only when most others are dead stand there from the start.
- The Marshal Training with its posters and ranks, and the films of the older editions (`.san`).
- INF: VELOCITY_X/Y/Z does nothing; the animated textures' sounds are not played.
- 3DO models are not drawn; the dynamite and the knife have small pictures of our own. MINECAR and QUADCUBE are not missed:
  no level, script or item names them, only the `.CHK` lists do, and `LOCAL.MSG` has a cheat "Runaway Minecar Toggle!".
- The Remaster has 3D models for a table, the desk and the chair at the ranch and the ring of fire. We draw the original's
  flat pictures of them. 0.1.0 drew nothing there: an object without an `.ITM` file is drawn with the picture of its name.
  The object lists of all levels in the archives have 193 such things of 29 kinds; the 16 levels of this port have 148 of
  28 kinds. The other 45 stand in seven levels that the port does not offer (CIVPOW2, INDY, MLTSIMMS, SHFORT, SHGRANRY,
  SHGULCH, TOWN_2P). The player walks through such things: the original files give them no size. (`olremaster1.lab` does
  for four; the port does not read that archive.)
- CIVLWAR1 and CIVLWAR2 name 17 textures that are in no archive. C1WWWH1.PCX, on one wall in each, is there with 24 bits a
  pixel, which `ol_pcx_load()` does not read. As in 0.1.0.
- WHARF's purple water is right as far as the files tell: the level's own palette turns the blue entries of C1WATER to
  purple. OutlawsVR uses the same palettes. Not compared with the running original.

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
- One script for the measuring run on the PC and on the badge, with the same views, walk and test player: bad lines and
  missing files show before the badge is used. Source: `components/outlaws/ol_bench.cpp`, `tools/bench/`. Badge: not yet.
  Belongs: diagnostics.md.
- Check a pack by playing: the same scripted play from the pack and from the originals must give equal text and equal
  sound. It is quick and covers every level. Source: `tools/pack.py`, `tools/host/host.cpp`. Badge: no. Belongs:
  storage-memory.md.
- Do not leave out an archive by its name: the outlaws' shouts are in the "taunt" archive, which looks like multiplayer
  only. Follow the names in the item files. Source: `tools/pack.py`. Badge: no. Belongs: storage-memory.md.
- A later version can add its files as a second small archive that is read first; 6.5 MB over badgelink in place of 69.
  Source: `tools/pack.py --without`, `ol_files.cpp`. Badge: not yet. Belongs: storage-memory.md.
- A test player with the sanitizers found objects outside the map (sector -1) that no picture showed. Source:
  `ol_test_player()`. Badge: no. Belongs: diagnostics.md.
- Profile the game part before the badge: drawing the bar and the weapon, mostly unpacking their row-coded pictures, took 24 % of all instructions and the
  floor search of standing outlaws 8 %. Keeping the pictures at screen size and resting cut the game part from 0.18-0.21
  to 0.05 ms on the PC. Source: `ol_hud.cpp`, `ol_enemy.cpp`. Badge: not yet. Belongs: diagnostics.md.
- Copy a test binary aside before the next build when it is still to be run: the first measuring build was overwritten.
  Source: this project, 2026-12-29. Badge: no. Belongs: shared-badge.md.
- Test an app's menus and keys on the PC with the real files of the badge's side (app, input, video, sound, the kit's menu)
  on a fake queue, clock and panel, every scenario by keys and by pad. It found that the three space bars share one
  scancode (the left one fired and jumped), that a menu opened again within 250 ms drew on a cleared page, that a button
  which closed the menu also acted in the game, and that two lists shared a chosen row that meant another place in each.
  Source: `tools/host/badge/badge_test.cpp`. Badge: no. Belongs: input.md, diagnostics.md.
- A savegame for an engine without one: load the level afresh and write the changed state over it, by one function per
  module that counts, writes and reads. Test it by save, load, save: the bytes must be equal; then play on from both and
  compare again. It worked in all levels on the first run. Source: `ol_state.h`, `ol_save.cpp`. Badge: no. Belongs:
  storage-memory.md.
- A player that is saved while it slides to a stop is not where the test saw it: compare after it stands. Source:
  `badge_test.cpp`, `savegames()`. Badge: no. Belongs: diagnostics.md.
- The camera light of The Force Engine (the headlamp) is the lantern of Outlaws: no new drawing code. Source:
  `ol_render_lamp()`. Badge: no. Belongs: scaffold/patching.md.
- A portal renderer can look into one sector through 200 windows in one picture. Count windows, different sectors and
  widths before you tune a loop: work that hangs on the sector or the wall alone belongs in a cache for one picture, and
  the pictures must stay the same bytes. Source: `ol_render.cpp`, `setup()`, `see_things()`. Badge: the cost, not yet the
  gain. Belongs: display.md.
- A savegame that points into a level by numbers needs a mark of the level's edition. Take it from the parsed level, not
  from the file: a later version of the port's own pack tool may write the same level with other bytes. Source:
  `ol_level.cpp`, `edition()`. Badge: no. Belongs: release.md, "An update".
- Try the converter with the names in capitals, as on a CD, and without the newest archive: here a check for `oltaunt`
  in small letters let 35 MB of taunts in. Source: `tools/pack.py`. Badge: no. Belongs: release.md, step 6.
- The port kit's menu brings a font under OFL-1.1, also when the app has no font of its own: name it in `LICENSE`,
  `license_type` and `LICENSES/`. Source: `port-kit/components/tpk_menu/src/tpk_menu_font.c`. Belongs: release.md, REUSE.
- A header that the test build finds by chance can be missing in the release build's own component list: `esp_app_desc.h`
  needs `esp_app_format` in `PRIV_REQUIRES`. PC tests with stubs do not see it. Build the release after each new include.
  Source: `components/outlaws/CMakeLists.txt`, f78d83b. Badge: no. Belongs: release.md, "Release build and debug build".
- Before players' saves count: what does the automatic save do to a file that this version cannot read? It wrote over it.
  Now that file gets another name. Source: `ol_app.cpp`, `save_by_itself()`. Badge: no. Belongs: release.md, "An update".

- An object that names no file of its own may still have a picture under its own name. Count, over all levels, the objects
  that end up without a picture, and look at each name: 193 tables, chairs and statues were missing in a release that had
  been played and tested. Source: `ol_level.cpp`, `ol_item()`. Badge: no. Belongs: SKILL.md, the first level.
- The game's own menus are a small job when the pictures, fonts and words are in its files (some 1,000 lines here), and the
  owner asked for them the day after the release: offer them with the first picture. Dark letters on brown paper that look
  right on a monitor cannot be read on the panel. Source: `ol_menu.cpp`, `port/ol_menus.cpp`. Belongs: display.md.
- Data behind the end of an old savegame's state, with a mark of its own, adds something without a new format number: the
  old version reads the new files too. Source: `ol_save.cpp`. Badge: no. Belongs: release.md, "An update".
- Films as an optional step: compare the size in the file's head with the file before you open it, so that a half-copied
  film is passed over; load and save the level before its film, so that leaving in the film loses nothing. Source:
  `ol_film.cpp`, `head()`, `ol_app.cpp`, `play_level()`. Badge: no. Belongs: display.md, "Films in a codec".
- A mouse button that chose "start" is still down when the game begins, and fires: leave it out until it was let go, as
  for the pad. A mouse-only test found it. Source: `ol_app.cpp`, `controls()`. Badge: no. Belongs: input.
- The store's validator takes at most 256 characters in the description, and no comma or semicolon. Run it on the new
  metadata at each update, before the tag: here an added sentence broke both rules. Source: `metadata/metadata.json`,
  `schema.json` in the app repository. Badge: no. Belongs: release.md, "Pull request".

## The release build on the badge, 2026-12-29

- Start check of ba88e99 (0.1.0): first level loaded in 1,710 ms, 398 pictures in 8 s, 22.8 MB of PSRAM free, back to the launcher.
- Then the owner played it by hand in a train, with the badge's keys: "Outlaws worked perfectly". They were asked to try saving, "Go on" and another level, and said first that they had not saved. Then they tried saving, loading and "Go on" after the power button: "all tested :-)". On the card: `save1.ols` and a later `save0.ols` of HIDEOUT, both format 2, and the save of the test build as `save0-other.ols`, as designed.
- The files on the card are dated one hour early (UTC): the app sets no time zone. Right since 0.2.0, see below.

## 0.2.0 on the badge, 2026-12-29

- Test build of 6d4aa7e, with the new `tanmatsu.lab` and all films on the card. Before that it had started, played and saved
  with a card for 0.1.0.
- The owner played it by hand: "videos and menu look great". HIDEOUT loads in 2.0 to 2.3 s, saving when leaving takes 263 to
  286 ms, the app went back to the launcher in order, and the savegames have the local time.
- Not tried by hand: loading from the new menu, the volumes page, the subtitles, a film to its end, a controller in the new
  menus. The owner said nothing about the sound of the films. The release build itself was not on a badge yet.

## 0.2.1: the port kit 0.4.0

- **Volume.** `ol_volume_launcher()` is called first in `app_main()`, and again when headphones go in or out, as long as the
  player set none in the game. `outlaws.cfg` has `volume` and `volume_chosen 1` only for a volume that the player set. A file
  without `volume_chosen` is from 0.2.0 or older: there 80 was the fixed value and counts as none, any other number was
  chosen. An older version reads the new file too.
- **How loud the game is** (PC, `ebur128`, at the settings' defaults): a fight in HIDEOUT -13 LUFS with peaks at full scale;
  a quiet minute in TOWN -34; music at 50 -21 to -24 with peaks at -8; films at 80 -21 to -25. One percent of the volume is
  0.9 dB, so 70 is 9 dB below the old start at 80. By ear on the badge: not tried.
- **Short presses.** The menus read the pad and the mouse with `badge_hid_look()`, the game with `badge_hid_take_state()`.
  What waits for a menu also waits while a level loads, and a second click on a level would then skip its film:
  `ol_input_forget()` at the start of a film and after the page "Saved".
- **Stall detector**: on in the release now, after 60 s without progress. `act_next()` counts as progress at each call, also
  when a mouse that never rests keeps it from waiting.
- Not switched on: `TPK_PICOLIBC_FIX`, because no file of ours is written with both `fwrite()` and `fprintf()`, and
  `TPK_START_ENTRY`, because `main/entry.c` does the same.
- `badge_test` drives the kit's real USB code (`usb.c`), and a page may take long in it, so that a press falls into one.

Lesson for the skill: a menu that gets the presses made while it was not looking also gets those from a loading screen.
Forget them where a page begins that a single press ends (a film, a title, "Saved"). Source: `ol_films.cpp`, `ol_menus.cpp`,
`ol_input.c`. Badge: no. Belongs: input, with `badge_hid_look()`.

Sizes of the release build: 0.2.0 765,408 bytes; 0.2.1 without the trace facility 769,328; with it 770,752. Internal RAM: 112
bytes more before the start (from the map files) and, read from the kit's code, a task with a stack of 3,072 bytes. Still 12
pages of AppFS.

Lesson for the skill: a changed `sdkconfigs/*` does nothing while the generated `sdkconfig_<device><variant>` exists, also
after `rm -rf build/...`, because that file lies outside the build folder. The release was built without the stall detector
that way, and only the kit's compiler warning told it. Delete the generated file, and grep the option in the new one.
Source: `Makefile` (`SDKCONFIG ?=`), measured on 2026-12-31. Badge: no. Belongs: build, port kit's CHANGELOG.
