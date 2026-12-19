"""Original SPU ELF that shuffles two distinct vectors and reports the result."""
from pathlib import Path
import sys
from make_spu_run_fixture import build, il, rr


def shufb(dst, a, b, control):
    return 0xb << 28 | dst << 21 | b << 14 | a << 7 | control


def main():
    code = [
        il(10, 0x240),
        rr(0x1a0, 1, 10), rr(0x1a0, 2, 10, 1), rr(0x1a0, 3, 10, 2),
        shufb(1, 1, 2, 3), rr(0x10d, 1, 28),
        shufb(3, 1, 2, 3), rr(0x10d, 3, 28), 0x102,
    ]
    literals = [
        0x01020304, 0x05060708, 0x090a0b0c, 0x0d0e0f10,
        0x11121314, 0x15161718, 0x191a1b1c, 0x1d1e1f20,
        0x1f00c0e0, 0x0f149000, 0x00100f11, 0x1e10807f,
    ]
    Path(sys.argv[1]).write_bytes(build(code + [0x00200000] * (16 - len(code)) + literals))


if __name__ == "__main__":
    main()
