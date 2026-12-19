"""Original public-group SPU fixtures with GET, data updates, PUT and exit."""
from pathlib import Path
import sys
from make_spu_run_fixture import build,il,rr
from make_spu_selection_fixture import imm
from make_spu_shuffle_fixture import shufb

def get_code(command=0x40):
    # Guest arguments supply guest effective addresses via preferred words.
    return [il(7,0x100),rr(0x10d,7,16),rr(0x10d,3,18),
            il(8,16),rr(0x10d,8,19),il(9,1),rr(0x10d,9,20),
            il(10,command),rr(0x10d,10,21)]

def encode(mode):
    delta=100 if mode=="narrow" else 7
    code=get_code()+[rr(0x1a0,11,7),il(12,delta),rr(0xc0,11,11,12),rr(0x120,11,7)]
    if mode=="narrow":
        code += [il(7,0x104),rr(0x10d,7,16),il(8,4),rr(0x10d,8,19)]
    code += [rr(0x10d,4,18),il(10,0x20),rr(0x10d,10,21)]
    if mode=="late":code.append(0xffffffff)
    if mode=="limit":code.extend([rr(0x10d,10,21)]*32)
    code.extend([rr(0x10d,11,28),0x102])
    return code

def encode_insert(fail):
    code=get_code(0x41)+[  # GET with barrier.
        rr(0x1a0,11,7), il(13,0x0be9),
        rr(0x1f4,14,7,1), shufb(11,13,11,14),  # byte 1
        il(12,7), rr(0x1d5,14,7,12), shufb(11,13,11,14),  # aligned bytes 6-7
        imm(0x208,13,0x89ab), imm(0x304,13,0xcdef), il(12,0x110),
        rr(0x1f6,14,12,(-3)&127), shufb(11,13,11,14),   # bytes 12-15
        rr(0x120,11,7), rr(0x10d,4,18), il(10,0x22), rr(0x10d,10,21), # PUT with fence.
        il(10,0), rr(0x10d,10,16), rr(0x10d,10,17), rr(0x10d,10,18),
        rr(0x10d,10,19),  # The SDK ordering helpers submit zero transfer operands.
        il(10,0xc0), rr(0x10d,10,21), il(10,0xc8), rr(0x10d,10,21),
        il(10,0xcc), rr(0x10d,10,21),
        il(10,2), rr(0x10d,10,22), rr(0x10d,10,23), rr(0xd,12,24),
        (0xe0<<21)|(1022<<14)|(12<<7)|12, # ai $12,$12,-2: exactly the selected tag.
        (0x100<<21)|(2<<7)|12, 0xffffffff, # brz $12,+8; unexpected status faults.
    ]
    return code+([0xffffffff] if fail else [rr(0x10d,11,28),0x102])

if __name__=='__main__':
    d=Path(sys.argv[1])
    for name in ('whole','narrow','late','limit'):
        d.joinpath(name+'.elf').write_bytes(build(encode(name)))
    for name in ('insert','insertlate'):
        d.joinpath(name+'.elf').write_bytes(build(encode_insert(name=='insertlate')))
