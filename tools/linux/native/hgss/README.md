# Build and test Sacred Gold natively for Linux

This guide builds the native Linux (x86_64) program for the HeartGold hack Sacred Gold from your own ROM, then runs
the play-through checklist on it in a headless Docker container. Nothing is drawn on your screen.

## What you need

- Docker. On a Mac, a Colima profile works; the scripts read the socket from `DOCKER_HOST` or `--docker-host`.
- `FullDex-Native-Builder-1.9-linux.tar.xz` (the upstream Linux builder).
- Your Sacred Gold ROM. The default path is `~/Documents/roms/Pokemon SacredGold.nds`. The ROM is mounted
  read-only and nothing built from it goes into the repository.

## Build

```sh
tools/linux/native/hgss/build_sacred_gold_linux.sh \
    --builder ~/Downloads/FullDex-Native-Builder-1.9-linux.tar.xz \
    --work ~/.cache/fulldex/linux-native/sacredgold
```

The command builds the Docker images, extracts the builder once, and runs `hgss_build_linux_hack.py` in the
`fdx-sgl-build` image. The first build takes about 4 minutes on 8 CPUs; later builds compile only changed files.
The program is in `WORK/out/fulldex-native-heartgold/`.

The build follows upstream's steps (source, gen, compile, link) with three changes:

1. The ROM check accepts a hack by its header's game code (`hgss_hack.hack_rom`). Upstream accepts only clean dumps.
2. The hack's Poke Mart lists are written into the source (`hgss_hack.apply`). The game reads everything else
   (maps, wild encounters, trainers, text) from the ROM while it runs.
3. The sound heap is 0x80000 bytes larger (`patch_sound_heap`). The heap's block headers are 96 bytes on 64-bit
   against 32 on the DS, so without this the opening and title music do not fit and are silent.

## Run the play-through checklist

```sh
tools/linux/native/hgss/sg_play.py \
    --game ~/.cache/fulldex/linux-native/sacredgold/out/fulldex-native-heartgold \
    --save PATH/TO/SacredGold.sav --out EVIDENCE_DIR
```

The route assumes a save that stands at the door of the Route 32 Pokemon Center with a party that can win a fight
in Union Cave. The script copies the save; the original is never written. Each step prints `PASS` or `FAIL` and
writes `EVIDENCE_DIR/results.txt`, with screenshots next to it. A full run takes about 25 minutes.

Steps: boot, walk (Route 32 to Union Cave), battle (touch screen), keys (keyboard only), menus (party, bag,
Pokedex), save, reload (a new container continues at the saved spot), pad (a virtual game controller), ffwd, wide,
audio. Choose some with `--steps keys,menus`.

## Things to know when you drive the game headless

- While `FULLDEX_KEYS` is set, even to an empty value, the game ignores the keyboard's and the controller's pad
  buttons. The scripted session (boot, walk, battle) uses `FULLDEX_KEYS` and touch; the keyboard and controller
  checks run in sessions without it.
- The pad step needs `/dev/uinput`, so its container runs with `--privileged`. `vpad.c` makes an Xbox 360 pad that
  SDL maps; `sg_play.py` builds it with the build image's zig.
- The game has no quit a headless run can reach: it does not read `fdquit.txt`, and it ignores SIGINT and SIGTERM.
  The script removes the container after each session and checks that the game was still running.
- On an arm64 Docker host, use the `fdx-sgl-box64` image (box64, about 60 game frames a second). The amd64 image
  under qemu reaches 1 to 4 frames a second.
- Set `InternalResolutionScale=1` in `sim_config.ini` for software rendering. The game's default, 10, renders at
  ten times the DS's size.
