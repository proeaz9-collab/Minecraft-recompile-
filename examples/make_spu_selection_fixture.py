"""A small original SPU ELF exercising byte masks and aliased bit selection."""
from pathlib import Path
import sys
from make_spu_run_fixture import build, rr


def imm(op, reg, value):
    return op << 21 | value << 7 | reg


def selb(dst, a, b, select):
    return 8 << 28 | dst << 21 | b << 14 | a << 7 | select


def main():
    code = [
        imm(0x208, 1, 0x1122), imm(0x304, 1, 0x3344),
        imm(0x208, 2, 0xa1b2), imm(0x304, 2, 0xc3d4),
        imm(0x194, 3, 0x8421), selb(3, 1, 2, 3), rr(0x10d, 3, 28),
        imm(0x194, 3, 0x5000), selb(1, 1, 2, 3), rr(0x10d, 1, 28),
        0x102,
    ]
    Path(sys.argv[1]).write_bytes(build(code))


if __name__ == "__main__":
    main()
