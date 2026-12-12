# Makes gba/frontend/gb_wide_syms.h from pret's symbol files (the RAM and ROM places the wide layer reads).
import sys, os
P=os.path.expanduser("~/gen12-pret/")
games=[ # sha1 of the cartridge, name, sym file, kind
 ("d8b8a3600a465308c9953dfa04f0081c05bdcb94","Gold (US/Europe)","pokegold/pokegold.sym","gs"),
 ("49b163f7e57702bc939d642a18f591de55d92dae","Silver (US/Europe)","pokegold/pokesilver.sym","gs"),
 ("f4cd194bdee0d04ca4eac29e09b8e4e9d818c133","Crystal 1.0 (US/Europe)","pokecrystal/pokecrystal.sym","c"),
 ("f2f52230b536214ef7c9924f483392993e226cfb","Crystal 1.1 (US/Europe)","pokecrystal/pokecrystal11.sym","c"),
]
need=["wOverworldMapBlocks","wOverworldMapAnchor","wPlayerMetatileX","wPlayerMetatileY","wBGMapAnchor","wMapWidth",
      "wMapBorderBlock","wTilesetBlocksBank","wTilesetBlocksAddress","wTilesetPalettes","wMapGroup","_LoadOverworldAttrmapPals"]
out=["#pragma once","// Made by tools from pret's pokegold and pokecrystal symbol files (their builds match these cartridges):",
     "// where the Game Boy wide layer (gb_wide.h) reads each game's map. Do not edit by hand.","#include <cstdint>","",
     "namespace GbWide {","struct Gen2Place { const char* sha1; const char* name; bool crystal;",
     "    uint16_t mapBlocks, mapAnchor, metaX, metaY, bgAnchor, mapWidth, borderBlock, blocksBank, blocksAddr, tilesetPals, mapGroup;",
     "    uint8_t palsBank, groupPalsBank; uint16_t groupPals; };","inline const Gen2Place kGen2[] = {"]
for sha,name,sym,kind in games:
    d={}
    for line in open(P+sym):
        line=line.split(";")[0].strip()
        if not line or ":" not in line: continue
        ba,n=line.split(" ",1); b,a=ba.split(":"); d[n]=(int(b,16),int(a,16))
    miss=[n for n in need if n not in d]
    if kind=="gs" and "MapGroupPalettes" not in d: miss.append("MapGroupPalettes")
    if miss: sys.exit(f"{sym}: missing {miss}")
    gp=d.get("MapGroupPalettes",(0,0))
    a=lambda n: "0x%04X"%d[n][1]
    out.append(f'    {{ "{sha}", "{name}", {"true" if kind=="c" else "false"}, '+", ".join(a(n) for n in need[:-1])+
               f', 0x{d["_LoadOverworldAttrmapPals"][0]:02X}, 0x{gp[0]:02X}, 0x{gp[1]:04X} }},')
out+=["};","}",""]
open(os.path.expanduser("~/fulldex-gen12/gba/frontend/gb_wide_syms.h"),"w").write("\n".join(out))
print("\n".join(out))
