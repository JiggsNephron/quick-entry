# Quick Entry

**Hands-free startup for Tequila Native and LarpMoreBetter (LMB) Native.** Skip the camera flyover and open the pause menu once your character is ready, or go straight into gameplay.

[Download the latest release](https://github.com/JiggsNephron/quick-entry/releases/latest)

## Compatibility

Windows x64 · game build **1.0.2.1**

- **Tequila Native 0.7.2** — Turn on **Skip Start Screen** in Tequila. Tequila handles the Player prompt. Quick Entry skips the flyover and optionally opens the pause menu.
- **LMB Native 0.9.1** — Quick Entry waits for shader warm-up and sends one ✕ / A press on the signed-in Player prompt. You choose the account.

## Install

1. Close the game and extract the **win64 ZIP**.
2. Copy `QuickEntry.dll` and `QuickEntry.ini` into the top-level `mods` folder beside `tequila-launcher.exe` or `larp.exe`.
3. On Tequila, enable **Skip Start Screen** (`skip_start = on`). Connect your controller before launching and keep the game in focus.
4. Resume with Options / Menu. To start playing immediately, set `PauseAfterLoading=0` in `QuickEntry.ini`.

Avoid running Quick Entry alongside Faster Startup or other mods that change the same account, controller or camera functions.

## Settings

Edit `mods/QuickEntry.ini` with the game closed. Use `1` for on and `0` for off.

| Setting | Default | What it does |
| --- | --- | --- |
| `SkipCamera` | 1 | Shortens the flyover before you take control. Also applies to matching transitions on later loads. |
| `PauseAfterLoading` | 1 | Opens the pause menu once after the first camera skip and fade into gameplay. Requires `SkipCamera=1`. |
| `ContinueAccount` | 1 | LMB only. Continues with the signed-in player. Set to `0` for manual startup. |
| `SendCross` | 1 | LMB only. Uses controller input to continue. Keep it enabled to avoid a controller-disconnected warning. |

Tequila handles the start screen even with an older Quick Entry INI. Turn off **Skip Start Screen** in Tequila if you prefer to press ✕ / A yourself. For the flyover skip alone, also set `PauseAfterLoading=0`.

On LMB, automatic pause requires both account settings. On either runtime, a cutscene, an existing pause, a timeout or conflicting input can prevent the pause. It won't try again on subsequent loads.

## Troubleshooting

If startup stops at the Player prompt, press ✕ / A manually. On Tequila, check **Skip Start Screen**. On LMB, Quick Entry checks for a compatible runtime, controller input and a warm-up completion message in `larp-startup.log` or `logs/play.log.err`. See `mods/QuickEntry.log` for which step ran.

## Update or remove

Close the game. To update, replace the DLL and keep your INI. To uninstall, remove `QuickEntry.dll`, `QuickEntry.ini` and the optional `QuickEntry.log` from `mods`. Quick Entry leaves saves and the executable on disk unchanged.

## Build

Run `build.cmd` from an x64 Visual Studio 2022 developer prompt with the C++ build tools and Windows SDK installed. The output is `build/QuickEntry.dll`. MinHook is included.

Optional compatibility checks use private copies of your local files. Supply absolute paths, for example `build.cmd test "C:\LMB\larp.exe" "C:\LMB\larp_runtime.dll"`. Use the runtime selected by your launcher.

## Credits and license

Quick Entry is released under the [MIT license](LICENSE). Camera and account handling are adapted from [Faster Startup](https://github.com/Zlizz3R/faster-startup) by Zlizz3R ([MIT notice](LICENSE-upstream.txt)). Includes [MinHook 1.3.4](https://github.com/TsudaKageyu/minhook) by Tsuda Kageyu ([license and notices](LICENSE-minhook.txt)).
