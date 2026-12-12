# FullDex Game Boy widescreen: the people logic of Gold, Silver and Crystal widened by 3 map squares each
# side (48 pixels), so people beyond the old 160 are made, move and are drawn as they would be on a
# wider screen. Applied to a pret checkout (pokecrystal or pokegold); the built ROM is then diffed with
# the original into an IPS patch.
import re, sys
root=sys.argv[1]; W=3
def edit(path, fn_start, fn_end, subs):
    p=root+"/"+path; s=open(p).read()
    a=s.index(fn_start); b=s.index(fn_end, a+len(fn_start)) if fn_end else len(s)
    body=s[a:b]
    for old,new,count in subs:
        if isinstance(old,re.Pattern):
            body,n=old.subn(new,body)
        else:
            n=body.count(old); body=body.replace(old,new)
        if n!=count: sys.exit(f"{path} {fn_start.strip()}: {count} expected, {n} found: {old}")
    open(p,"w").write(s[:a]+body+s[b:]); print("ok",path,fn_start.strip())
xadd=lambda lbl: (re.compile(r"("+lbl+r"\n\tadd hl, bc\n\tld a, \[hl\]\n\t)add 1\n"), r"\1add 1 + %d ; (FullDex widescreen)\n"%W)
wid=("\tcp MAPOBJECT_SCREEN_WIDTH\n", "\tcp MAPOBJECT_SCREEN_WIDTH + %d ; (FullDex widescreen)\n"%(2*W))
MO="engine/overworld/map_objects.asm"; PO="engine/overworld/player_object.asm"
edit(MO,"CheckObjectStillVisible:","\nCheckObjectOnScreen:",[(xadd("OBJECT_MAP_X")[0],xadd("OBJECT_MAP_X")[1],1),(xadd("OBJECT_INIT_X")[0],xadd("OBJECT_INIT_X")[1],1),(wid[0],wid[1],2)])
edit(MO,"CheckObjectOnScreen:","\nCheckObjectCoveredByTextbox:",[("\tinc d\n\tinc e\n","\tinc d\n"+"\tinc d ; (FullDex widescreen)\n"*W+"\tinc e\n",1),
     ("\tadd MAPOBJECT_SCREEN_WIDTH - 1\n","\tadd MAPOBJECT_SCREEN_WIDTH - 1 + %d ; (FullDex widescreen)\n"%(2*W),1)])
edit(MO,"CheckObjectCoveredByTextbox:","\n.ok1",[("\tcp $f0\n\tjr nc, .ok1\n\tcp SCREEN_WIDTH_PX\n","\tcp $d4 ; (FullDex widescreen: -44 to 211)\n\tjr nc, .ok1\n\tcp $d4\n",1)])
n_po=open(root+"/"+PO).read().count("\tcp MAPOBJECT_SCREEN_WIDTH\n")
edit(PO,"",None,[(xadd("MAPOBJECT_X_COORD")[0],xadd("MAPOBJECT_X_COORD")[1],n_po),(wid[0],wid[1],n_po)])
edit(PO,"CheckObjectEnteringVisibleRange::",None,[("\tld a, [wXCoord]\n\tsub 1\n","\tld a, [wXCoord]\n\tsub 1 + %d ; (FullDex widescreen)\n"%W,1),
     ("\tld a, [wXCoord]\n\tadd 10\n","\tld a, [wXCoord]\n\tadd 10 + %d ; (FullDex widescreen)\n"%W,1)])
