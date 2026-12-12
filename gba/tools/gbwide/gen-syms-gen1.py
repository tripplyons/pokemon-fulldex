# Appends Red, Blue and Yellow's places to gba/frontend/gb_wide_syms.h (after gen-syms.py).
import os, sys
P=os.path.expanduser("~/gen12-pret/")
games=[("ea9bcae617fdf159b045185467ae58b2e4a48b9a","Red (US/Europe)","pokered/pokered.sym"),
       ("d7037c83e1ae5b39bde3c30787637ba1d4c48ce2","Blue (US/Europe)","pokered/pokeblue.sym"),
       ("cc7d03262ebfaf2f06772c1a480c7d9d5f4a38e1","Yellow (US/Europe)","pokeyellow/pokeyellow.sym")]
need=["wOverworldMap","wCurrentTileBlockMapViewPointer","wXBlockCoord","wYBlockCoord","wMapViewVRAMPointer","wCurMapWidth","wTilesetBank","wTilesetBlocksPtr"]
out=["namespace GbWide {","struct Gen1Place { const char* sha1; const char* name;",
     "    uint16_t overworldMap, viewPtr, xBlock, yBlock, vramPtr, mapWidth, tilesetBank, blocksPtr; };","inline const Gen1Place kGen1[] = {"]
for sha,name,sym in games:
    d={}
    for line in open(P+sym):
        line=line.split(";")[0].strip()
        if " " in line and ":" in line:
            ba,n=line.split(" ",1); d[n]=int(ba.split(":")[1],16)
    miss=[n for n in need if n not in d]
    if miss: sys.exit(f"{sym}: missing {miss}")
    out.append(f'    {{ "{sha}", "{name}", '+", ".join("0x%04X"%d[n] for n in need)+" },")
out+=["};","}",""]
p=os.path.expanduser("~/fulldex-gen12/gba/frontend/gb_wide_syms.h"); s=open(p).read()
if "kGen1" not in s: open(p,"a").write("\n"+"\n".join(out)); print("\n".join(out))
