# Wait Your Turn 1.2.0

A small ViceHook plugin for GTA VI (build 1.0.2.1). When you stop at a red light, a stop sign, a closed railroad
crossing, a closed drawbridge or behind another car, the drivers behind you wait in line and keep quiet, instead of honking and trying to get
round you.

> [!IMPORTANT]
> **Cars still trying to pass you at a red light?** Sometimes a traffic light in the game looks red but is actually green
> as far as the game is concerned. The other drivers think it's green too, so they may honk and try to get round you. This
> appears to be a bug in the game itself, not in this mod.

> **Disclaimer:** This mod was created with [Claude Code](https://claude.com/claude-code), Anthropic's AI coding tool.

## Install
1. You need [ViceHook](https://github.com/0x000NULL/vicehook) 0.12.0 or newer. 0.32.0 or newer is better: with
   it the mod only has to look at the cars around you, not at every vehicle in the game.
2. Download [`WaitYourTurn.asi`](https://github.com/dydrmr/WaitYourTurn/raw/main/WaitYourTurn.asi) and copy it into your mods folder, beside `ViceHook.dll`.
3. Start the game, or press Insert to reload plugins while it runs.

To remove it, delete the file. In game, you can turn it off under ViceMenu > Plugins > Wait Your Turn.

## New in 1.2.0
- Drawbridges: drivers wait behind you while the bridge is closed, from when the game closes the road, which is well before
  the gate comes down.
- Railroad crossings: the mod notices earlier that a crossing closes, also before the gate comes down.
- A check of the game's memory that could be slow on some PCs is gone. If an earlier version slowed your game down
  while you stood still, this one should help. If it doesn't, see [Is the mod slow for you?](#is-the-mod-slow-for-you)
- The debug view has a second panel, `PERFORMANCE`, which shows what each part of the mod costs. The first panel's title bar is filled
  with the colour of the verdict.

To update, replace `WaitYourTurn.asi` with the new one.

## What it does
- When you have stopped at a red or amber light, at a stop sign, at a closed railroad crossing or drawbridge, or behind another car,
  your car is marked with the game's own SET_VEHICLE_WILL_FORCE_OTHER_VEHICLES_TO_STOP. The drivers then wait behind you
  by themselves. What the mark does exactly isn't known; in the game, cars wait with it and go round without it.
- Meanwhile the horns of the cars up to 50 m behind you are off and the people in them don't yell.
- 2 s after the light has turned green, the crossing or bridge has opened or the car in front has gone, they can honk and yell
  again. After 5 s they may go round you. Both also run on when you have driven off by then.
- A railroad crossing or drawbridge counts as closed from when the game closes the road, which is some time before the gate comes down.
- At a stop sign nothing turns green, so they wait for up to 30 s from when you stop first in line. After that they
  may honk and go round you, even if you still stand there. The mod goes by the marks for stop
  signs in the game's road data. Some of those may be at a junction or driveway where you see no sign.
- Everything ends at once when you get out or have a wanted level.
- Standing at a green light, at an open railroad crossing or on an open road changes nothing. No other car is steered, slowed or held.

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
| `StopSignSeconds` | 30 | at a stop sign they are quiet and wait for at most this long (0 to 600). 0: stop signs change nothing |
| `StopSpeed`, `GoSpeed` | 1, 2 | you count as stopped below the first, until you go faster than the second (m/s) |
| `AheadRange` | 14 | how near a car in front has to be to count, in metres between the middles of the cars |
| `LaneHalfWidth` | 1.8 | how far to the side it can be |
| `ReadLight` | 1 | 0: only go by what the drivers around you do. Try it if the game crashes near junctions |
| `debug` | 0 | 1: the debug view |
| `DebugIgnoreGreen` | 0 | 1: green and amber count as red in the debug view, to test at a light for longer |
| `DebugIgnoreGreenKey` | F3 | the key that switches that: F1 to F24, a letter, a digit, or none |

## The debug view
- A panel in the top left corner. Its first line is the verdict, such as `FIRST AT RED`, `BLOCKED`, `CROSSING CLOSED` or `BRIDGE CLOSED`.
  Below it: the light, the car ahead, how many drivers the game holds at a red (in your lane and beside it), whether
  others are prevented from passing you, how many are kept quiet, how many cars are near, and what is known about a
  stop sign and a railroad crossing or drawbridge ahead.
- A second panel beside it, `PERFORMANCE`: the versions, and what the mod costs in each frame, in milliseconds: the average of
  the last second and the most in one frame in the last 10 s.
  - `Mod` is what it costs with the debug view off, too, and the rows under it add up to it. `Debug view` comes on top
    of that only while the view is on. The time ViceHook and the graphics card take to paint it isn't in it.
  - `Both, by ViceHook` is ViceHook's own count, the one in ViceMenu > Mods. It averages a bit differently.
  - `1.1.0's check` is how long a memory check takes on your PC that versions up to 1.1.0 made about six times a second. It is
    tried once a minute, only while the debug view is on.
  - `Measuring` is about how much of the mod's time the measuring itself takes.
- `from full list` beside `Cars near`: this ViceHook can't search by radius (before 0.32.0), which costs more.
- Green area: the lane ahead. Orange when a car is found in it. Faint while you drive.
- Blue box: your car, while others must stop for you.
- White rings: below 10 mph, every mark for a stop sign within about 50 m. The arrow shows which way traffic drives there,
  where the game tells; otherwise the label says that the direction is unknown. The one that counts for you is red.
- Purple: how far back drivers are quiet, and a box around each car that is.
- A ring and a post in the light's colour: the junction entrance whose light is read.

`ViceHook.log` gets a line when this game build lacks something the mod needs. With the debug view on, it also gets what
is found at stop signs and railroad crossings.

### Is the mod slow for you?
Turn on the debug view (ViceMenu > Plugins > Wait Your Turn), stop at a red light with cars around you, wait 10 seconds and
take a screenshot with both panels in it. Please also say:
- what you notice (stutter, or a lower frame rate), when it happens, and whether it is gone without the mod
- your processor, and which other mods you use
- the frame rate at the same place with the debug view off, and with the mod off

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
