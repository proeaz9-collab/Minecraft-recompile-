"""Verify the real postlinked layout and negative cases, without modifying its file."""
from pathlib import Path
import sys,struct
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from ppu_aot import generate,InputError
raw=Path(sys.argv[1]).read_bytes()
assert raw[7]==102
ph=struct.unpack_from('>Q',raw,32)[0]
count=struct.unpack_from('>H',raw,56)[0]
rows=[(ph+i*56,struct.unpack_from('>IIQQQQQQ',raw,ph+i*56)) for i in range(count)]
def header(kind,flags):
    return next(a for a,b in rows if b[0]==kind and b[1]==flags)
ro=header(1,0x00400004);rw=header(1,0x00600006);gpu=header(1,0x06600006);tls=header(7,4)
shoff=struct.unpack_from('>Q',raw,40)[0];ss,n,si=struct.unpack_from('>HHH',raw,58)
sections=[struct.unpack_from('>IIQQQQIIQQ',raw,shoff+i*ss) for i in range(n)]
s=sections[si];names=raw[s[4]:s[4]+s[5]]
record=next(s for s in sections if names[s[0]:].split(b'\0',1)[0]==b'.lib.stub')
assert record[5]==44 and struct.unpack_from('>H',raw,record[4]+6)[0]==3
for offset,fmt,value in [(7,'>B',0),(ro+4,'>I',0x00400007),(rw+4,'>I',0x04600006),
                         (gpu+40,'>Q',8),(tls+40,'>Q',8),(tls+32,'>Q',8)]:
    b=bytearray(raw);struct.pack_into(fmt,b,offset,value)
    try:generate(b,entry_format='opd32',import_sysfs=True)
    except InputError:continue
    raise AssertionError(f'unsupported header at {offset} was accepted')
print('Actual PSL1GHT CRT, linker layout and three upstream function stubs verified; nonempty TLS/RSX, unknown flags and W+X rejected.')
