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
| Rising Ruby, Sinking Sapphire | Reported to play, with some flicker | Not checked here |

## Not listed?

Open an issue with the hack's name, its exact version, the base ROM it was made from and your
`game.log`. Saves are kept apart from the original game's, so trying a hack never touches them.
