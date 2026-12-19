"""Original SPU threads for public group start/join lifecycle checks."""
from pathlib import Path
import struct,sys

def rr(op,t,a,b=0):
    return op<<21|b<<14|a<<7|t

def il(t,value):
    return 0x204<<21|(value&65535)<<7|t

def build(words):
    text=struct.pack('>'+'I'*len(words),*words)
    ident=b'\x7fELF'+bytes((1,2,1))+bytes(9)
    header=ident+struct.pack('>HHIIIIIHHHHHH',2,23,1,0x200,52,0,0,52,32,1,0,0,0)
    seg=struct.pack('>8I',1,0x100,0x200,0x200,len(text),max(64,(len(text)+15)&~15),5,16)
    return (header+seg).ljust(0x100,b'\0')+text

if __name__=='__main__':
    out=Path(sys.argv[1])
    # Sum all four preferred words, then read the zero-filled 16B at 0x220.
    out.joinpath('normal.elf').write_bytes(build([rr(0xc0,9,3,4),rr(0xc0,9,9,5),rr(0xc0,9,9,6),
        il(10,0x220),rr(0x1a0,11,10),rr(0xc0,9,9,11),rr(0x10d,9,28),0x102]))
    out.joinpath('fault.elf').write_bytes(build([0xffffffff]))
    out.joinpath('budget.elf').write_bytes(build([0x190<<21]))
    out.joinpath('empty.elf').write_bytes(build([0x102]))
