# Platinum hacks in the native build

This package ports the code-side changes of a Platinum ROM hack (Renegade Platinum 1.3.0 in particular) into
the pokeplatinum tree that the native Platinum build compiles. It is a reference for the build scripts that
call it and for anyone checking what the native game takes from the hack.

## Interface

```python
import importlib.util, sys
d = "<repo>/tools/native/hacks/plat"
spec = importlib.util.spec_from_file_location("fd_hack_plat", d + "/__init__.py", submodule_search_locations=[d])
plat = importlib.util.module_from_spec(spec); sys.modules[spec.name] = plat; spec.loader.exec_module(plat)
r = plat.apply(tree, rom_path, log=print)   # {"hack": name or None, "changed": [paths], "report": [lines]}
```

- Call it after `plat-fulldex.patch` is applied and before `plat_gen.py` and the compile. The files it
  changes are JSON and C sources, so the generated headers (`build_nx/`) and every object must be made again
  afterward. An object cache keyed only on modification times does not see the change. Delete it.
- Stdlib only. Works on macOS, Linux and in the Android build's host Python.
- Idempotent. Each changed file is first kept as `<file>.fdclean`, and clean values are always read from that
  copy. A second run gives the same tree. A run with the clean ROM, another game or a file that is not a ROM
  puts every changed file back.
- No game data is stored in this package. The values come from the ROM at build time and go only into the
  build tree.

Tests:

- `python3 tools/native/hacks/plat/check_apply.py --tree <tree> --rom <rom>` copies the parts of the tree
  that `apply()` touches (with any `.fdclean` copies an earlier run left, which it puts back first), runs it
  twice, then runs it on a file that is not a ROM. It exits 0 when the second run changes nothing and the
  third run restores the clean files.
- `python3 tools/native/hacks/plat/test_code_edits.py [--ov16 <dumped ov16>]` checks `code_edits.py` on
  synthetic Thumb code: the pattern finder, its refusals, the source edit, idempotence and restore.

## What Renegade Platinum 1.3.0 changes in code

The tree's `platinum.us/sbins_*.sha1` lists give the SHA-1 of each clean binary. Against them, RP 1.3.0
changes 5 of 123 code areas: the ARM9 and overlays 11, 16, 21 and 73. The other 117 overlays are
byte-identical. RP stores every area uncompressed at the clean load addresses. Scripts, NARCs and the other
overlays need no port: the native program reads the ROM's files at run time, and that code is the clean
code.

Each compiled data table of these five areas was searched in the hack: 1217 symbols, of which 423 hold
pointers and were checked by their pointer-free runs. The tables that differ:

| Area | Region | Handled by |
| --- | --- | --- |
| ARM9 | `sMapHeaders` (0x020E601C) | upstream patch, at run time (`FD_MapHeadersFromRom`) |
| ARM9 | shiny threshold (0x02075E50) | upstream patch, at run time (`g_fdShinyOdds`) |
| ARM9 | `sTMHMMoves` (0x020F0BFC): TM57, TM62, TM83, TM85, TM88 | this package, `port_tm_moves` -> `res/items/data/tm*.json` |
| ARM9 | `PokeMartSpecialties` lists (table 0x02100B1C): Veilstone 3F up and down | this package, `port_marts` -> `include/data/mart_items.h` |
| ARM9 | `sGameCornerPrizeData` (0x020EC018): 16 of 19 prizes | this package, `port_game_corner` -> `src/scrcmd_game_corner_prize.c` |
| ARM9 | `sPokemonIconPaletteIndex` (0x020F0780): 86 icons | this package, `port_icon_palettes` -> `res/pokemon/*/data.json` |
| ov11 | `sMovePaletteMystery` (Fairy replaces the unused ??? type) | upstream patch, at run time (`FD_MovePalettesFromRom`) |
| ov16 | obedience badges (0x0224E1D0) | upstream patch, at run time (`g_fdObeyBadges`) |
| ov16 | 8 literal pointers to a new 18-type chart at 0x021E9F80 (end of ov21) | upstream patch, at run time (`FD_TypeChartFromRom`) |
| ov21 | `PokedexGraphics_GetAnimIDfromType` (0x021DF180) | upstream patch, at run time (`FD_DexTypeAnimFromRom`) |
| ov16 | `BattleSystem_TypeMatchup` keeps `cmp r1,#112` while the chart has 326 rows | this package, `code_edits.port_typematchup_limit` -> `src/battle/battle_lib.c` |
| ov73 | intro Pokemon (0x021D1CD4 sprite, 0x021D2308 cry) | upstream patch, at run time (`g_fdIntroSpecies`) |

### Byte diff against a matching clean build

