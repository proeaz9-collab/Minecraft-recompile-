"""Emit an original, freestanding PPC64 big-endian ELF with RX and RW segments."""
import struct
import sys
from pathlib import Path

def fixture(words=None, data=bytes(4), descriptor=False):
    # sum [1..6] = 21, store to guest data, read, double, return 42.
    if words is None:
        words = [0x38600000, 0x38800006, 0x7c632214, 0x3884ffff,
                 0x2c040000, 0x4082fff4, 0x3ca00002, 0x90650000,
                 0x80c50000, 0x7c633214, 0x4e800020]
    code = b''.join(struct.pack('>I', i) for i in words)
    if len(code) > 0x1000:
        raise ValueError('fixture code too large')
    data_offset=max(0x200,(0x100+len(code)+0xff)&~0xff)
    entry = 0x20000 if descriptor else 0x10000
    if descriptor:
        data = struct.pack('>QQQ', 0x10000, 0x20000, 0) + data
    ident = b'\x7fELF' + bytes((2,2,1,0)) + bytes(8)
    hdr=ident+struct.pack('>HHIQQQIHHHHHH',2,21,1,entry,64,0,0,64,56,2,0,0,0)
    rx=struct.pack('>IIQQQQQQ',1,5,0x100,0x10000,0,len(code),len(code),0x100)
    rw=struct.pack('>IIQQQQQQ',1,6,data_offset,0x20000,0,len(data),max(64,len(data)),0x100)
    return ((hdr+rx+rw).ljust(0x100,b'\0')+code).ljust(data_offset,b'\0')+data

if __name__=='__main__':
    Path(sys.argv[1]).write_bytes(fixture())
