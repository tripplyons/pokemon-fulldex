# Native DS ROM hacks: builds and feature matrix

This page is a reference for the native path of three DS ROM hacks on Android, macOS and Linux. It gives the
build command for each hack and platform, how to run and test each build with no window, and what was checked,
cell by cell.

The results come from the board of agent run r16 (December 2026). Each cell names the board fact that holds its
evidence, as `#NNN`. The evidence itself (logs, screenshots, saves) is kept outside the repository, in the run's
thread storage, and is not tracked. No ROM, game code, game data or save is tracked here: the builds read the
ROM you give them and write only to their work folder.

## What the native path is

"Native" means the game built from its decompilation against the libntr kit (libsim) and run as a program, with
no DS emulator. The program reads the ROM's files (maps, scripts, text, trainers, wild encounters) while it runs,
so a hack's data reaches it with no work. What a hack changes in the compiled code (the ARM9 and the overlays)
must be carried into the decompilation's source at build time. See [What each hack changes in code](#what-each-hack-changes-in-code-and-how-it-is-ported).

| Hack | ROM file | Base game | Native path |
| --- | --- | --- | --- |
| Sacred Gold 1.05 Classic | `Pokemon SacredGold.nds` | HeartGold (US, IPKE) | Android, macOS, Linux |
| Renegade Platinum 1.3.0 | `Pokemon Renegade Platinum (v1.3.0).nds` | Platinum (US, CPUE) | Android, macOS, Linux |
| Blaze Black 2 Redux 1.4.1 | `Pokemon Blaze Black 2 Redux Complete (v1.4.1).nds` | Black 2 (US, IREO) | Not supported (see [Blaze Black 2 Redux](#blaze-black-2-redux-not-supported)) |

The commands below use `ROMS=~/Documents/roms`. Any folder works.

## Two kits for macOS and Linux

Two kits build the desktop games. They give the same game and differ in how the picture and input are made.

| | Upstream's prebuilt kit | The fork's kit |
| --- | --- | --- |
| Scripts | `tools/mac/hgss`, `tools/mac/plat`, `tools/linux/native` | `tools/native/desktop` |
| libsim | prebuilt, from upstream's FullDex Native Builder (Mac 1.9.1, Linux 1.9), fixed at link time | built from source with the Android kit's patches, plus `libfdview` from `tools/android/native/ntr_view.cpp` |
| Wide view | `Wide=1` in `fulldex-native.ini`. A real wide picture needs a wide window too: `WindowWidth=1024` and `WindowHeight=576` in `sim_config.ini` `[General]`. One screen shows at a time; touch menus switch the window to the 4:3 bottom screen (#644, #658, #705) | The view Android uses: wide overworld, wide battle with the command and move panels merged beside the text box, the start menu as a panel over the wide field (#720, #724) |
| State | Sacred Gold and Renegade Platinum on macOS and Linux | Sacred Gold on macOS. Linux and Renegade Platinum in progress |

Use upstream's kit when you need Renegade Platinum on the desktop, or Linux today: it is the path with the full
checklist on both hacks. Use the fork's kit for Sacred Gold on macOS when you want the same wide view as
Android.

<!-- In progress: the fork's kit on Linux in Docker (intent #728) and Renegade Platinum in the fork's kit on
macOS (intent #729). Fill their build rows and matrix columns when those intents finish. -->

## Build commands

Each command builds from the ROM file and exits 0 on success. Times are wall-clock times measured on an Apple
silicon Mac (16 CPUs) while other builds ran.

### Android

Inputs: the Android NDK 27.2.12479018, FullDex for Android's arm64 SDL2 build (`build-android-deps/sdl2-arm64-v8a`),
and upstream's FullDex Native Builder (its `hgss/` and `plat/` folders, from the 1.9 folder or the Linux 1.9
tarball). To install the game you also need the FullDex APK: build it with `tools/android/build_all.sh`
(Android SDK with build-tools 34.0.0 and platform android-34, JDK 17; see [DEVELOPING.md](DEVELOPING.md#android-build)).

```sh
# Sacred Gold. Inputs by environment: NDK, SDL2_SO, SDL2_INC, BUILDER, SUBPROJECTS, FIRMWARE, TGZ, JOBS
tools/android/native/build_sacred_gold_android.sh "$ROMS/Pokemon SacredGold.nds" WORK

# Renegade Platinum. Inputs by environment: FD_NDK, FD_SDL2, FD_NATIVE_BUILDER or FD_NATIVE_BUILDER_TAR,
# FD_SUBPROJECTS, FD_PLAT_TGZ, FD_METANG_TGZ, FD_JOBS
tools/android/native/build_renegade_platinum_android.sh "$ROMS/Pokemon Renegade Platinum (v1.3.0).nds" WORK
```

| Hack | Time from an empty folder | Output |
| --- | --- | --- |
| Sacred Gold | 75 s (#574, intent #560); 86 s and 91 s in later runs (#723, #731) | `WORK/out/fulldex-native-heartgold/` (`fulldex-native-heartgold.so`, `firmware.bin`, `roms.txt`) |
| Renegade Platinum | 115 s (#583); 97 s with `tools/native/hacks/plat` (#613); 1:44 with the wide view (#659) | `WORK/out/fulldex-native-platinum/` |

Each script builds the Android kit for its game (`build_android_ntr_kit.py --games heartgold` or `platinum`) and
then the game with `--hack`. Copy the output folder beside the ROM on the device, for example
`/sdcard/roms/fulldex-native-heartgold/`. FullDex for Android then plays that ROM natively.

### macOS, upstream's kit

Inputs: Apple's Command Line Tools and Python 3.8 or later. Without `--builder`, the script downloads upstream's
Mac builder 1.9.1 (the URL in `frontend/native_pc_mac.h`, 125 MB) into WORK, with retry and HTTP Range resume,
and checks its SHA-256. Hosts: github.com, codeload.github.com, objects.githubusercontent.com,
release-assets.githubusercontent.com.

```sh
python3 tools/mac/hgss/hgss_build_mac_hack.py --rom "$ROMS/Pokemon SacredGold.nds" --work WORK
python3 tools/mac/plat/build_rp_mac.py --rom "$ROMS/Pokemon Renegade Platinum (v1.3.0).nds" --work WORK
```

| Hack | Time from an empty folder | Output |
| --- | --- | --- |
| Sacred Gold | 75.7 s, arm64 (#641) | `WORK/out-mac/fulldex-native-heartgold/` |
| Renegade Platinum | 90.2 s (#688); 110 s in an agent sandbox after the resume fix (#712) | `WORK/out-mac/fulldex-native-platinum/` |

Both scripts add link-time fixes to upstream's kit, each found by running the game: the DS registers at their DS
offsets (#606, #631, #591), a larger sound heap so music plays (#640), and a hidden window for tests.
`build_rp_mac.py` makes the game end cleanly on `fdquit.txt`, SIGTERM and SIGINT (#713).

<!-- In progress: intent #643 adds to hgss_build_mac_hack.py the sound block padded past channel 15 (#663),
the libgx BG2 character base fix (#699), a state-reacting driver (sgm_drive.py) and the MIi_CpuClearFast fix.
Sacred Gold's macOS upstream-kit cells for battle, trainers, marts and the bottom screen come from that build.
Update this paragraph when it lands. -->


### macOS, the fork's kit

Inputs by environment: `BUILDER` (upstream's FullDex Native Builder 1.9 folder), `SUBPROJECTS`, `FIRMWARE`,
`SDL2_TGZ` (SDL2 2.32.10, else downloaded), `ENET_TGZ`, `TGZ` (pokeheartgold-pc, else downloaded), `JOBS`.

```sh
tools/native/desktop/build_sacred_gold_desktop.sh "$ROMS/Pokemon SacredGold.nds" WORK
```

| Hack | Time from an empty folder | Output |
| --- | --- | --- |
| Sacred Gold | 96 s, arm64 (#719) | `WORK/out/fulldex-native-heartgold/` (program, `firmware.bin`, `roms.txt`) |
| Renegade Platinum | in progress | |

<!-- In progress: tools/native/desktop/build_renegade_platinum_desktop.sh (intent #729). -->

### Linux in Docker

Inputs: Docker (on a Mac, a Colima profile; the scripts take the socket from `DOCKER_HOST` or `--docker-host`),
and upstream's `FullDex-Native-Builder-1.9-linux.tar.xz` (the URL is `kNativeLinuxToolsUrl` in
`frontend/native_pc_linux.h`). The build stage of `tools/linux/native/Dockerfile` is arm64 Python plus zig
0.17.1, which cross-compiles to the kit's x86_64 target, so nothing runs under emulation while building (#700).

```sh
tools/linux/native/hgss/build_sacred_gold_linux.sh --builder FullDex-Native-Builder-1.9-linux.tar.xz \
    --rom "$ROMS/Pokemon SacredGold.nds" --work WORK [--docker-host URL]

tools/linux/native/plat/build_renegade_platinum_linux.sh --builder FullDex-Native-Builder-1.9-linux.tar.xz \
    --rom "$ROMS/Pokemon Renegade Platinum (v1.3.0).nds" --out OUT [--volume NAME] --clean
```

| Hack | Time | Output |
| --- | --- | --- |
| Sacred Gold | 252 s from an empty folder in the first run (#584). The independent check failed 3 of 3 times from an empty folder (#711, #716), see below | `WORK/out/fulldex-native-heartgold/` (x86_64 program, `firmware.bin`, `.roms.txt`) |
| Renegade Platinum | 399 s from an empty volume (#690); 448 s on a Colima profile with no Rosetta, image build included, byte-identical program (#700); 63 s for a rebuild (#618) | `OUT/fulldex-native-platinum/` (x86_64 ELF) |

Sacred Gold's build from an empty work folder is not reliable yet. The check saw ENFILE in the tree copy and
zig cache "Unexpected" errors on the bind-mounted work folder; the same command run again in the same folder
exits 0 in 24 s (#716). With the build tree on a Docker volume it exited 0 three times of three (131 to 161 s,
#736). A separate first-run failure is GitHub's `/archive/` URL answering HTTP 504 (#736).

<!-- In progress: intent #718 moves Sacred Gold's Linux build tree to a Docker volume (--volume) and retries
the source download. When it lands, update the command and the time above from its facts. -->

## Run and test with no window

### macOS

Upstream's kit, Sacred Gold: `run_headless.py` copies the program into a run folder and starts it with
`FULLDEX_HIDDEN=1` (a hidden window that still draws), `FULLDEX_ROM`, `FULLDEX_SAVE`, scripted keys and touches
(`FULLDEX_KEYS`, frames `A-B:NAME` or `A-B:Tx.y`), shots (`FULLDEX_SHOT`) and SDL's disk audio driver.

```sh
python3 tools/mac/hgss/run_headless.py --game WORK/out-mac/fulldex-native-heartgold --rom ROM --run RUNDIR \
    --save-from SAVE --keys '600-610:A,900-905:START' --shots 1100 --until 1100 --png
```

`--ini CapFrameRate=false` removes the frame cap; `--ini Wide=1` sets `fulldex-native.ini`.

Upstream's kit, Renegade Platinum: start the program in its output folder with `FULLDEX_HIDDEN=1`,
`FULLDEX_ROM=ROM`, `FULLDEX_SAVE=rp.sav` and `RPM_CTL=ctl.txt`. The program does the lines appended to
`ctl.txt` (`key NAME N`, `touch X Y N`, `pad NAME N`, `wait N`, `shot PATH`; see `tools/mac/plat/rpm_ctl.c`) and
writes `done LINE frame F` to `ctl.txt.log`. `rpm_quit_test.py` checks the clean quit. `rpm_hackcheck.py --rom ROM
--tree WORK/tree` compares the build tree and the ROM's tables (it writes nothing).

The fork's kit: `tools/native/desktop/run_headless.py` takes the same options as the upstream one plus
`--sdl-keys` (real SDL key events), `--pad` (a virtual SDL game controller), `--layout` and `--window`.
`fd_drive.py` drives a running game step by step:

```sh
python3 tools/native/desktop/fd_drive.py start --game WORK/out/fulldex-native-heartgold --rom ROM --run RUN --save-from SAVE
python3 tools/native/desktop/fd_drive.py do --run RUN "wait 900" "key A 6" "sdlkey Space 1200" "pad righttrigger 600" "touch 128 60 6" "shot field"
python3 tools/native/desktop/fd_drive.py stop --run RUN
```

Notes:

- A hidden window never has focus. SDL drops a controller's input from the background unless
  `SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS=1` is set; the test hooks set it (#654, #722).
- Measure audio with `SDL_AUDIODRIVER=disk` and `SDL_DISKAUDIOFILE`. This does not change the Mac's sound device
  or settings.
- The games need a GL context. In an agent's sandboxed shell, the Mac Renegade Platinum game ended with exit
  139; it runs outside the sandbox (#695, intent #669).

### Linux in Docker

The run images come from `tools/linux/native/Dockerfile`: `run-box64` (arm64 Debian with box64, Xvfb, Mesa
llvmpipe and SDL2; for an arm64 Docker host) and `run` (amd64; for an x86_64 host).

```sh
# Sacred Gold: the full checklist (boot, walk, battle, keys, menus, save, reload, pad, ffwd, wide, audio)
tools/linux/native/hgss/sg_play.py --game WORK/out/fulldex-native-heartgold --save SAVE.sav --out EVIDENCE [--steps keys,menus]

# Renegade Platinum: a timed run, or a session driven step by step
tools/linux/native/plat/run_renegade_platinum_linux.sh --game OUT/fulldex-native-platinum --save SAVEDIR -t 120
tools/linux/native/plat/play_rp_linux.sh start --game OUT/fulldex-native-platinum --save SAVEDIR --scale 1
tools/linux/native/plat/play_rp_linux.sh key A
tools/linux/native/plat/play_rp_linux.sh touch 128 80
tools/linux/native/plat/play_rp_linux.sh shot field
tools/linux/native/plat/play_rp_linux.sh stop
```

Notes:

- Set `InternalResolutionScale=1` in `sim_config.ini` (`--scale 1`). The default, 10, costs most of the frame in
  Mesa's software renderer.
- Run speed on an Apple silicon Mac (#692, #603): box64 about 60 game frames a second alone and 29 to 41 with
  three games at once; the amd64 image under Rosetta (a Colima vz profile with Rosetta on) 24.5; the amd64
  image under qemu (no Rosetta) 1 to 4. Use `run-box64` on arm64. Default box64 settings once died with SIGILL;
  the image sets `BOX64_DYNAREC_BIGBLOCK=0` (#603).
- Keyboard: xdotool on Xvfb with libsim's default keys (A=z, B=x, X=c, Y=v, L=q, R=e, START=Return,
  SELECT=Shift_R, arrows; Space holds fast forward, Tab toggles it).
- Controller: a uinput Xbox 360 pad, `tools/linux/native/hgss/vpad.c` or `tools/linux/native/plat/virtual_pad.py`.
  The game's container needs `/dev/input` (`-e SDL_JOYSTICK_DISABLE_UDEV=1 -D "--device-cgroup-rule=c 13:* rmw"
  -D -v -D /dev/input:/dev/input`) and the pad's container `--device /dev/uinput` (#651).
- Touch in `play_rp_linux.sh` follows the window's shape: in a 2:3 window the bottom screen is below the top
  one; in a wide window the touch menu is the bottom screen alone, 4:3 and centered (#733).
- Audio: `-e SDL_AUDIODRIVER=disk -e SDL_DISKAUDIOFILE=/game/audio.raw` (#650).
- While `FULLDEX_KEYS` is set, even to an empty value, libsim ignores the keyboard's and the controller's buttons
  (#673). Test real input in a session without it.

### Android emulator

1. Start the AVD with no window: `emulator -avd fulldex_arm64 -port 5560 -read-only -no-window -gpu host
   -no-audio -no-boot-anim`. Give `adb -s emulator-5560` on every call. Never use a physical device for these
   tests.
2. Install the APK (`adb install -r build-android-dist/pokemon-ds-wide-android.apk`). Push the ROM and the output
   folder to `/sdcard/roms/`. Remove `/sdcard/roms/fdview` if it exists: when it is there, `ntr_view.cpp` writes
   picture dumps into it, and the game runs at 4 to 7 frames a second instead of 52 to 57 (#735).
3. Start the game through the app's native path:
   `am start -n io.github.mamesj.pokemonds/.GameActivity -a android.intent.action.VIEW -d file:///sdcard/roms/<ROM file name, URL-encoded>`.
4. Keys: `input keycombination -t <ms>`; `input keyevent` presses have zero length and libsim misses them.
   Touches: held swipes of 200 ms or more (#561). Controller: a uinput pad (about 40 lines of C, built with the
   NDK); `input gamepad` does not reach SDL (#661).
5. Saves: push a save as `files/saves/<save name>.sav` in the app's data, owned by the app's user and group
   `ext_data_rw`, mode 660 (#683). Fast forward toggle mode: `fast_button=toggle` in the app folder's
   `settings.cfg`, readable by the app (#639).
6. Logs: `adb logcat` (the `fdview` and `fdinput` lines) and `native.log`.

## Feature matrix

Status words: pass (seen working), partial (part works, or checked only at data level), fail,
not checked, in progress (an open intent will fill it), not supported. "Data level" means the
build tree or the ROM table was compared, but the item was not seen in the game.

### Sacred Gold

| Feature | Android emulator | macOS, upstream kit | macOS, fork kit | Linux Docker, upstream kit | Linux Docker, fork kit |
| --- | --- | --- | --- | --- | --- |
| Title and load | pass [1] | pass [7] | pass [13] | pass [17] | in progress [22] |
| Overworld walk | pass [1] | pass [7] | pass [14] | pass [17] | in progress [22] |
| Battle to its end | pass [2] | pass [8] | pass [15] | pass [17] | in progress [22] |
| Party | pass [1] | pass [7] | not checked [16] | pass [17] | in progress [22] |
| Bag | pass [1] | pass [7] | not checked [16] | pass [17] | in progress [22] |
| Pokédex | pass [1] | pass [7] | not checked [16] | pass [17] | in progress [22] |
| Save and reload | pass [1] | pass [7] | pass [13] | pass [17] | in progress [22] |
| Wide overworld view | pass [3] | partial [9] | pass [15] | pass [18] | in progress [22] |
| Wide battle view | pass [2] | not checked [9] | pass [15] | pass [18] | in progress [22] |
| Bottom screen and touch | pass [3] | pass [10] | pass [13] | pass [18] | in progress [22] |
| Audio and music | pass [4] | pass [7] | pass [14] | pass [19] | in progress [22] |
| Keyboard | pass [3] | not checked [11] | pass [14] | pass [20] | in progress [22] |
| Controller | pass [3] | not checked [11] | pass [14] | pass [20] | in progress [22] |
| Fast forward | pass, 2.17x to 2.41x [5] | partial [12] | pass, 2.11x to 2.49x [14] | pass, 1.9x [21] | in progress [22] |
| Hack data: marts | pass [6] | pass [8] | not checked [16] | partial [19] | in progress [22] |
| Hack data: wild encounters | pass [2] | pass [8] | pass [15] | pass [19] | in progress [22] |
| Hack data: trainers | pass [6] | pass [8] | not checked [16] | partial [19] | in progress [22] |

1. #585: through the app's native path on emulator-5560: title, New Game, Continue, walk, party, bag, Pokédex
   ("pokedex-cover" scene), in-game save, and the save read back after an app restart (save md5 changed).
2. #608: wild Kricketot Lv5 on Route 30 in the wide battle view to its end; Kricketot is in the ROM's Route 30
   table. #684 and #723: trainer battle against Aroma Lady Julia to its end, with the opponent's box for each of
   her four Pokemon after the HP box fix (#709).
3. #620: wide overworld ("top (wide)" in the Battle Factory lobby, Cherrygrove, Route 30); touch on the intro
   panel, the wide start menu panel and FIGHT; keyboard; a virtual Xbox 360 pad through uinput (stick and hat).
4. #634: title and field music play (16 channels, peaks 6465 to 15130) after the 64-bit sound heap fix. Before
   it, music was silent and only effects played (#621, in clean SoulSilver too).
5. #639: 130 to 145 game vblanks a second in the intro movie against 57.2 normal. In heavy scenes at host load 16
   to 25 the emulator runs 16 to 25 vblanks a second and fast forward gives no speed-up (#622). The toggle mode
   works.
6. #684: Route 30 trainer 47 is Aroma Lady Julia with Budew Lv6, Sentret, Seedot and Cherubi, as in the ROM
   (clean: Youngster Mikey). The Blackthorn upper clerk sells Shiny, Dusk and Dawn Stone (Sacred Gold list 12).
   #624: the .so holds the hack's mart lists and not the clean ones.
7. #640: hidden window, `FULLDEX_KEYS` and touch: title, Continue, walk, Pokédex ("NATIONAL POKeDEX 493"),
   party, bag, save, reload after a restart. Audio through SDL's disk driver is not silent after the sound heap
   fix (RMS 862 to 2234).
8. #664: wild Taillow Lv4 on Route 30 by FIGHT and Dark Pulse to "The wild Taillow fainted!"; Taillow, Caterpie
   and Weedle are in the ROM's Route 30 morning slots and not in clean SoulSilver's. #689: Route 45 Ace Trainer
   Ryan sends Swellow Lv47 and Electivire Lv47, as ROM trainer 108; battle won. #676: Blackthorn's second
   clerk sells Shiny, Dusk and Dawn Stone at 2100.
9. #640: with `Wide=1` in the default 512x768 window, only the top screen shows, as a real 16:9 picture.
   The wide window (`WindowWidth=1024`, `WindowHeight=576`) and the wide battle are still to be checked by
   intent #643 on this build.
10. #640 and #663: touch works (Save, Pokédex, party, bag, battle SHIFT). The bottom-screen defects in the
    field, battle and Factory came from sound-register writes over the sub engine's registers (#663). #699: the
    Battle Factory room's top-screen garbage came from libgx's BG2 character base. Both fixes are in intent
    #643's build, not yet in this checkout's `hgss_build_mac_hack.py`; notes 8 and 10 come from that build.
11. #640: only the `FULLDEX_KEYS` path was used on this build. Keyboard and controller were checked on the fork's
    kit (#722).
12. #640: with `CapFrameRate=false` the game runs 168.6 fps on average (128 to 263); the fast forward keys
    (Space, Tab) were not pressed on this build.
13. #721: title and Continue; X opens the wide start menu panel; touch Save and YES save (md5 changed); after a
    restart the game continues at the saved place (mean pixel difference 0.11).
14. #722: SDL keyboard injection moves the player; Space held gives 2.11x (119.8 fps against 58.2); the
    virtual SDL controller moves the player with the d-pad and stick, its right trigger gives 2.49x; disk audio
    RMS 991.9.
15. #720: wide overworld fills the 1280x720 window; a Route 30 wild battle runs to its end in the wide view with
    the merged command and move panels. The wild Pokemon met (Surskit, Taillow, Weedle, Lotad, Caterpie) fit the
    ROM's Route 30 table from #664 (compared by species only).
16. Not checked on this build. It applies the same mart port (`hgss_hack.apply`) as the other builds (#719);
    trainers and the menus were checked on upstream's kit (#689, #640).
17. #691 and the independent check #727: in Docker under box64 (fdx-sgl), boot, walk Route 32 to Union Cave, a
    wild battle in 9 turns, party, bag, Pokédex (closed with keyboard B), save (1319 bytes changed), reload in a
    new container at the saved spot, no crash in 3 sessions.
18. #691: `Wide=1` (456x256 window) fills the 16:9 view; the battle scene draws 16:9 and the battle menu shows
    the bottom screen at 4:3; with `Wide=0` both screens show and mouse taps drive FIGHT, moves, RUN and the save
    prompt.
19. #674: sound through SDL's disk driver; the sound heap fix brings back the opening and title music. #656 and
    #727: Union Cave wild Pokemon (Sandshrew Lv12, Geodude Lv13, Whismur Lv13) are slots of the ROM's table and
    not of clean SoulSilver's. Marts (`_020FBA68` = 355, 413, 378 in the tree) and the rival's party (Murkrow
    Lv19, Haunter Lv18, Kadabra Lv19, Bayleef Lv21 in the ROM) are checked at data level only.
20. #673: the keyboard and a uinput Xbox 360 pad drive the game (A through the title, d-pad walk, B closes the
    party screen), but only in sessions without `FULLDEX_KEYS`.
21. #691: Space held gives 91 game frames a second against 48 (1.9x) with spare CPU; under another worker's
    load, 39 against 35 (1.1x). The Tab toggle measured 1.2x and 0.7x, which does not settle it.
22. The fork's kit on Linux in Docker is intent #728.

### Renegade Platinum

| Feature | Android emulator | macOS, upstream kit | macOS, fork kit | Linux Docker, upstream kit | Linux Docker, fork kit |
| --- | --- | --- | --- | --- | --- |
| Title and load | pass [1] | pass [7] | in progress [15] | pass [16] | not checked [22] |
| Overworld walk | pass [1] | pass [7] | in progress [15] | pass [16] | not checked [22] |
| Battle to its end | pass [2] | pass [7] | in progress [15] | pass [16] | not checked [22] |
| Party | pass [2] | pass [7] | in progress [15] | pass [16] | not checked [22] |
| Bag | pass [1] | pass [7] | in progress [15] | pass [16] | not checked [22] |
| Pokédex | pass [2] | pass [7] | in progress [15] | pass [16] | not checked [22] |
| Save and reload | pass [1] | pass [7] | in progress [15] | pass [16] | not checked [22] |
| Wide overworld view | pass [3] | pass [8] | in progress [15] | pass [17] | not checked [22] |
| Wide battle view | pass [3] | pass [8] | in progress [15] | pass [17] | not checked [22] |
| Bottom screen and touch | pass [4] | pass [9] | in progress [15] | pass [17] | not checked [22] |
| Audio and music | pass [4] | pass [9] | in progress [15] | pass [18] | not checked [22] |
| Keyboard | pass [5] | pass [10] | in progress [15] | pass [18] | not checked [22] |
| Controller | pass [5] | pass [10] | in progress [15] | pass [18] | not checked [22] |
| Fast forward | partial [6] | pass, 6x to 9x [11] | in progress [15] | partial [19] | not checked [22] |
| Hack data: marts | partial [12] | partial [12] | in progress [15] | partial [12] | not checked [22] |
| Hack data: wild encounters | pass [2] | pass [13] | in progress [15] | pass [20] | not checked [22] |
| Hack data: trainers | pass [2] | not checked [14] | in progress [15] | not checked [21] | not checked [22] |
| Hack data: type chart | partial [14] | partial [14] | in progress [15] | partial [21] | not checked [22] |
| Hack data: ported tables | partial [14] | partial [14] | in progress [15] | partial [14] | not checked [22] |

1. #610: through the app's native path on emulator-5564: title, New Game (touch on the Poke Ball, touch name
   entry), walk, start menu, Bag, in-game save, Continue after a force-stop. #659: Continue of the Mac save.
2. #659 and #662: a Route 201 wild Nidoran M Lv4 (in the ROM's Route 201 table) fought to its end in the wide
   battle; party in the picker's scenes. #683: Pokédex opens as the National Pokédex (seen 004, obtained 001),
   then party, bag and save. #732: RP's added trainer Dawn on Route 202 sends one Piplup Lv9, as ROM trainer
   928, which the clean game does not have; the battle ran 6 turns and was won.
3. #659: the fork's wide view for Platinum (function watch `plat_watch.py`, Platinum scene picker): wide
   overworld, wide battle through BattleWide and GrabEngine. Before it, these cells failed (#614).
4. #614: touch on the Poke Ball, the name entry keyboard and the bag wheel; AAudio opens and is not silent.
5. #630: keyboard X opens the field menu 4 of 4 times. Start does not open it, which is Platinum's own design.
   #661: a uinput game controller's X opens and B closes the field menu (buttons only; stick and d-pad hat not
   checked).
6. #617's report: fast forward skips pictures (18 a second) but the game ran at 0.66x to 0.81x, because the
   emulator ran 7 to 20 frames a second. It was not measured again after the `fdview` folder fix (#735).
7. #646 and the independent check #695: hidden window, title, new game, walk, the rival and a wild battle won,
   party, bag, save, reload in a new process, no crash. #665 and #706: the National Pokédex opens (seen 004).
   #713: the game ends with exit 0 on `fdquit.txt`, SIGTERM and SIGINT, and the save survives.
8. #645, #658 and #705: with `Wide=1` and a 1024x576 window, the overworld and the battle scene fill the window;
   command and move menus switch to the 4:3 bottom screen. In the default 512x768 window `Wide=1` gives a 16:9
   band (512x288).
9. #667: with `Wide=0` the bottom screen draws below the top one and touches answer YES/NO, the Poke Ball choice
   and RUN. #647 and #697: disk audio is not silent (96 to 98% of samples nonzero).
10. #654: SDL key events drive the whole play-through; an SDL virtual controller's START, A and X work.
11. #655: 600 frames in 10.2 s normally, 1.64 s with Space held (about 6x), 1.11 s with Tab on (about 9x), at
    host load about 20. Check #697, with another game running: about 2.7x. #734 at load 15 to 30: 8x indoors
    (488 to 515 fps), 2.4x to 7.8x outdoors.
12. Sandgem's Poke Mart in game: Poke Ball 50, Potion 300, Antidote 100, Parlyz Heal 200, the ROM's prices
    (clean Poke Ball price: 200), on Android (#687), macOS (#563's report, saves 04) and Linux (#678). RP leaves
    this common list unchanged. The lists RP changes, Veilstone Dept. Store 3F, are checked at data level only:
    the tree's `mart_items.h` equals the ROM (#613, #649, #657).
13. #696 and #660: wild Azurill Lv5, Psyduck Lv5 and Bidoof Lv4 at Lake Verity are slots of the ROM's
    `encounters_lake_verity_low_water` (all 12 slots differ from clean).
14. Type chart: `fdhack.txt` reports RP's 326-row chart with Fairy as type 9 (#657, #614). Ported tables: the
    build applies `tools/native/hacks/plat` (TM57, TM62, TM83, TM85, TM88, Veilstone 3F, Game Corner prizes,
    86 icon palettes, the TypeMatchup row limit; 94 files on macOS #666, Android #613, Linux #618 and #690). Both
    checked in the tree and in `fdhack.txt`, not in game. Trainers on macOS: the rival (Chimchar Lv5) is the same
    as clean (#696); RP's Dawn battle was started on the Mac but her party was not compared there (intent #669).
15. Renegade Platinum in the fork's kit on macOS is intent #729.
16. #694 (independent check of #609, #612, #635, #677): in Docker under box64, title, Continue of the Mac save,
    walk, a wild Surskit Lv5 battle won, party, bag, save, a new container's Continue at the saved spot. #677 and
    #701: the National Pokédex opens (seen 004, obtained 001).
17. #644 and #701: `Wide=1` with a 1024x576 window: the overworld and battle fill the window. #609 and #733:
    touch in the 512x768 window and in the wide window (FIGHT, Tackle, CANCEL, RUN).
18. #650: disk audio, 98% of samples nonzero. #651: xdotool keyboard drives the checklist; a uinput Xbox 360 pad
    moves the player. #701 reproduces the pad.
19. #652: indoors with one other container running, Space and Tab raise the game from 60 to 110 fps (1.8x).
    The independent check disagreed: outdoors at load 4.5 to 9 the game runs below the cap (44 to 54 fps) and
    fast forward adds at most about 1.2x (#703); at load 15 to 30 there is no speed-up at all (#734). The
    checked value: 1.8x only on a quiet host indoors.
20. #649 and #702: wild Wingull Lv5 and Surskit Lv5 at Lake Verity are in the ROM's table and not in the clean
    JSON.
21. #649: the rival's Chimchar Lv5 matches ROM trainer 851, but that party is unchanged from clean; no changed
    trainer was fought on Linux. Type chart as in note 14; Water Gun on Turtwig was "not very effective".
22. No intent builds Renegade Platinum in the fork's kit for Linux yet.

## Blaze Black 2 Redux: not supported

Blaze Black 2 Redux 1.4.1 is not supported on the native path on Android, macOS or Linux. This is the user's
decision of 2026-12-10 (hint #596), after these findings:

- No native Black 2 path exists in this repository or in any upstream FullDex Native Builder (Linux 1.9, Mac
  1.9.1, Switch and Windows 1.9). All native Gen 5 support is upstream's eidos on the aletheia decompilation,
  which plays only Black and White (#577).
- eidos rejects the ROM before any build step: `native_build.py` exits 1 with "this ROM is IREO; the native game
  is Pokemon Black (IRB*) or White (IRA*)", on Linux and on macOS, and `eidos_extract` exits 1 (#570, #577).
- The public bases are the pokebw2 decompilation (100% matched) and Frigate, a native Black 2 and White 2 port
  on it (GPL-3.0). Frigate has no Android target, refuses hack ROMs and plays only the early story (#578).
- The hack changes code as well as data: 33 of 318 NitroFS files differ, and overlays 167 (battle engine) and
  284 (evolution) are grown and moved (#579). A port would need a clean Black 2 US dump to diff against (#580).

## Known limits and faults

- Android emulator speed. On the emulator the 3D overworld ran at 4 to 7 game vblanks a second, 95% of the
  game thread in the emulator's GL pipe (#611). Removing `/sdcard/roms/fdview` raised it to 52 to 57 in light
  scenes and 12 to 37 in battle at host load 22 (#735). Fast forward cannot help when a frame costs more than
  16.7 ms (#622, #639).
- First X after a scene change. The first X press after a battle or after Continue is dropped (2 of 2 on
  macOS, 4 times on Linux with keyboard and pad). The game reads it on a later frame; a press of 12 frames or a
  second press works (#695, #701, #721). This is game behavior, not an input fault.
- `FULLDEX_KEYS` turns off real input. While it is set, even empty, libsim ignores the keyboard's and the
  controller's buttons; touch still works (#673).
- Veilstone 3F mart. RP's changed mart lists are checked at data level only; no build visited the store in
  game (#649, #657).
- No quit in Sacred Gold's desktop builds on upstream's kit. The macOS and Linux programs ignore
  `fdquit.txt`, SIGTERM and SIGINT, so test runs end with a kill; the save is written only when the player
  saves (#714, `tools/linux/native/hgss/README.md`). Renegade Platinum's macOS build is fixed (#713).
- Opponent HP box after a switch-in (HeartGold port). The port's `MIi_CpuClearFast` cleared one word too
  few, so after the opponent's next Pokemon came in its box was missing. The fix, `FULLDEX_SGH_CLEAR_FAST`, is in
  `hgss_build_android.py` only (#709, #723). The macOS upstream-kit build takes it in intent #643; the Linux
  build and the fork's desktop kit do not have it yet.
- Android kit register layout. The Android kit places libsim's DS registers in declaration order, not at
  their DS offsets: 4 register blocks are overrun in Sacred Gold's link (#731). The desktop kits place them as on
  the DS (#725). Intent #730 checks the Android kit.
- Sacred Gold Linux build from an empty folder. Fails on a bind-mounted work folder (#716); see the build
  section and intent #718.
- Downloads in a sandbox. A proxy that cuts replies short made the Mac builder download fail; both Mac
  scripts now resume with HTTP Range requests and retry (#641, #682, #712).
- Faults fixed on the way, upstream kit on macOS: palette clear over the heap (#591, #606), G3X table
  hang and sound writes over WM memory (#631); in the fork's kit, the battle panel wiped by sound-register writes
  (#698). Sacred Gold's bottom-screen corruption (#663) and Battle Factory room tiles (#699) on upstream's kit
  are fixed in intent #643's work, which has not landed yet.

## What each hack changes in code and how it is ported

### Sacred Gold

`tools/native/hacks/hgss/hgss_hack.py` is shared by the Android, macOS and Linux builds (`--hack`). Sacred Gold
1.05 (and Storm Silver 1.05) change in code only the Poke Mart lists (ARM9 0x020FBA54 to 0x020FBC82) and
anti-piracy patches, which the native game does not need. No overlay differs. `hgss_hack.apply` writes the
ROM's 39 mart lists and the 19-item badge shelf into `src/scrcmd_mart.c` at build time. `code_check` hashes the
code outside those places and stops a hack with other code changes (Sacred Gold's hash: e5d780a51b3e5ee1).
Trainers, wild encounters, items and text are ROM files that the game reads at run time (#640, #656).

```sh
python3 tools/native/hacks/hgss/hgss_hack.py check ROM
python3 tools/native/hacks/hgss/hgss_hack.py marts ROM
python3 tools/native/hacks/hgss/hgss_hack.py encounters ROM N
python3 tools/native/hacks/hgss/hgss_hack.py trainer ROM N
```

The builds also carry fixes that are not about the hack: the 64-bit sound heap (`SND_HEAP_SIZE + 0x80000`,
#634, #674) and, on Android, the `MIi_CpuClearFast` fix (#709).

### Renegade Platinum

Renegade Platinum 1.3.0 changes 5 of 123 code areas of clean Platinum US rev1: the ARM9 and overlays 11, 16, 21
and 73 (#576). A byte diff against a byte-matching clean build (pret/pokeplatinum 79f40c44) finds 107 ranges,
each handled (#625):

- Upstream's `plat-fulldex.patch` reads at run time the map headers, shiny odds, obedience badges, the 18-type
  chart of 326 rows (Fairy as type 9), the Pokédex type animation, the move palettes and the intro species, and
  writes them to `fdhack.txt`.
- `tools/native/hacks/plat` ports at build time what upstream does not read (#592, #629): the TM moves (TM57,
  TM62, TM83, TM85, TM88), the Veilstone 3F mart lists, 16 of 19 Game Corner prizes, 86 icon palettes, and the
  `BattleSystem_TypeMatchup` row limit (112), so Conversion 2 reads the chart as the hack does.

The package reads every value from the ROM, keeps the clean file as `<file>.fdclean`, and is idempotent; see
[`tools/native/hacks/plat/README.md`](../tools/native/hacks/plat/README.md) for its interface, the table of
every range and the tests (`check_apply.py`, `test_code_edits.py`). The Android, macOS and Linux builds call it
with `--hack`.
