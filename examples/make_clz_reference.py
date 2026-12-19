"""Generate original PPC64 instructions to check CLZ against an independent CPU."""
from pathlib import Path
import sys
# Every position; add mixed patterns, including nonzero upper + zero lower word.
vals=[0,2**64-1,0xcafebabe00000000,0x12340000000f0000]+[1<<i for i in range(64)]
out=['.abiversion 2','.text','.globl rotate_suite','rotate_suite:',
    'lis 8,seeds@ha','addi 8,8,seeds@l','lis 9,results@ha','addi 9,9,results@l']
n=0
for op in ('cntlzw','cntlzd'):
    for j,_ in enumerate(vals):
        for rc in (False,True):
            dest=4 if (j+rc)%2 else 5
            out += [f'ld 4,{j*8}(8)','li 5,-1','lis 7,0x5a5a','ori 7,7,0xa5a5','mtcrf 255,7',
                    ('lis 7,0xe000' if j%2 else 'lis 7,0x2000'),'rldicl 7,7,0,32','mtxer 7',
                    f'{op}{"." if rc else ""} {dest},4','mfcr 7',f'std {dest},{24*n}(9)',
                    f'std 7,{24*n+8}(9)','mfxer 7',f'std 7,{24*n+16}(9)']
            n+=1
out += ['mr 3,9','blr','.data','.balign 8','seeds:',*(f'.quad 0x{i:016x}' for i in vals),
        '.bss','.balign 8','results:',f'.space {24*n}', '.section .note.GNU-stack,"",@progbits']
Path(sys.argv[1]).write_text('\n'.join(out)+'\n');print(24*n)
