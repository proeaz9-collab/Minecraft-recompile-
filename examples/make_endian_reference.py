"""Generate direct PowerPC byte-swap memory operations for the QEMU oracle."""
from pathlib import Path
import sys
seeds=[0x123456789abcdef0,0x8000f00d7623aa10,0xffff000000007eff,0xfedcab9800000000]
out=['.abiversion 2','.text','.globl rotate_suite','rotate_suite:',
     'lis 8,seeds@ha','addi 8,8,seeds@l','lis 9,results@ha','addi 9,9,results@l',
     'lis 10,cell@ha','addi 10,10,cell@l']
n=0
for width,load,store in [(2,'lhbrx','sthbrx'),(4,'lwbrx','stwbrx')]:
    for off in range(0,8,width):
        for i in range(len(seeds)):
            for mode in range(3):
                # Modes cover zero base, nonzero base, and destination/index
                # aliasing. Original qword data also guards all neighbors.
                ds=32*n
                out += [f'ld 11,{8*i}(8)','std 11,0(10)','lis 7,0xa5b6',
                        'ori 7,7,0xc7d8','mtcrf 255,7']
                if mode==0:
                    out += [f'addi 6,10,{off}',f'{load} 5,0,6']
                elif mode==1:
                    out += [f'li 6,{off}',f'{load} 5,10,6']
                else:
                    out += [f'addi 6,10,{off}',f'{load} 6,0,6','mr 5,6',f'li 6,{off}']
                out += [f'std 5,{ds}(9)',f'ld 4,{8*((i+1)%4)}(8)']
                args='0,6' if mode==0 else '10,6'
                out += [f'{store} 4,{args}','ld 11,0(10)',f'std 11,{ds+8}(9)',
                        f'{load} 5,{args}',f'std 5,{ds+16}(9)','mfcr 7',f'std 7,{ds+24}(9)']
                n+=1
out += ['mr 3,9','blr','.data','.balign 8','seeds:',*(f'.quad 0x{x:016x}' for x in seeds),
        '.bss','.balign 8','cell:','.space 8','results:',f'.space {32*n}',
        '.section .note.GNU-stack,"",@progbits']
Path(sys.argv[1]).write_text('\n'.join(out)+'\n')
print(32*n)
