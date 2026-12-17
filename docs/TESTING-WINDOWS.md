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

## Donkey Kong Country Returns HD

Not yet tested here: this PC's copy is being extracted again (NSTool 1.9.2 can't read Returns HD's compressed data,
so it has to be extracted with an emulator's "Extract RomFS/ExeFS"). Results go here when it's done.

Found a problem? [Open an issue](https://github.com/meandmydawgcoco-collab/country-box-windows/issues) with the log
and, after a crash, the `crash_*.dmp` from `Country-Box-data/logs` (never attach game files).
