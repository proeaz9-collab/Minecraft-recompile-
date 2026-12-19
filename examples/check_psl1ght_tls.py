"""Mutate only the owned readable ELF's metadata; all invalid variants reject."""
from pathlib import Path
import struct
import sys
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from ppu_aot import InputError,generate

raw=Path(sys.argv[1]).read_bytes()
assert raw[7]==102
ph=struct.unpack_from('>Q',raw,32)[0]
rows=[(ph+i*56,struct.unpack_from('>IIQQQQQQ',raw,ph+i*56))
      for i in range(struct.unpack_from('>H',raw,56)[0])]
at,(kind,flags,off,addr,phys,n,m,align)=next(row for row in rows if row[1][0]==7)
assert kind==7 and flags==4 and addr==phys and n in (0,4) and m==68 and align==64
reserved=next(p for p,h in rows if h[0]==1 and h[1]==0x00600006)
other=next(p for p,h in rows if h[0]==0x60000001)
xhdr=next(h for p,h in rows if h[0]==1 and h[1]&1)
cases=[
    ('writable TLS header',[(at+4,'I',6)]),
    ('init bigger than TLS memory',[(at+32,'Q',m+1)]),
    ('oversized TLS memory',[(at+40,'Q',65537)]),
    ('bad alignment',[(at+48,'Q',3)]),
    ('overaligned',[(at+48,'Q',131072)]),
    ('out-of-file initializer',[(at+8,'Q',len(raw)+1)]),
    ('unaligned template',[(at+16,'Q',addr+1),(at+24,'Q',phys+1)]),
    ('inconsistent physical template',[(at+24,'Q',phys+64)]),
    ('address outside 32-bit guest',[(at+16,'Q',0x100000000),(at+24,'Q',0x100000000)]),
    ('different OS ABI',[(7,'B',0)]),
    ('runtime TLS overlaps a LOAD',[(reserved+16,'Q',0xdfc00000),(reserved+24,'Q',0xdfc00000)]),
    ('dynamic executable',[(other,'I',2)]),
    ('interpreter executable',[(other,'I',3)]),
]
if n:
    cases.extend([
        ('divergent initialized template bytes',[(at+8,'Q',off-64)]),
        ('template from executable code',[(at+8,'Q',xhdr[2]),(at+16,'Q',xhdr[3]),(at+24,'Q',xhdr[4])]),
    ])
dup=bytearray(raw);dup[other:other+56]=raw[at:at+56]
def reject(why,data,fmt='opd32'):
    try:generate(data,entry_format=fmt,static_tls=True)
    except InputError:return
    raise AssertionError(f'accepted {why}')
for why,edits in cases:
    one=bytearray(raw)
    for pos,fmt,value in edits:struct.pack_into('>'+fmt,one,pos,value)
    reject(why,one)
reject('duplicate PT_TLS',dup)
reject('automatic entry profile',raw,'auto')
print(f'{len(cases)+2} unauthorized or malformed TLS/header configurations rejected offline.')
