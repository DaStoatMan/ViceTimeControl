# Time Control

Change how fast time passes in GTA VI, and what time it is, from a simple in-game menu.

One file, `TimeControl.asi`, works on [ViceHook](https://github.com/0x000NULL/vicehook) and
[V.I.S.E.](https://github.com/letilav0/VISE). It also has support for ScriptHook VI, which hasn't been tried in the game yet.

## Features

- **Speed:** the game's own, stopped, or a day of 10 minutes up to 24 hours. Or set the exact real seconds per game minute.
- **Time:** pick an hour and minute, or jump to morning, noon, evening and so on.
- **Match my PC's clock:** the game shows the same time as your PC, in real time.
- **Keep my time:** puts your time back after a bed or a mission changes it.
- **Your own menu key**, and settings that are remembered.

## Requirements

- GTA VI on 64-bit Windows
- One script hook: ViceHook 0.9.1 or newer, V.I.S.E. (tried with 0.9.7), or ScriptHook VI with ABI 1.5 or newer

There is nothing else to install: no Visual C++ runtime and no other mods.

## Install

Close the game first.

| Script hook | Copy these files | Into |
| --- | --- | --- |
| ViceHook | `TimeControl.asi`, `TimeControl.manifest.ini` | The `mods` folder that has `ViceHook.dll` |
| V.I.S.E. | `TimeControl.asi` | The `plugins` folder next to the program that runs the game, such as `vodka.exe` |

Ports that load the `mods` folder themselves, such as LarpCity and LarpMoreBetter, work too: `TimeControl.asi` then starts
itself on the script hook, about 5 seconds after the game's scripts begin to run. Use one script hook, not two.

Start the game, load your save and press **PgUp**. The clock is left alone until you change something.

To remove it, delete the `TimeControl` files from that folder.

## Controls

| Key | Does |
| --- | --- |
| PgUp | Opens and closes the menu |
| Up, Down | Move between the rows |
| Left, Right | Change a value. Hold for more |
| Enter | Set the time, jump, or switch an option |
| Backspace | Closes the menu |

The number pad works too: 8, 2, 4 and 6 to move, 5 for Enter and 0 for Backspace.

To change the menu key, pick **Menu key** in the menu, press Enter and then the new key.

## Settings

The menu saves your settings in `TimeControl.ini`, which is made next to the plugin on the first start. You can also edit it
while the game is closed. Every setting is explained in the file.

`seconds_per_minute` is how many real seconds one game minute takes:

| Seconds | A full day takes |
| --- | --- |
| 0.417 | 10 minutes |
| 2 | 48 minutes |
| 5 | 2 hours |
| 60 | 24 hours, real time |

## If something doesn't work

Look at `TimeControl.log`, next to the plugin.

- **There is no log:** neither the game port nor the script hook loaded the plugin. Check that it is in the right folder.
- **The log says no script hook has started it:** the port loaded the plugin, but there is no `ViceHook.dll` in the game.
- **The menu doesn't open:** the log says which key opens it, and on ViceHook also if something else uses that key.
- **The menu says something else keeps changing the clock:** another mod or a mission has it. Your settings come back when it stops.
- **The menu says the server sets the time:** you are on a VicePlayMP multiplayer server, which decides the time for everyone.

## Build it yourself

You need Visual Studio 2022 or newer with the C++ tools, and CMake 3.21 or newer. In this folder:

```
cmake -S . -B build -A x64
cmake --build build --config Release
```

There is nothing to download or link: the script hooks' headers are included.

| In `third_party` | From | Version | License |
| --- | --- | --- | --- |
| `vicehook` | [ViceHook](https://github.com/0x000NULL/vicehook) SDK | 0.28.1 | MIT |
| `vise` | [V.I.S.E.](https://github.com/letilav0/VISE) SDK | ABI 1.10 | MIT |
| `shvi` | V.I.S.E.'s header for ScriptHook VI | ABI 1.14 | MIT |

The finished files are in `build/mods-drop`.

<details>
<summary>Running the tests</summary>

The tests make a stand-in for ViceHook, so build them in a folder of their own. In PowerShell:

```
cmake -S . -B "$env:TEMP/TimeControlTests" -A x64 -DTIMECONTROL_TESTS=ON
cmake --build "$env:TEMP/TimeControlTests" --config Release
ctest --test-dir "$env:TEMP/TimeControlTests" -C Release
```

</details>

## License

[MIT](LICENSE). The headers in `third_party` keep their own MIT licenses, which are next to them.

## Credits

- [ViceHook](https://github.com/0x000NULL/vicehook) by Ethan Aldrich, and
  [V.I.S.E.](https://github.com/letilav0/VISE) by letilav0, for their SDKs.
- The names and ids of the game's functions are from the GTA VI NativeDB by ScriptHook VI, under
  [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/).

Not affiliated with Rockstar Games or Take-Two.
