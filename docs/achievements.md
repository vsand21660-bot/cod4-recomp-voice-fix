# Achievements

The 360 titles earn achievements through Xbox LIVE. There is no LIVE here, so
the runtime keeps them on the machine: each one is recorded once, with when,
shown as a popup over the game, and listed in files other programs can read.

The model is [fnxf_xiii](https://github.com/recomp-nx/fnxf_xiii)'s (the
rexglue runtime's store), and the files are the ones John Uzoka's
[PortZone](https://github.com/JohnUzoka/portzone-nx) hub lists a port's
achievements from (`docs/portzone-json.md`, "Achievements").

## Where the title says it

The title calls `XUserWriteAchievements`, which is not an import of its own: the
title's static library sends the XGI app's message `0x000B0008` through
`XMsgStartIORequest(251, 0x000B0008, overlapped, buffer, 8)`. The buffer is two
big-endian words, `{count, list}`, and the list holds `count` entries of
`{user index, achievement id}` (`runtime/kernel/xam.cpp`,
`XgiUserWriteAchievements`). Every executable has that one wrapper
(the same `lis 11 / ori 8 / li 251` sequence and an 8-byte buffer): Modern
Warfare 2 `sub_8236B0C0`, Modern Warfare 3 `sub_82455B90`, Call of Duty 4
`sub_820E3978`, Advanced Warfare `sub_8263B698`, World at War `sub_8237B540`,
Black Ops `sub_824CF418`, Ghosts `sub_825B4970`, Black Ops III `sub_826EA000`
(`sub_826DC9B8` in its zombies executable).

How a level reaches the wrapper differs: Modern Warfare 3's script
`giveachievement` sends the client the server command `give_achievement <NAME>`,
whose handler calls the wrapper (it is not a console command: typed into the
console it does nothing); World at War's and Black Ops' `giveachievement`
builtins and Call of Duty 4's award function reach it themselves.

Which achievements the title has, and their texts and pictures, come from its
own executable's SPA (the XDBF in the XEX resource table, found by the title ID:
`kernel::Spa`, `runtime/xdbf.*`).

## Files

All of them in the game folder's `achievements/`:

| file | what |
|---|---|
| `<TitleID>.toml` | what the player earned: `[unlocked.<id>]` with `filetime = <Windows FILETIME, 100 ns steps since 1601, UTC>`. Written whole, atomically, before the title is told: a run killed the next moment keeps it. The older `unlocked = [<id>, ...]` form is read too |
| `names.toml` | `title_id = "<TitleID>"`, then an `[[achievements]]` table for each: `id`, `gamerscore`, `flags`, `icon`, and `label_<language>`, `description_<language>`, `locked_<language>` for every language the title has texts in |
| `<id>.png` | the achievement's picture, as the SPA has it |

`names.toml` and the pictures are written at each start, only where they differ
from what is there. They come from the player's own disc, so they are never part
of the repository.

| platform | folder |
|---|---|
| Windows | `game\achievements\` beside the executables (a development run: the game folder named on the command line) |
| Android | `<the app's files folder>/game/achievements/` (`/sdcard/Android/data/<package>/files/game/achievements/`) |
| Nintendo Switch (aw-nx) | the port's folder on the card, `achievements/`, which PortZone lists |

An id that is not one of the title's is logged and not recorded.

## What the player sees

A popup at the top centre of the game's picture: the achievement's picture,
"Achievement unlocked" and `<gamerscore>G - <name>`, faded in, held about
4 seconds and faded out, one at a time in the order they came. It is drawn into
the window's image by the presenter, so it takes no click or touch.

- Windows draws it itself, with the system's fonts (Segoe UI, then the Japanese,
  Korean and Chinese faces) and the launcher's own font as the last resort.
- Android's app composes the picture (right-to-left text needs shaping the runtime
  has no font for) and the runtime shows it (`onAchievement`, `nativeShowToast`).

The text is in the run's language (`MW2_LANGUAGE`, else the console's) where the
title has it, else English, else the title's own default language. Black Ops has
English alone.

## The log

    achievement: 50 achievements of 1000G in 7 languages, english for this run; 0 earned (0G) in <folder>\415608CB.toml
    achievement: 120 Back in the Fight 5G unlocked
    achievement: 120 already earned          (no second popup)
    achievement: the executable lists no achievements (it has no SPA); 0 earned are kept in <file>

## Tests

`tests/achievements_test.cpp` (ctest `achievements`): a synthetic SPA and every
truncated copy of it, the XEX resource lookup, the store, the `names.toml` text
and the popup queue.
