# FullDex Game Boy widescreen: Red, Blue and Yellow's people logic widened by 3 map squares each side
# (48 pixels). Applied to a pret checkout (pokered or pokeyellow); the build is diffed into an IPS patch.
import re, sys
root=sys.argv[1]; p=root+"/engine/overworld/movement.asm"; s=open(p).read()
def sub(old,new,count=1,regex=False):
    global s
    if regex: s,n=re.subn(old,new,s)
    else: n=s.count(old); s=s.replace(old,new)
    if n!=count: sys.exit(f"{p}: {count} expected, {n} found: {old!r}")
# visible from 3 squares further left and right: the sprite's square counted 3 on (no underflow at a map's edge)
sub("\tld b, [hl]      ; x#SPRITESTATEDATA2_MAPX\n", "\tld a, [hl]      ; x#SPRITESTATEDATA2_MAPX\n\tadd 3           ; (FullDex widescreen: 3 squares further left)\n\tld b, a\n")
sub("\tjr nc, .spriteInvisible ; left of screen region\n\tadd SCREEN_WIDTH / 2 - 1\n",
    "\tjr nc, .spriteInvisible ; left of screen region\n\tadd SCREEN_WIDTH / 2 - 1 + 6 ; (FullDex widescreen: and right)\n")
# beyond the 160 there is no text box to hide behind (the tile map is the 160's)
sub(r"(\.skipXVisibilityTest\n(?:;[^\n]*\n)*)(\tcall GetTileSpriteStandsOn\n)",
    r"\1\tld h, HIGH(wSpriteStateData1) ; (FullDex widescreen: beyond the 160, no text box)\n\tldh a, [hCurrentSpriteOffset]\n\tadd SPRITESTATEDATA1_XPIXELS\n\tld l, a\n\tld a, [hl]\n\tcp SCREEN_WIDTH_PX - 16 + 1\n\tjr nc, .spriteVisible\n\2", regex=True)
# people may walk in the wider view (screen X -48 to 191)
sub("\tadd e              ; add X delta\n\tcp $90 ",
    "\tadd e              ; add X delta\n\tadd 48             ; (FullDex widescreen: -48 to 191)\n\tcp $90 + 96 ")
open(p,"w").write(s); print("ok", root)
