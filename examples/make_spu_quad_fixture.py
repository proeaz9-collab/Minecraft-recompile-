"""An original local-store program using all six quadword address modes."""
from pathlib import Path
import sys
from make_spu_run_fixture import build, il, rr


def quad(op, reg, disp):
    assert disp % 4 == 0
    return op << 21 | ((disp // 4) & 65535) << 7 | reg


def main():
    code = [
        quad(0x19c, 1, 0x260-0x200),
        quad(0x104, 1, 0x17c),
        quad(0x184, 2, 0x17c),
        quad(0x11c, 2, 0x1f4-0x20c),
        quad(0x19c, 3, 0x1f4-0x210),
        rr(0x10d, 3, 28),
        (0xe0<<21)|(2<<14)|(3<<7)|3,
        il(10, 0x16e), il(11, 0x16), rr(0x144, 3, 10, 11),
        rr(0x1c4, 10, 10, 11), rr(0x10d, 10, 28), 0x102,
    ]
    data = [0x71234567, 0x891a2b3c, 0x4d5e6f70, 0x12345678]
    Path(sys.argv[1]).write_bytes(build(code+[0x00200000]*(24-len(code))+data))


if __name__ == "__main__":
    main()
