"""scan.py -- search each compiled data table of the native objects in a ROM's code areas.

    python3 scan.py TREE OBJDIR AREADIR [AREAS]

TREE: pokeplatinum tree (platinum.us/main.lsf.in maps objects to areas). OBJDIR: the native Mac build's
object folder (WORK/obj_mac of build_rp_mac.py, Mach-O). AREADIR: arm9.bin and ovNNN.bin from dump_areas.py.
AREAS: comma list, -1 = ARM9 (default: all). Writes scan.txt: SAME (found), MISS (not found), PTR (holds
pointers; check with the pointer-free runs). A MISS can be a hack change or a layout difference (bitfields,
pointers, SDK_PORT values); compare with a byte-identical overlay to tell.
"""
import sys
import macho,os,re,sys,collections
tree=sys.argv[1]; OBJ=sys.argv[2]; AD=sys.argv[3]; sys.argv=[sys.argv[0]]+sys.argv[4:]
lsf=open(tree+'/platinum.us/main.lsf.in').read().splitlines()
ovnames=[l.split()[1] for l in lsf if l.startswith('Overlay ')]
cur=None; objmap={}
for l in lsf:
    s=l.strip()
    if s.startswith('Static '): cur=-1
    elif s.startswith('Overlay '): cur=ovnames.index(s.split()[1])
    elif s.startswith('Autoload'): cur=-2
    elif s.startswith('Object ') and cur is not None:
        p=s.split()[1]; objmap[p.replace('/','_')+'.o']=cur
bins={-1:open(AD+'/arm9.bin','rb').read()}
for k in range(len(ovnames)): bins[k]=open(AD+'/ov%03d.bin'%k,'rb').read()
want=set(int(x) for x in sys.argv[1].split(',')) if len(sys.argv)>1 else None
res=collections.Counter(); out=[]
for o in sorted(os.listdir(OBJ)):
    if o not in objmap: continue
    ov=objmap[o]
    if want is not None and ov not in want: continue
    b=bins[ov]
    try: syms=macho.datasyms(OBJ+'/'+o)
    except Exception as e: print('ERR',o,e); continue
    for s in syms:
        n=s['name']
        if n.startswith(('ltmp','lJTI','l_switch')) or s['size']<4: continue
        if s['ptrs']: res['ptr']+=1; out.append(('PTR',ov,o,n,s['size'],-1)); continue
        d=s['data']; pos=b.find(d)
        if pos<0:
            # padding: trim trailing up to 7 zero bytes
            dd=d
            while pos<0 and dd.endswith(b'\0') and len(d)-len(dd)<8:
                dd=dd[:-1]; pos=b.find(dd)
        if pos>=0: res['same']+=1; out.append(('SAME',ov,o,n,s['size'],pos))
        else: res['miss']+=1; out.append(('MISS',ov,o,n,s['size'],-1))
print(res)
with open('scan.txt','w') as f:
    for r in out: f.write('%s ov%d %s %s %d %x\n'%r)
