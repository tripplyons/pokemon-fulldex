import struct
def parse(path):
    d=open(path,'rb').read()
    magic,cpu,sub,ft,ncmds,sz,fl,_=struct.unpack_from('<8I',d,0)
    assert magic==0xfeedfacf
    off=32; secs=[]; syms=[]
    for _ in range(ncmds):
        cmd,cs=struct.unpack_from('<II',d,off)
        if cmd==0x19:
            nsects=struct.unpack_from('<I',d,off+64)[0]
            for i in range(nsects):
                so=off+72+i*80
                sect=d[so:so+16].rstrip(b'\0').decode(); seg=d[so+16:so+32].rstrip(b'\0').decode()
                addr,size,foff,align,reloff,nreloc,flags=struct.unpack_from('<QQIIIII',d,so+32)
                rel=[]
                for k in range(nreloc):
                    a,b=struct.unpack_from('<iI',d,reloff+8*k)
                    ln=(b>>25)&3; rel.append((a,1<<ln))
                data=d[foff:foff+size] if (flags&0xff)!=1 else bytes(size)
                secs.append(dict(name=sect,seg=seg,addr=addr,size=size,data=data,rel=rel,flags=flags))
        elif cmd==2:
            symoff,nsyms,stroff,strsize=struct.unpack_from('<4I',d,off+8)
            for k in range(nsyms):
                sx,ty,sect,desc,val=struct.unpack_from('<IBBHQ',d,symoff+16*k)
                if ty&0xe0: continue
                if (ty&0x0e)!=0x0e: continue
                e=d.index(b'\0',stroff+sx); nm=d[stroff+sx:e].decode()
                syms.append((nm,sect,val,bool(ty&1)))
        off+=cs
    return secs,syms
def datasyms(path):
    secs,syms=parse(path)
    out=[]
    for si,s in enumerate(secs,1):
        if s['name'] not in ('__const','__data'): continue
        ss=sorted([(v,n,ext) for n,sec,v,ext in syms if sec==si and not n.startswith(('ltmp','lJTI'))])
        addrs=sorted(set([v for v,n,e in ss]))
        import bisect
        for i,(v,n,ext) in enumerate(ss):
            j=bisect.bisect_right(addrs,v)
            end=addrs[j] if j<len(addrs) else s['addr']+s['size']
            o=v-s['addr']; blob=s['data'][o:o+end-v]
            ptr=[r for r in s['rel'] if o<=r[0]<o+len(blob)]
            out.append(dict(name=n,sect=s['name'],size=len(blob),data=blob,ptrs=[r[0]-o for r in ptr],ext=ext))
    return out
