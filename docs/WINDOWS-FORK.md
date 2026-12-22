# Country-Box Windows: what this fork adds, and where each item stands

Country-Box Windows follows [zWalt01/Country-Box](https://github.com/zWalt01/Country-Box) and keeps its launcher,
its `--returns` / `--freeze` direct boot, its RecompLauncher manifest and its rules: **bring your own extracted copy**,
no game files, keys or decryption tools in this repository or its releases.

"Works" means it is in the release and was checked with the real games on Windows 11.

## Works now

| Item | Where |
|---|---|
| Windows build made by GitHub, one zip, nothing to install: the toolchain is inside and Prepare fetches Cisco's OpenH264 itself (SHA-256 checked) | upstream release workflow |
| OpenH264 download falls back to Windows' `curl.exe` on `CERTIFICATE_VERIFY_FAILED` (hash check unchanged) | upstream PR #62 |
| Prepare keeps to the RAM limit per build job (no running out of memory on 16 GB) | upstream PR #78 |
| No launcher crash on folder names outside Latin and Cyrillic | upstream PR #77 |
| Crash minidumps: `logs/crash_<date>_<time>.dmp` (stacks and registers only) and a log line with the game function | `core/runtime/main.c` |
| Rolling save backups before every start (`backups/<game>/<time>/`, newest 10) | `launcher/src/library.cpp` |
| Portable: everything in `Country-Box-data` next to the launcher | upstream |
| Your copy checked file by file (Returns HD 1.0.0 / 1.1.0, Tropical Freeze 1.0.0 / 1.0.2) | upstream `--add` / `--verify` |
| Level warp, Tropical Freeze traversal bot, freeze watchdog, level sweep with frame-time report | upstream test tools (`CB_TF_WARP`, `CB_TF_BOT`, `CB_WATCHDOG`, `core/tools/sweep.py`) |
| Anti-aliasing: SMAA 1x, High, Ultra or Max (off by default), both games, in the menu, the launcher and RecompLauncher | `core/runtime/vk_smaa.c`, `shaders/smaa/` ([iryoku/smaa](https://github.com/iryoku/smaa), MIT) |
| Launcher in Simplified Chinese (button at the top right) | `launcher/src/lang.cpp`, `lang_zh.inc` (issue #4) |
| Tropical Freeze game language setting; PlayStation button layout (Automatic picks it for Sony controllers); DualSense HD haptics over USB (experimental) | `core/runtime/settings.c`, `input_sdl.c`, `ov_input.c` (issue #1) |

## Being worked on

Each of these changes what the game does, so the part of the game's code that does it has to be found first in the
recompiled code, then hooked, then tested in the game. An item moves up only once it works.

| From the plan | What it needs |
|---|---|
| Esc settings overlay with `[Live]` / `[Restart Required]` badges, restart banner, Apply dialog, atomic `CountryBoxRemaster.ini` | the launcher's settings list and an in-game ImGui layer |
| Tropical Freeze shader pre-warm at start and before levels, cache tagged by GPU and driver | the existing pipeline cache (`pipeline-cache.bin`), warmed on worker threads |
| F1 performance and shader-compile overlay | the runtime's frame and pipeline counters |
| `--verify` self-check: OpenH264 hash, settings, disk space, Vulkan 1.2 | the launcher |
| Smart co-op respawn homing, assisted co-op respawn, infinite lives | the respawn barrel and lives code |
| Crisp input / roll-jump buffer, dedicated roll without shaking | the player input code |
| Time Trial audio guard | the Time Trial restart path |
| Lighting / LUT presets, colourblind filters, screen shake and rumble sliders | new post-process pass, camera and rumble hooks |
| Aspect ratios 16:10, 21:9, 32:9 with HUD safe zone | upstream issues #28 and #44 |
| External music packs (`music/<game>/manifest.json`, your own files only) | the audio streaming layer |
| Instant level restart, speedrun timer, world-map fast travel, cutscene skip, skip intro logos | game flow hooks |
| Controller glyphs, HUD scale, subtitle scale, toggle-vs-hold | HUD and input hooks |

## Playtesting

See [TESTING-WINDOWS.md](TESTING-WINDOWS.md) for what was played, on which PC, and the results.
