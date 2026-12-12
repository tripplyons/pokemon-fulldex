# Native DS ROM hack builds

FullDex can build native Gen 4 DS games (HeartGold, SoulSilver, Platinum, and supported ROM hacks based on them) from their decompilations against the libntr kit, with no DS emulator.

Every value that a hack changes in compiled code is read from the user's ROM at build time by `tools/native/hacks/hgss/` and `tools/native/hacks/plat/`. No game assets, ROM bytes, or saves are tracked in this repository.

## Supported hacks

| Hack | Base ROM | Game code | Native status |
| --- | --- | --- | --- |
| Sacred Gold 1.05 (Classic) | HeartGold (USA) | `IPKE` | Supported on Android, macOS, and Linux |
| Storm Silver 1.05 (Classic) | SoulSilver (USA) | `IPGE` | Supported (same code layout as Sacred Gold) |
| Renegade Platinum 1.3.0 | Platinum (USA) | `CPUE` | Supported on Android, macOS, and Linux |
| Blaze Black 2 Redux 1.4.1 | Black 2 (USA) | `IREO` | Not supported (no native Black 2 runner) |

## Quick start

One portable script builds both the libntr kit (including FullDex's single-screen widescreen view and DS register layout) and the game binary. It detects the base game from the ROM header (`IPKE`, `IPGE`, or `CPUE`) and stores cached builds under `~/.cache/fulldex-native/` by default.

```sh
# macOS or Linux desktop (host architecture)
python3 tools/native/build.py --target desktop --rom /path/to/hack.nds

# Android arm64 shared library (.so) for FullDex on Android
python3 tools/native/build.py --target android --rom /path/to/hack.nds

# Linux arm64 or x86_64 built inside Docker (uses a Docker volume, no bind-mount FD pressure)
python3 tools/native/build.py --target linux-docker --rom /path/to/hack.nds --out ./out-linux
```

Pass `--clean-only` to enforce upstream's clean-ROM checksum check. Run `python3 tools/native/build.py --help` for cache flags (`--builder`, `--subprojects`, `--sdl2-tgz`, `--enet-tgz`, `--tgz`, `--metang-tgz`, `--ndk`, `--sdl2-so`, `--sdl2-inc`, `--arch`, `--fresh`).

## Requirements

- **Desktop (macOS and Linux):** Python 3.8+, `clang` / `clang++` (Command Line Tools on macOS), `meson`, `ninja`, `cmake`, `git`. On Linux, X11, OpenGL, EGL, ALSA, and PulseAudio development headers (see [Dockerfile](../tools/native/desktop/linux/Dockerfile)).
- **Android:** Android NDK (tested with 27.2.12479018; set `ANDROID_NDK_HOME` or pass `--ndk`) and FullDex for Android's arm64 SDL2 (`build-android-deps/sdl2-arm64-v8a` or `FULLDEX_ANDROID_SDL2`).
- **Linux Docker:** Docker with `linux/arm64` or `linux/amd64` support.
- **FullDex Native Builder:** Downloaded and SHA-256 verified automatically if `--builder` / `FULLDEX_NATIVE_BUILDER` is not provided.

## Output layout and running

- **Desktop (`fulldex-native-heartgold`, `fulldex-native-soulsilver`, or `fulldex-native-platinum`):** Standalone executable, `firmware.bin`, `roms.txt` (plus `header.bin` and `language.csv` for Platinum). Run from that folder with `FULLDEX_ROM` and `FULLDEX_SAVE` set.
- **Android:** Shared library `fulldex-native-<game>.so`, `firmware.bin`, `roms.txt` (plus `header.bin` and `language.csv` for Platinum). Copy the folder beside the ROM on the device (for example `/sdcard/roms/fulldex-native-heartgold/`).

### Android playback

Update both the APK and the native folder beside the ROM. The folder contains the game's pause menu and playback code.

Tap the menu button, then **Settings > Playback**. Recompiled HeartGold, SoulSilver, Platinum and Black share FullDex's saved speed, Hold or Toggle behavior and Smart Fast setting. Tap **Fast** to use the selected behavior. **Max** runs the native game as fast as the device allows and keeps the last numeric speed for emulation. Selecting a numeric speed in either mode clears Max.

Smart Fast slows down for text, the in-game menu and battle commands. **Settings > Sound** controls volume and whether audio plays during fast forward. Native music keeps its normal tempo. If the game already has its own settings file, changes apply to that game. Otherwise they apply to all games using the shared settings.

### Keep clean games and hacks together on Android

Pass `--collection` with the same output folder and a separate work folder for each ROM. For example, build HeartGold and Sacred Gold with these commands.

```sh
python3 tools/native/build.py --target android --collection --rom "Pokemon HeartGold.nds" --work ./work/hg --out ./out
python3 tools/native/build.py --target android --collection --rom "Pokemon SacredGold.nds" --work ./work/sg --out ./out
```

Copy the resulting `fulldex-native-heartgold` folder beside both ROMs. Each build has a subfolder named for its code fingerprint. FullDex checks the manifest before loading a library. It also checks the original flat layout, the parent folder, and the app's `ds/native` folder. Keep distinct ROM filenames for separate hack saves.

### Build Black for Android

Use the English Black ROM (IRBO), CMake, Ninja, `patch`, Python 3.12 or later and the Android NDK. The first run downloads the builder, mobile kit and WebAssembly tools. The source-built Eidos host goes in the APK. The game library stays on your device beside your own ROM.

```sh
python3 tools/native/build.py --target android --collection --rom "Pokemon Black.nds" --work ./work/black --out ./out
SSR_ANDROID_DS_KIT="$PWD/work/black/kit" SSR_ANDROID_ABIS=arm64-v8a tools/android/build_all.sh "/path/to/SoulSilver.nds"
```

The APK build uses SoulSilver for FullDex's tables. Install that APK and copy `out/fulldex-native-black` beside Black. Rebuild both parts together after an update. The runtime reads FullDex's global settings and any override beside the save. The native pause menu becomes available when Black enters the FullDex view after its opening movie.

### Headless desktop test runs

`tools/native/desktop/fd_desktop.cpp` compiles test hooks into the desktop kit so both macOS and Linux builds can be driven without opening a visible window:

- `FULLDEX_HIDDEN=1`: creates a hidden SDL window while still rendering OpenGL frames.
- `FULLDEX_CTL=<dir>`: accepts step-by-step commands (`key`, `touch`, `sdlkey`, `pad`, `wait`, `shot`, `quit`) via `tools/native/desktop/fd_drive.py`.
- `FULLDEX_KEYS`, `FULLDEX_SDL_KEYS`, `FULLDEX_SDL_PAD`, `FULLDEX_SHOT`: batch scripted input and PPM frame capture via `tools/native/desktop/run_headless.py`.
- `FULLDEX_WINDOW=WxH` and `FULLDEX_LAYOUT=single|vertical|horizontal|large`: override window size and layout.
- `SDL_AUDIODRIVER=disk` and `SDL_DISKAUDIOFILE=<path>`: capture raw PCM audio to disk.
- `fdquit.txt`, `SIGTERM`, and `SIGINT`: request clean shutdown with exit code 0.

On Linux inside Docker, `tools/native/desktop/linux/play_linux.sh` wraps `fd_drive.py` over Xvfb and Mesa `llvmpipe`.

## Architecture

### Shared DS register layout (`fd_hw_layout.s`)

libsim's `sim_vars.c` declares DS hardware registers as separate variables, while the SDK and libsim index channels and tables by stride from register 0 (16 sound channels from `SOUND0CNT`, 3D fog/toon/edge/matrix tables, 2D engine clear blocks, and sub-engine VRAM buffers). Both `tools/native/desktop/build_desktop_ntr_kit.py` and `tools/android/native/build_android_ntr_kit.py` generate `fd_hw_layout.s` from libntr's `nitro/hw/X86/ioreg_*.h`:

- `s_reg_PAD_KEYINPUT` initialized to `0x03FF` (no keys held at startup).
- Main and sub palette pairs contiguous (`0x200` bytes apart).
- 3D register tables (`EDGE_COLOR`, `FOG_TABLE`, `TOON_TABLE`, `CLIPMTX_RESULT`, `VECMTX_RESULT`) packed at 4-byte word stride.
- 2D, DMA, timer, VRAM bank, sound (`0x400..0x1000`, padded past channel 15 so out-of-range channel writes never reach sub-engine registers at `0x1000`), and sub-2D register blocks at DS offsets.
- `s_HW_DB_OBJ_VRAM` (`0x40000` bytes) and `s_HW_DB_BG_VRAM` (`0x80000` bytes) sized to match SDK clear sizes.

Every Android and desktop link runs `build_desktop_ntr_kit.check_hw_layout()` via `nm` (before `llvm-strip` on Android) and fails the build if any block drifts out of place.

### Shared 64-bit HGSS fixes (`tools/native/hgss_fixes.py`)

Both `tools/android/native/hgss_build_android.py` and `tools/native/desktop/hgss_build_desktop.py` call `hgss_fixes.apply_all()` on the unpacked `pokeheartgold-pc` tree:

- `patch_sound_heap`: adds `0x80000` bytes to `SND_WORK.heap_buf` in `src/sound.c` because 64-bit `NNSSndHeapBlock` headers are larger than on DS (without it, intro, title, and field music fail to allocate while SFX still play).
- `patch_clear_fast`: rounds `MIi_CpuClearFast` in `port/fd_hg_pc.c` up to `(size + 3) / 4` words to match ARM behavior, fixing hidden opponent HP bars on switch-in during trainer battles.
- `patch_fly_sprite`: deletes `cutIn->monSprite` before freeing its graphics resources in `FieldMoveCutIn_StepFreeMonGraphics` (`src/field/field_move_cut_in.c`), avoiding a 64-bit use-after-free crash when using Fly.
- `patch_wm_buffers`: resizes the five wireless manager buffers from `0xF00` to the kit's native `WM_SYSTEM_BUF_SIZE` (`0x1E00`).
- `patch_bg_scr_guard` and `patch_bg_char_guard`: guard `LoadBgVramScr` and `LoadBgVramChar` in `src/bg_window.c` against NULL data or NULL BG VRAM pointers.

### How ROM hacks are ported

- **HeartGold / SoulSilver (`tools/native/hacks/hgss/hgss_hack.py`):** Trainers, wild encounters, species stats, scripts, maps, and text are loaded from the ROM's NARC files at runtime. Sacred Gold and Storm Silver 1.05 change only the Poke Mart item tables and badge shelf in ARM9 (plus anti-piracy bytes not used by native builds). `hgss_hack.py` reads those tables from the ROM's BLZ-decoded ARM9 into `src/scrcmd_mart.c` and checks the remaining code hash.
- **Platinum (`tools/native/hacks/plat/`):** Renegade Platinum 1.3.0 modifies ARM9 and overlays 11, 16, 21, and 73. Upstream's `plat-fulldex.patch` loads map headers, shiny odds, obedience badges, the 18-type chart, Fairy palettes, Pokedex type animations, and intro species at runtime. `tools/native/hacks/plat/` ports the remaining compiled tables (TM moves, Veilstone 3F mart lists, Game Corner prizes, 86 Pokemon icon palettes) and the `BattleSystem_TypeMatchup` row limit into the decomp tree before code generation. See [tools/native/hacks/plat/README.md](../tools/native/hacks/plat/README.md) for the complete symbol table.

## Feature matrix

Every cell marked "yes" has been verified in headless or emulator test runs with FullDex's single-screen widescreen view (`ntr_view.cpp`):

| Feature | Android (SG / RP) | macOS desktop (SG / RP) | Linux arm64 Docker (SG / RP) |
| --- | --- | --- | --- |
| Clean build and `check_hw_layout` pass | yes / yes | yes / yes | yes / yes |
| Single-screen wide overworld and battle | yes / yes | yes / yes | yes / yes |
| Touch input (battle, menus, Poketch/Pokedex) | yes / yes | yes / yes | yes / yes |
| Audio output (music and SFX, 16 channels) | yes / yes | yes / yes | yes / yes |
| Fast forward (keyboard and controller) | yes / yes (8.1x) | yes / yes (8.1x) | yes / yes (10.2x-11.6x) |
| In-game save and reload across sessions | yes / yes | yes / yes | yes / yes |
| Hack-specific encounters, trainers, marts, Fairy type | yes / yes | yes / yes | yes / yes |
