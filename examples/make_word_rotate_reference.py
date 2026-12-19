"""Emit original PPC test source. The reference is QEMU, not a copy of the translator."""
import sys
from pathlib import Path
pairs=[(0,31),(0,0),(31,31),(3,27),(27,3),(31,0),(16,15),(30,29)]
source=[0xfeedbeef81ab237d,0xfedcba9800000000,0x11111111ffffffff,0x0000000080000001]
out=['.abiversion 2','.text','.globl rotate_suite','rotate_suite:',
     'lis 8,seeds@ha','addi 8,8,seeds@l','lis 9,results@ha','addi 9,9,results@l']
i=0
for op in ('rlwinm','rlwimi','rlwnm'):
    for j,(mb,me) in enumerate(pairs):
        for k,count in enumerate((0,1,31,32,63,127)):
            # Vary source/dest aliasing and register count/dest overlap.
            dest=4 if (j+k)%3==0 else 5
            shiftreg=dest if (j+k)%3==2 else 6
            rc=(j^k)&1
            out += [f'ld 4,{8*((j+k)%4)}(8)','ld 5,32(8)',f'li 6,{count}',
                    'lis 7,0x5a5a','ori 7,7,0xa5a5','mtcrf 255,7',
                    'lis 7,0x8000' if k%2 else 'li 7,0','mtxer 7']
            arg=shiftreg if op=='rlwnm' else count%32
            out += [f'{op}{"." if rc else ""} {dest},4,{arg},{mb},{me}',
                    'mfcr 7',f'std {dest},{16*i}(9)',f'std 7,{16*i+8}(9)']
            i+=1
# The same QEMU oracle checks the compiler's mfocrf (one field) without
# assuming unspecified fields: compare only the selected nibble and full CR.
for field in range(8):
    mask=1<<field
    out+=['lis 7,0x1234','ori 7,7,0x5678','mtcrf 255,7',f'mfocrf 5,{mask}',
          f'rlwinm 5,5,0,{28-4*field},{31-4*field}','mfcr 7',f'std 5,{16*i}(9)',f'std 7,{16*i+8}(9)']
    i+=1
out+=['mr 3,9','blr','.data','.balign 8','seeds:',
      *(f'.quad 0x{v:016x}' for v in source+[0xda7aba5e10fe1935]),
      '.bss','.balign 8','results:',f'.space {16*i}', '.section .note.GNU-stack,"",@progbits']
Path(sys.argv[1]).write_text('\n'.join(out)+'\n')
print(16*i)
