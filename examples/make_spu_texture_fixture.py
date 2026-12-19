"""Original SPU texture-row worker. Preferred words hold EA and two deltas."""
from pathlib import Path
import sys
from make_spu_run_fixture import build,il,rr

# The PPU supplies a 32-bit EA in the high half of argument 0. Argument 1
# supplies two equal 32-bit color additions; the remaining lanes are zero.
code=[
    il(7,0x100),rr(0x10d,7,16),rr(0x10d,3,18),
    il(8,16),rr(0x10d,8,19),il(9,1),rr(0x10d,9,20),il(10,0x40),rr(0x10d,10,21),
    rr(0x1a0,11,7),rr(0xc0,11,11,4),rr(0x120,11,7),
    il(10,0x20),rr(0x10d,10,21),rr(0x10d,11,28),0x102
]
Path(sys.argv[1]).write_bytes(build(code))
