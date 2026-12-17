# Country-Box Windows: playtest results

PC: Windows 11 (64-bit), laptop with integrated AMD graphics (Vulkan), 14 GB of memory. Game copies extracted by
their owner from their own cartridges' dumps. Every run used upstream's own test tools: the level warp
(`CB_TF_WARP`), the Tropical Freeze traversal bot (`CB_TF_BOT`) and the level sweep (`core/tools/sweep.py`), which
logs every frame's time.

## Donkey Kong Country: Tropical Freeze 1.0.2

Copy check: "complete and correct", version 1.0.2, 88 files. Prepare: 4 min 12 s, no errors.
Boot: title screen at 1920x1080, correct.

| Level | Kind | Run | Average frame | Worst 1% | Result |
|---|---|---|---|---|---|
| Mangrove Cove boss | boss | 4 min | 16.67 ms (60 fps) | 20.1 ms | no crash, correct picture |
| Mangrove Cove 1-1 | normal | 4 min | 16.67 ms (60 fps) | 20.5 ms | no crash, correct picture |
| Mangrove Cove mine cart | mine cart | 4 min | 16.67 ms (60 fps) | 19.8 ms | no crash, correct picture |
| Autumn Heights Rambi level | Rambi | 4 min | 16.67 ms (60 fps) | 20.3 ms | no crash, correct picture |
| Autumn Heights rocket barrel | rocket barrel | 4 min | 16.67 ms (60 fps) | 19.9 ms | no crash, correct picture |
| Bright Ocean 1st level | underwater | 4 min | 16.67 ms (60 fps) | 20.1 ms | no crash, correct picture |
| Juicy Jungle level | normal | 4 min | 16.67 ms (60 fps) | 19.9 ms | no crash, correct picture |
| Donkey Kong Island 1st level | normal | 4 min | 16.67 ms (60 fps) | 20.0 ms | no crash, correct picture |

### With this fork's own build (1.0.12-win.3, from GitHub)

Fresh install, copy check, Prepare (5 min 45 s), then:

| Test | Result |
|---|---|
| `CB_CRASH_TEST=1` (crash on purpose) | `logs/crash_<date>_<time>.dmp` written (54 KB, valid `MDMP`), log line names the fault. win.1/win.2 wrote an empty file: fixed in win.3 |
| Autumn Heights 1st level, 3 min | 16.67 ms (60 fps), worst 1% 20.2 ms, no crash |
| Autumn Heights boss, 3 min | 16.67 ms (60 fps), worst 1% 20.2 ms, no crash |
| Save backup | `backups/dkctf/<time>/` made at each start, newest 10 kept |

## Donkey Kong Country Returns HD 1.1.0

Copy check: "complete and correct", version 1.1.0, 367 files. Prepare: 49 min the first time (769 files of game
code; later changes to the runtime rebuild in under a minute). Boot: title screen after about 4 s (the game shows
no logos first); a new game plays the opening movie, then 1-1, with picture and sound.

Ten levels from an empty save, 90 s each, warped to with `CB_WARP` (`core/tools/sweep.py`):

| Level | Kind | Average frame | Worst 1% | Result |
|---|---|---|---|---|
| Jungle, 2nd level (`l02_jungle_cling`) | normal | 16.67 ms (60 fps) | 20.7 ms | no crash, correct picture |
| Jungle boss (`l07_jungle_boss_mugly`) | boss | 16.67 ms (60 fps) | 21.8 ms | no crash, correct picture |
| Beach (`l04_beach_cannonballattack`) | normal | 16.67 ms (60 fps) | 19.7 ms | no crash, correct picture |
| Ruins (`l03_ruins_shipattack`) | normal | 16.67 ms (60 fps) | 21.9 ms | no crash, correct picture |
| Cave (`l04_cave_clingcarts`) | mine cart | 16.67 ms (60 fps) | 21.9 ms | no crash, correct picture |
| Forest (`l05_forest_vineride`) | normal | 16.67 ms (60 fps) | 19.9 ms | no crash, correct picture |
| Cliff (`l03_cliff_minecart`) | mine cart | 16.67 ms (60 fps) | 22.1 ms | no crash, correct picture |
| Factory (`l04_factory_rocketbarrel`) | rocket barrel | 16.67 ms (60 fps) | 22.6 ms | no crash, correct picture |
| Factory boss (`l10_factory_boss_robotchicken`) | boss | 16.67 ms (60 fps) | 22.2 ms | no crash, correct picture |
| Volcano (`l07_volcano_eruption`) | normal | 16.67 ms (60 fps) | 21.6 ms | no crash, correct picture |

Donkey Kong stays at each level's start in these runs (Super Guide only starts from the island map). Played runs
with a button script (`CB_WARP_KEEP_SCRIPT=1`), running and jumping through the Jungle's 2nd level and losing lives: 59.5–59.8 fps.

### The new options (1.0.12-win.4)

| Option | Test | Result |
|---|---|---|
| Infinite lives | Jungle 2nd level, walking into enemies for 70 s | off: balloons 3 → 0; on: still 3 after the same deaths |
| Instant restart | Jungle 2nd level, both stick clicks at 62 s | the level wipes and starts over at once; no crash |
| Colour | the title screen, the real screen captured | Warm, Protanopia change the output as intended; off is unchanged |
| Screen shake | Jungle boss fight at 100 %, 50 %, 0 % | the game's shake is scaled (logged at 50 % and 0 %); 60 fps, no crash |
| Mute in background | not measured (no way to record the PC's sound output here) | |

Two bugs were found and fixed while testing, before release: the first restart crashed the game (it ran inside the
game's object update), and infinite lives and screen shake had no effect (they hooked functions the levels never call).

Found a problem? [Open an issue](https://github.com/meandmydawgcoco-collab/country-box-windows/issues) with the log
and, after a crash, the `crash_*.dmp` from `Country-Box-data/logs` (never attach game files).
