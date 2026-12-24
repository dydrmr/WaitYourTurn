# Wait Your Turn 1.0.0

A small ViceHook plugin for GTA VI (build 1.0.2.1). When you stop at a red light or behind another car, the drivers
behind you wait in line and keep quiet, instead of honking and trying to get round you.

> [!IMPORTANT]
> **Cars still trying to pass you at a red light?** Sometimes a traffic light in the game looks red but is actually green
> as far as the game is concerned. The other drivers think it's green too, so they may honk and try to get round you. This
> appears to be a bug in the game itself, not in this mod.

> **Disclaimer:** This mod was created with [Claude Code](https://claude.com/claude-code), Anthropic's AI coding tool.

## Install
1. You need [ViceHook](https://github.com/0x000NULL/vicehook) 0.12.0 or newer.
2. Download [`WaitYourTurn.asi`](https://github.com/dydrmr/WaitYourTurn/raw/main/WaitYourTurn.asi) and copy it into your mods folder, beside `ViceHook.dll`.
3. Start the game, or press Insert to reload plugins while it runs.

To remove it, delete the file. In game, you can turn it off under ViceMenu > Plugins > Wait Your Turn.

## What it does
- When you have stopped at a red or amber light, or behind another car, your car is marked with the game's own
  SET_VEHICLE_WILL_FORCE_OTHER_VEHICLES_TO_STOP. The drivers then wait behind you by themselves. What the mark does
  exactly isn't known; in the game, cars wait with it and go round without it.
- Meanwhile the horns of the cars up to 50 m behind you are off and the people in them don't yell.
- 2 s after the light has turned green or the car in front has gone, they can honk and yell again. After 5 s they may go
  round you. Both also run on when you have driven off by then.
- Everything ends at once when you get out or have a wanted level.
- Standing at a green light or on an open road changes nothing. No other car is steered, slowed or held.

## Settings
None are needed. To change one, put a `WaitYourTurn.ini` beside the `.asi` with only the lines you want, for example:

    [WaitYourTurn]
    debug=1

The mod never makes the file by itself, but a switch you change on the menu page is saved in it.

| Line | Default | |
|---|---|---|
| `Enabled` | 1 | 0: the mod does nothing |
| `SuppressHonking` | 1 | 0: drivers may honk and yell all the time |
| `HonkRange` | 50 | how far back they are quiet, in metres (5 to 75) |
| `HonkGraceSeconds` | 2 | they are quiet this long after the way is clear |
| `PassGraceSeconds` | 5 | they don't go round you this long after the way is clear |
| `StopSpeed`, `GoSpeed` | 1, 2 | you count as stopped below the first, until you go faster than the second (m/s) |
| `AheadRange` | 14 | how near a car in front has to be to count, in metres between the middles of the cars |
| `LaneHalfWidth` | 1.8 | how far to the side it can be |
| `ReadLight` | 1 | 0: only go by what the drivers around you do. Try it if the game crashes near junctions |
| `debug` | 0 | 1: the debug view |
| `DebugIgnoreGreen` | 0 | 1: green and amber count as red in the debug view, to test at a light for longer |
| `DebugIgnoreGreenKey` | F3 | the key that switches that: F1 to F24, a letter, a digit, or none |

## The debug view
- Two lines at the top of the screen: whether you count as stopped, how many cars are near, whether others must stop for
  you and how many are quiet; then the light (`?` is unknown), how many drivers the game holds at a red (your lane + the
  lanes beside it), the car ahead and the verdict.
- Green area: the lane ahead. Orange when a car is found in it. Faint while you drive.
- Blue box: your car, while others must stop for you.
- Purple: how far back drivers are quiet, and a box around each car that is.
- A ring and a post in the light's colour: the junction entrance whose light is read.

`ViceHook.log` only gets a line when this game build lacks something the mod needs.

## Source
- `src/core`: when you are held up and what follows from it (`scene`), debug shapes (`guides`); no game code
- `src/vicehook`: every call into the game
- `src/overlay.*`: draws the debug view
- `src/plugin.cpp`, `src/config.*`: the script loop, menu page and settings
- `build.sh` runs the tests and builds with zig; `CMakeLists.txt` is for Visual Studio (not tried)

## Credits and license
What the junction natives do was worked out by the [rage.tools](https://github.com/ragetools/vi-natives) project. The
layout of the game's nearby-vehicle list was documented by the Kerosene and Kerosene Multi mods. No code was copied from
either.

MIT, see `LICENSE`. `SDK/` is from [ViceHook](https://github.com/0x000NULL/vicehook) by Ethan Aldrich and keeps its own
terms, see `NOTICE.md`.
