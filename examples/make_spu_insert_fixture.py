"""Original SPU ELF: read, update and store byte fields inside two local quads."""
from pathlib import Path
import sys
from make_spu_run_fixture import build, il, rr
from make_spu_shuffle_fixture import shufb


def insert(op, address, operand, slot):
    return [
        rr(0x1a0, 2, slot), rr(op, 3, address, operand & 127),
        shufb(2, 1, 2, 3), rr(0x120, 2, slot),
    ]


def dump(slot):
    result = [rr(0x1a0, 2, slot), rr(0x10d, 2, 28)]
    for mask in (2, 3, 4):
        result += [rr(0x1a0, 3, 10, mask), shufb(4, 2, 2, 3), rr(0x10d, 4, 28)]
    return result


def main():
    code = [
        il(10, 0x300), il(11, 0x400), il(14, 0x410), il(12, 7), il(13, 15),
        rr(0x1a0, 1, 10), rr(0x1a0, 2, 10, 1), rr(0x120, 2, 11), rr(0x120, 2, 14),
    ]
    code += insert(0x1f4, 11, 1, 11)   # cbd: insert a4 at byte 1
    code += insert(0x1d5, 11, 12, 11)  # chx: insert a3 a4 at aligned byte 6
    code += insert(0x1f6, 14, -3, 11)  # cwd: address 0x40d, aligned byte 12
    code += insert(0x1d7, 14, 13, 14)  # cdx: replace right half of second quad
    code += dump(11) + dump(14) + [0x102]
    literals = [0xa1a2a3a4, 0xb1b2b3b4, 0xc1c2c3c4, 0xd1d2d3d4,
                0x11223344, 0x55667788, 0x99aabbcc, 0xddeeff00]
    literals += [0x04050607, 0, 0, 0, 0x08090a0b, 0, 0, 0, 0x0c0d0e0f, 0, 0, 0]
    assert len(code) <= 64
    Path(sys.argv[1]).write_bytes(build(code + [0x00200000] * (64 - len(code)) + literals))


if __name__ == "__main__":
    main()
