"""Emit original arithmetic-shift cases, leaving results to an independent CPU."""
from pathlib import Path
import sys
vals=[0,1,0xffffffffffffffff,0x8000000000000000,0x0000000080000000,
      0x7fffffffffffffff,0xdeadbeeffffffffe,0xffffffff00000002]
out=['.abiversion 2','.text','.globl rotate_suite','rotate_suite:',
    'lis 8,seeds@ha','addi 8,8,seeds@l','lis 9,results@ha','addi 9,9,results@l']
n=0
for op,bits,variable in [('sraw',32,True),('srad',64,True),('srawi',32,False),('sradi',64,False)]:
    shifts=[0,1,2,7,16,bits//2-1,bits-2,bits-1]
    if variable:shifts += [bits,bits+1,2*bits-1,2*bits,2*bits+1]
    for j,val in enumerate(vals):
        for k,shift in enumerate(shifts):
            for rc in (False,True):
                # Cover simultaneous destination/source or destination/count aliases.
                dest=[4,5,6][(k+j+rc)%3]
                out += [f'ld 4,{j*8}(8)',f'li 6,{shift}','lis 7,0x5a5a',
                        'ori 7,7,0xa5a5','mtcrf 255,7',('lis 7,0xe000' if (j+k)%2 else 'li 7,0'),
                        'rldicl 7,7,0,32','mtxer 7',f'{op}{"." if rc else ""} {dest},4,{6 if variable else shift}',
                        'mfcr 7',f'std {dest},{24*n}(9)',f'std 7,{24*n+8}(9)','mfxer 7',f'std 7,{24*n+16}(9)']
                n+=1
out += ['mr 3,9','blr','.data','.balign 8','seeds:',*(f'.quad 0x{i:016x}' for i in vals),
        '.bss','.balign 8','results:',f'.space {24*n}', '.section .note.GNU-stack,"",@progbits']
Path(sys.argv[1]).write_text('\n'.join(out)+'\n');print(24*n)
