# ROM hacks: what works

FullDex plays ROM hacks of the games it supports under their own names, with their own saves.
This table lists the hack versions that have been checked. A different version of the same hack
may work too, but it has not been checked, so it is not listed.

**How to add a hack:** put the patched ROM in your ROMs folder, or the hack's patch (`.xdelta`,
`.bps` or `.ips`) beside your own clean ROM. It appears in the **Romhacks** tab.

**What the columns mean**

- **Starts:** it boots and reaches a new game (checked on Windows; 3 December 2026 unless noted).
- **Widescreen:** the wide picture. GBA hacks need a widescreen patch made for that exact
  release; without one they play in the GBA's own shape, centred.
- **Companion:** the party, bag, Pokédex and map pages read the hack's own data.

## DS hacks

| Hack | Version | Base game | Starts | Widescreen | Companion | Notes |
|---|---|---|---|---|---|---|
| Renegade Platinum | 1.3.0 | Platinum (US) | Yes | Yes | Yes | |
| Following Renegade Platinum | (Shiny512, NoSpeed) | Platinum (US, rev 0) | Yes | Yes | Not checked | |
| Sacred Gold | 1.0.5 | HeartGold (US) | Yes | Yes | Partly | Its text is in other places, so some names are missing |
| Heartfelt Gold | 1.0.9 and 1.0.15 | HeartGold (US) | Yes | Yes | Yes (HG-Engine) | 1,025 Pokémon. The Mega button is not drawn on the battle strip yet |
| Origin HeartGold | 4.0.3 (English patch rc8) | HeartGold (Japan) | Yes | Yes | Partly | Plays as a hack (normal emulation). The overworld has not been checked yet |
| Blaze Black | 3.1 (Clean and Full) | Black (US) | Yes | Yes | Not checked | |
| Volt White 2 Redux | 1.4.1 | White 2 (US) | Yes | Yes | Not checked | |
| Blaze Black 2 Redux | 1.4.1 | Black 2 (US) | Not checked | | | |
| Following White 2 | 0.9.99 | White 2 (US) | Yes | Yes | Not checked | |
| Boundless Black 2 | 1.0.8 | Black 2 (US) | Not checked here (no ROM) | Yes | Yes | Mega button, terrain and weather, DexNav (contributed by Volcano08) |
| Hobo's Following Black | | Black (US) | | | | Reported to start as plain Black |

Volt White 3.1, Blaze Black 3.1 (older builds), Blaze Black 2 Redux and Storm Silver need their
original base dumps and are not checked yet.

### Native builds of DS hacks

The table above is about the DS emulator. Sacred Gold and Renegade Platinum 1.3.0 can also be built
as native games (the decompiled game, no emulator) from the hack's ROM, with one command per
platform:

```sh
ROMS=~/Documents/roms
# Android (arm64 .so for FullDex for Android's native path)
tools/android/native/build_sacred_gold_android.sh "$ROMS/Pokemon SacredGold.nds" WORK
tools/android/native/build_renegade_platinum_android.sh "$ROMS/Pokemon Renegade Platinum (v1.3.0).nds" WORK
# macOS, upstream's prebuilt kit
python3 tools/mac/hgss/hgss_build_mac_hack.py --rom "$ROMS/Pokemon SacredGold.nds" --work WORK
python3 tools/mac/plat/build_rp_mac.py --rom "$ROMS/Pokemon Renegade Platinum (v1.3.0).nds" --work WORK
# macOS, the fork's kit (the same wide view as Android)
tools/native/desktop/build_sacred_gold_desktop.sh "$ROMS/Pokemon SacredGold.nds" WORK
# Linux x86_64, in Docker
tools/linux/native/hgss/build_sacred_gold_linux.sh --builder FullDex-Native-Builder-1.9-linux.tar.xz \
    --rom "$ROMS/Pokemon SacredGold.nds" --work WORK
tools/linux/native/plat/build_renegade_platinum_linux.sh --builder FullDex-Native-Builder-1.9-linux.tar.xz \
    --rom "$ROMS/Pokemon Renegade Platinum (v1.3.0).nds" --out OUT --clean
```

Blaze Black 2 Redux has no native build on any platform. The inputs, the run and test steps and
the feature matrix for each hack and platform are in [NATIVE-HACKS.md](NATIVE-HACKS.md).

## GBA hacks

| Hack | Version | Starts | Widescreen | Notes |
|---|---|---|---|---|
| Radical Red | 4.1 | Yes | Yes | |
| Unbound | 2.1.1.1 | Yes | Yes | |
| Emerald Legacy | 1.1.4 | Yes (November) | Yes | |
| Inclement Emerald | 1.13 | Yes (November) | Yes | No box art in the list yet |
| Monomyth | 1.0, 1.1 and 1.2 | Yes | Yes | 1.0 and 1.2 have their own patches |
| Emerald Imperium | 1.3.1 | Yes (November) | Yes | |
| Gen 3 Evolved | 1.0.22 | Yes (November) | Yes | Patch by Saiborg23 |
| Ultra Violet | 1.22 (LSA) | Yes (November) | Yes | A FireRed hack |
| Emerald Rogue | 2.2.1-EX | Yes | On the map | No widescreen patch fits its code, so the map's sides are drawn from the game's own map (as ZOOM does); battles and menus stay in the GBA's shape |
| FireRed Reignited | | Reported | No | Reported 17 November: no widescreen |

## 3DS hacks

| Hack | Starts | Notes |
|---|---|---|
| Pokémon X Legacy and Y Legacy | Windows and Linux | Their title ID is changed to X's or Y's on your PC so the 3DS program can play them |
| Eternal X, Wilting Y, Photonic Sun, Prismatic Moon | Not checked | |
| Rising Ruby, Sinking Sapphire | Reported to play, with some flicker | Not checked here. As a folder for Luma3DS: see below |
| Glowing Garnet | Not checked | As a `.3ds`: told from Omega Ruby by the title in its icon |

**Older 3DS hacks** come as a folder for Luma3DS or Azahar rather than a ROM. Put the hack's folder in your
ROMs folder as it is, with `luma/titles/<title ID>/` (or `mods/<title ID>/`) inside it, beside your own
decrypted `.3ds` of its game:

```
ROMs/
  Pokemon Omega Ruby.3ds
  Rising Ruby/
    luma/titles/000400000011C400/romfs/...
    luma/titles/000400000011C400/code.bin
```

It is listed under the folder's name with a save of its own (Windows and Linux). Its `romfs` files,
`code.bin`, `code.ips`, `code.bps` and `exheader.bin` are used as a 3DS with Luma3DS uses them, and the
game's code is built once with them. Title IDs: Omega Ruby `000400000011C400`, Alpha Sapphire
`000400000011C500`, X `0004000000055D00`, Y `0004000000055E00`, Ultra Sun `00040000001B5000`, Ultra Moon
`00040000001B5100`.

## Not listed?

Open an issue with the hack's name, its exact version, the base ROM it was made from and your
`game.log`. Saves are kept apart from the original game's, so trying a hack never touches them.
