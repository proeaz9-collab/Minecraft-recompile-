"""Original public-group SPU fixture with GET, vector add, PUT and exit."""
from pathlib import Path
import sys
from make_spu_run_fixture import build,il,rr

def encode(mode):
    delta=100 if mode=="narrow" else 7
    # Guest arguments supply guest effective addresses via preferred words.
    code=[il(7,0x100),rr(0x10d,7,16),rr(0x10d,3,18),
          il(8,16),rr(0x10d,8,19),il(9,1),rr(0x10d,9,20),il(10,0x40),rr(0x10d,10,21),
          rr(0x1a0,11,7),il(12,delta),rr(0xc0,11,11,12),rr(0x120,11,7)]
    if mode=="narrow":
        code += [il(7,0x104),rr(0x10d,7,16),il(8,4),rr(0x10d,8,19)]
    code += [rr(0x10d,4,18),il(10,0x20),rr(0x10d,10,21)]
    if mode=="late":code.append(0xffffffff)
    if mode=="limit":code.extend([rr(0x10d,10,21)]*32)
    code.extend([rr(0x10d,11,28),0x102])
    return code

if __name__=='__main__':
    d=Path(sys.argv[1])
    for name in ('whole','narrow','late','limit'):
        d.joinpath(name+'.elf').write_bytes(build(encode(name)))