`analysis/codediff.py ROM BUILD [--asm]` diffs the ROM's ARM9 and overlays against the `.sbin` files of a
byte-matching clean build and names each range from `main.nef.xMAP`. The clean build used: pret/pokeplatinum
at 79f40c44 (`make configure`, then `ninja -C build main.nef` in an amd64 Linux container with metroskrew;
every line of `platinum.us/sbins_shared.sha1` and `sbins_rev1.sha1` passes). The FullDex fork's tree does not
build matching (its ARM9 is 564 bytes shorter), so it cannot be the reference.

Every range of RP 1.3.0 and its kind:

| Area | Range | Symbol | Kind | Handled by |
| --- | --- | --- | --- | --- |
| ARM9 | 02075e50, 1 byte | `Pokemon_IsPersonalityShiny` | `cmp r0,#8` becomes `#0x80` | upstream `g_fdShinyOdds` |
| ARM9 | 66 ranges in 020e6ba0-020e9469 | `sMapHeaders` | data | upstream `FD_MapHeadersFromRom` |
| ARM9 | 020eba19, 020eba66 | `VeilstoneDeptStoreStock_3F_DOWN`, `_UP` | data | `port_marts` |
| ARM9 | 020ec018-020ec064 | `sGameCornerPrizeData` | data | `port_game_corner` |
| ARM9 | 20 ranges in 020f079d-020f096e | `sPokemonIconPaletteIndex` | data | `port_icon_palettes` |
| ARM9 | 020f0c6c-020f0cac, 3 ranges | `sTMHMMoves` | data | `port_tm_moves` |
| ARM9 | 021023f8, 12 bytes | the build's nitrocode footer | not in the ROM's ARM9 image | none needed |
| ov11 | 0221fa90, 16 bytes | `sMovePaletteMystery` | data | upstream `FD_MovePalettesFromRom` |
| ov16 | 0224e1d0, 1 byte | `BattleControllerPlayer_CheckObedience` | `cmp #8` becomes `#0` | upstream `g_fdObeyBadges` |
| ov16 | 8 literal words in 6 functions | `BasicTypeMulApplies`, `BattleSystem_ApplyTypeChart`, `BattleSystem_CalcEffectiveness`, `NoImmunityOverrides`, `BattleSystem_TypeMatchup`, `BattleSystem_TypeMatchupMultiplier` | pointer: chart 0x0226ECD4 becomes 0x021E9F80 | upstream `FD_TypeChartFromRom` |
| ov21 | 021df188, 109 bytes | `PokedexGraphics_GetAnimIDfromType` | rewritten jump table, type 9 (Fairy) -> anim 18 | upstream `FD_DexTypeAnimFromRom` |
| ov21 | 021e9f80-021ea360, 992 bytes appended | (after the overlay's end) | 18-type chart, 326 rows | upstream `FD_TypeChartFromRom` |
| ov73 | 021d1cd4, 021d2308 | `RowanIntro_LoadBunearySprite`, `RowanIntro_AnimateBuneary` | literal 427 becomes 133 | upstream `g_fdIntroSpecies` |

No other byte of these five areas differs, and the other 117 overlays are byte-identical. The one code
behavior the upstream patch did not reproduce: `BattleSystem_TypeMatchup` (`cmp r1,#112`, `% 112`) was left
unchanged by the hack, so Conversion 2, its only caller, reads only the first 112 rows of the new chart
(attacking types Normal to Rock and part of Bug). The upstream patch used all 326 rows. `code_edits.py`
reads the limit from the ROM's ov16 at build time and caps the row count with it.

`port_marts` also reads the common mart list, the decorations and the seal lists. In RP 1.3.0 those are
unchanged.

The addresses are where the tables are in this hack. The porters do not depend on them. Each porter finds
its table by matching the clean values that it reads from the tree's own sources, then checks the shape of
the result: move and item numbers in range, palettes 0 to 5, prices in range.

## What is not ported

- No instruction edit is left unported: see the byte diff above. The upstream patch reads the intro species
  only from the sprite's literal and uses it for the cry too. In RP 1.3.0 both literals are 133.
- Tables that are compiled into overlays 5 and 113 (egg moves, move tutors and their per-species
  compatibility, footprints). RP leaves these overlays unchanged, so they need no port.
- Some symbols do not match only because the native compiler lays them out differently: bitfields,
  pointers, port-only `#ifdef SDK_PORT` values and structs filled at run time. These are
  `sTouchHitboxes`, the list-menu templates, the `Unk_020F3xxx` tables, `sMapLoadMode`, `sHeapInitParams`
  and the `screen_fade` statics. Each of these has the same kind of mismatch in overlays that are
  byte-identical to clean, so they are not hack changes.
