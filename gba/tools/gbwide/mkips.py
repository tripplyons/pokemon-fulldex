# mkips.py original.gbc changed.gbc out.ips : an IPS patch of the bytes that differ.
import sys
a=open(sys.argv[1],'rb').read(); b=bytearray(open(sys.argv[2],'rb').read())
# (The header's global checksum, 0x14E-0x14F, kept as the cartridge's: nothing checks it, and emulators
# know the cartridge by its header, as mGBA does for a Game Boy game's colours.)
b[0x14E:0x150]=a[0x14E:0x150]; b=bytes(b)
assert len(a)==len(b)
out=bytearray(b"PATCH"); i=0; n=len(a); recs=0
while i<n:
    if a[i]==b[i]: i+=1; continue
    j=i
    while j<n and j-i<0xFFFF and (a[j]!=b[j] or (j+1<n and a[j+1]!=b[j+1]) or (j+2<n and a[j+2]!=b[j+2])): j+=1
    off=i
    if off==0x454F46: off-=1  # ("EOF" as an offset reads as the end)
    out+=off.to_bytes(3,'big')+(j-off).to_bytes(2,'big')+b[off:j]; recs+=1; i=j
out+=b"EOF"; open(sys.argv[3],'wb').write(out)
print(sys.argv[3], recs, "records", len(out), "bytes")
