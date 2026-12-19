"""Emit original PPC64 bit and field operations; only QEMU supplies reference data."""
from pathlib import Path
import sys

out=['.abiversion 2','.text','.globl rotate_suite','rotate_suite:',
     'lis 9,results@ha','addi 9,9,results@l']
n=0

def seed(cr):
    out.extend((f'lis 7,0x{cr>>16:04x}',f'ori 7,7,0x{cr&65535:04x}',
                'mtcrf 255,7','lis 7,0x2000','mtxer 7'))

def take(bit):
    global n
    off=24*n
    out.extend(('mfcr 7',f'std 7,{off}(9)','li 7,0',
                f'bf {bit},1f','li 7,1','1:',f'std 7,{off+8}(9)',
                'mfxer 7',f'std 7,{off+16}(9)'))
    n+=1

def setbit(cr,pos,value):
    shift=31-pos
    return (cr&~(1<<shift))|(value<<shift)

for op in ('crand','crandc','creqv','crnand','crnor','cror','crorc','crxor'):
    for d,a,b in [(31,0,8),(6,6,28),(4,24,4),(20,20,20),(0,31,0)]:
        for x,y in [(0,0),(0,1),(1,0),(1,1)]:
            for bg in (0xa5b6c7d8,0x7d93e126):
                seed(setbit(setbit(bg,a,x),b,y))
                out.append(f'{op} {d},{a},{b}')
                take(d)

for dst in range(8):
    for src in range(8):
        seed(0x5a93cf71)
        out.append(f'mcrf {dst},{src}')
        take(dst*4+2)

for field in range(8):
    for data in (0x00000000,0xffffffff,0x7412ce93):
        seed(0x8f1cd627)
        out.extend((f'lis 7,0x{data>>16:04x}',f'ori 7,7,0x{data&65535:04x}',
                    f'mtocrf {128>>field},7'))
        take(field*4+2)

out.extend(('mr 3,9','blr','.data','.quad 0','.bss','.balign 8','results:',f'.space {24*n}',
            '.section .note.GNU-stack,"",@progbits'))
Path(sys.argv[1]).write_text('\n'.join(out)+'\n')
print(24*n)
