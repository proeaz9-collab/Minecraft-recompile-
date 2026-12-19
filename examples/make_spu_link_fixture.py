"""An original SPU ELF with three nested calls and observable return links."""
from pathlib import Path
import sys
from make_spu_run_fixture import build, il, rr


def link(op, rt, offset):
    return op << 21 | ((offset // 4) & 0xffff) << 7 | rt


def main():
    code = [
        il(3, 7),                         # 0x200
        link(0x198, 0, 0x228 - 0x204),   # 0x204: brsl $0,outer
        rr(0x10d, 3, 28),                # 0x208: result 42
        rr(0x10d, 0, 28),                # caller's link 0x208
        rr(0x10d, 8, 28),                # outer's link 0x22c
        rr(0x10d, 9, 28),                # inner's link 0x240
        0x102,                           # 0x218: stop
        (0xe0 << 21) | (1022 << 14) | (3 << 7) | 3,  # 0x21c: leaf subtracts 2
        rr(0x1a8, 0, 9),                 # 0x220: leaf return
        0xffffffff,
        link(0x188, 8, 0x238),           # 0x228: outer calls absolute
        (0xe0 << 21) | (27 << 14) | (3 << 7) | 3,
        rr(0x1a8, 0, 0),                 # 0x230: outer return
        0xffffffff,
        il(9, 0x21d),                    # 0x238: low bits ignored on indirect call
        rr(0x1a9, 9, 9),                 # 0x23c: aliased target and link
        (0xe0 << 21) | (10 << 14) | (3 << 7) | 3,
        rr(0x1a8, 0, 8),                 # 0x244: inner return
    ]
    Path(sys.argv[1]).write_bytes(build(code))


if __name__ == "__main__":
    main()
