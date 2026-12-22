# The remaster list: what this fork has

This fork follows a remaster wish-list for both games: community fixes, quality-of-life options and a settings
menu. Below is each item and where it stands. **Done** items are in the build and were tested on Windows 11
(results in [TESTING-WINDOWS.md](TESTING-WINDOWS.md)). **Not yet** items are still open. Nothing here adds game
files: every option works through the game's own code, or on the finished picture.

Every setting lives in `mp4.ini` next to the game, can be changed in the in-game menu (F1 or Esc, or Minus + Plus
on a gamepad) and from the launcher, and applies at once unless it says otherwise.

## Settings and menu

| Item | Status | Where |
| :--- | :--- | :--- |
| In-game settings menu with tabs | Done (upstream): Screen, Sound, Controls, Game, Menu, Advanced | F1 / Esc |
| Settings also in the game's own Options screen (Returns HD) | Done (upstream) | Options |
| Settings that need a restart are marked | Done (upstream): each row says so | menu |
| Settings written safely (temporary file, then renamed) | Done (upstream) | `runtime/cfg.c` |
| `--returns` / `--freeze` direct launch | Done (upstream) | `country-box-launcher.exe --returns` |
| `--verify` check of your copy | Done (upstream) | `country-box-launcher.exe --verify FOLDER` |

## Picture

| Item | Status | Setting |
| :--- | :--- | :--- |
| Window, borderless, window size, render resolution | Done (upstream) | Screen tab |
| Upscaler (FSR 1) and sharpness | Done (upstream) | Screen tab |
| Anisotropic filtering | Done (upstream) | Screen tab |
| VSync modes, frame rate limit, refresh | Done (upstream) | Screen tab |
| Performance overlay (F10) | Done (upstream) | Screen tab |
| **Colour presets: Warm (closer to the Wii), Vivid** | **Done in this fork** | Screen → Colour |
| **Colour-blind correction: protanopia, deuteranopia, tritanopia** | **Done in this fork** | Screen → Colour |
| 16:10 (Tropical Freeze) | Done (upstream) | Screen → Shape |
| Ultrawide 21:9 / 32:9, 16:10 in Returns HD | Not yet: the game's camera and HUD would need changing | |
| **Anti-aliasing: SMAA 1x (High or Ultra preset), or Max (Ultra, a softening pass, no sharpening)** | **Done in this fork** (off by default; on the finished picture, before scaling and colour) | Screen → Anti-aliasing |
| MSAA (the game drawing with multisampling) | Not yet | |

## Sound

| Item | Status | Setting |
| :--- | :--- | :--- |
| Volume | Done (upstream) | Sound tab |
| **Mute while the window is in the background** | **Done in this fork** (on by default) | Sound → Mute in background |
| **5.1 surround sound** | **Done in this fork** (Auto: 5.1 when the PC's output has 6+ channels) | Sound → Speakers |
| Pause when the window is in the background | Done (upstream): the game is told it lost focus | |
| Tropical Freeze Time Trial audio guard | Not yet | |
| Custom music packs | Not yet | |

## Gameplay (Returns HD 1.1.0)

| Item | Status | Setting |
| :--- | :--- | :--- |
| **Infinite lives / no Game Over** | **Done in this fork** | Game → Infinite lives |
| **Screen shake strength (0 % turns it off)** | **Done in this fork** | Game → Screen shake |
| **Instant level restart: Backspace, or both stick clicks** | **Done in this fork** (the pause menu's own Retry) | Game → Instant restart |
| Save states (F5 save, F6 load) | Done (upstream) | |
| Skip intro logos | Not needed: Returns HD on PC shows no logos (title in about 4 s) | |
| Co-op respawn barrel homing, assisted co-op respawn | Not yet: needs two controllers to test | |
| Crisp input / roll-jump buffer | Not yet | |
| Speedrun timer, world-map fast travel | Not yet | |
| Shake-free roll and ground pound | Done (the PC version has no motion controls) | |

The gameplay options are for Returns HD 1.1.0 (the version with the update). Their addresses were found by name in
the game's own metadata with [Il2CppDumper](https://github.com/Perfare/Il2CppDumper); 1.0.0 doesn't get them yet.

## Controls and accessibility

| Item | Status | Setting |
| :--- | :--- | :--- |
| Button prompts (Xbox / Nintendo / automatic), remapping | Done (upstream) | Controls tab |
| Rumble strength, curve, trigger rumble, stick deadzone | Done (upstream) | Controls tab |
| PlayStation layout (cross is A; Automatic picks it for Sony controllers) | Done in this fork; the games only contain Switch button pictures, so the letters on screen stay A/B/X/Y | Controls tab |
| DualSense HD haptics (USB) | Experimental, in this fork; not yet tried on a real DualSense | Controls tab |
| Tropical Freeze game language | Done in this fork (English, French, German, Italian, Spanish, Latin American Spanish, Japanese) | Game tab |
| Toggle-instead-of-hold, subtitle size | Not yet | |

## Safety

| Item | Status |
| :--- | :--- |
| Crash reports (minidump + the game function it happened in) | Done in this fork |
| Save backups at every start (newest 10 kept) | Done in this fork |
| OpenH264 checked by its SHA-256 | Done (upstream) |
| Portable data folder next to the launcher | Done (upstream): `Country-Box-data` |
