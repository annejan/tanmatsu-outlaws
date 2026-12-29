# Changelog

## 0.2.0, 2026-12-29

- The game's own menus: main, difficulty, load and save with a picture of the saved game, options, volumes, controls.
  They need a new `tanmatsu.lab` from `tools/mkcard.py`. A card for 0.1.0 plays on, with its plain menus.
- The films between the levels, with subtitles, for owners of the Remaster. They are optional: `tools/mkcard.py`
  converts them, and the game goes on without those that are not there.
- Repaired: things that 0.1.0 did not draw. In the 16 levels of this port they are 148 things of 28 kinds, among them the
  tables of the town, the desk, the chair and the lamps at the ranch, stools, statues and flags. A card for 0.1.0 has
  their pictures already.
- Volumes for the films, the effects and what the outlaws call.
- The files on the card have the right time, when the launcher knows the time zone.
- Savegames of 0.1.0 load, and 0.1.0 loads those of 0.2.0.

Not tried by hand on a badge: loading from the new menu, the volumes, the subtitles, a film to its end, a controller in the
new menus. Scripts tried them on the PC.

## 0.1.0, 2026-12-29

The first version.

- The campaign of nine levels and seven extra levels, with outlaws, weapons, items, the lantern and the rifle's scope.
- Sound, and the CDs' music from Ogg Vorbis files.
- Keyboard, mouse and controller, each for the menus too.
- Savegames: eight places and one that the game writes by itself. The format has number 2 (test builds wrote number 1,
  which is not read) and stays readable, or is refused with a message.
- `tools/mkcard.py` makes the folder for the SD card from your own copy of the game.

Not in it: the films, multiplayer, the training of the marshal, other languages. The dynamite and the knife, 3D models in
the game, have small pictures of their own.
