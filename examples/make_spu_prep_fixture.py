"""Original standalone SPU ELF with a code segment and its zero-filled tail."""
import struct
import sys
from pathlib import Path

text=struct.pack('>III',0x40801503,0x21a00e03,0x00000102) # il 3,42; wrch 28,3; stop 0x102
ident=b'\x7fELF'+bytes((1,2,1))+bytes(9)
header=ident+struct.pack('>HHIIIIIHHHHHH',2,23,1,0x200,52,0,0,52,32,1,0,0,0)
segment=struct.pack('>8I',1,0x100,0x200,0x200,len(text),32,5,16)
Path(sys.argv[1]).write_bytes((header+segment).ljust(0x100,b'\0')+text)
