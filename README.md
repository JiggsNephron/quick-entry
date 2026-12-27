# Quick Entry

**Hands-free startup for LarpMoreBetter (LMB) Native.** Start the game, let the loading artwork play, and come back to your character with the pause menu open. Turn off automatic pause to go straight into gameplay.

[Download the latest release](https://github.com/JiggsNephron/quick-entry/releases/latest)

## Compatibility

Experimental Windows x64 mod for **LMB Native 0.9.1** and **game build 1.0.2.1**. Hands-free startup and pause were tested in-game with the LMB-DLC runtime and a wired DualSense. The generic runtime has matching support but hasn't been tested in-game.

Connect your controller before launching. Quick Entry waits for shader warm-up and sends a single ✕ / A press on the signed-in Player prompt. It leaves account selection to you. The camera skip shortens the overview before you take control. It can also shorten matching transitions on later loads.

## Install

1. Close the game and download the **win64 ZIP** from Releases.
2. Extract it and copy `QuickEntry.dll` and `QuickEntry.ini` into the `mods` folder beside `larp.exe`.
3. Launch normally. Keep the game in focus during startup. Use Options / Menu to resume.

Avoid running Quick Entry alongside Faster Startup or other mods that change the same account, controller or camera functions.

## Settings

Edit `mods/QuickEntry.ini` with the game closed. All four options are enabled in the download. Use `1` for on and `0` for off.

| Setting | What it does |
| --- | --- |
| `SkipCamera` | Shortens the camera flight that delays control after loading. |
| `PauseAfterLoading` | Opens the native pause menu once after automatic entry, the first camera skip and the fade into gameplay. Set to `0` to play immediately. |
| `ContinueAccount` | Continues with the signed-in player. Set to `0` for manual startup with just the camera skip. |
| `SendCross` | Uses controller input for Continue. Keep this on for hands-free startup and automatic pause. Turning it off while Continue is enabled can cause a controller-disconnected warning. |

Automatic pause requires all four options. It can skip the pause during a cutscene, an existing pause, a timeout or conflicting input. It won't try again on subsequent loads.

## Troubleshooting

If startup stops at the Player prompt, press ✕ / A manually. Quick Entry checks for a compatible runtime, controller input and a warm-up completion message in `larp-startup.log` or `logs/play.log.err`. See `mods/QuickEntry.log` for which step ran. Changes to startup timing can cause a simulated press to reach a different prompt.

## Update or remove

Close the game. To update, replace the DLL and keep your INI. To uninstall, remove `QuickEntry.dll`, `QuickEntry.ini` and the optional `QuickEntry.log` from `mods`. Quick Entry leaves saves and the executable on disk unchanged.

## Build

Run `build.cmd` from an x64 Visual Studio 2022 developer prompt with the C++ build tools and Windows SDK installed. The output is `build/QuickEntry.dll`. MinHook is included.

Optional compatibility checks use private copies of your local files. Supply absolute paths, for example `build.cmd test "C:\LMB\larp.exe" "C:\LMB\larp_runtime.dll"`. Use the runtime selected by your launcher.

## Credits and license

Quick Entry is released under the [MIT license](LICENSE). Camera and account handling are adapted from [Faster Startup](https://github.com/Zlizz3R/faster-startup) by Zlizz3R ([MIT notice](LICENSE-upstream.txt)). Includes [MinHook 1.3.4](https://github.com/TsudaKageyu/minhook) by Tsuda Kageyu ([license and notices](LICENSE-minhook.txt)).
