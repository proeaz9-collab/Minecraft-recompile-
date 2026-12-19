"""Original SPU ELF using masked read, acknowledge, mailbox and DMA-tag events."""
from pathlib import Path
import sys
from make_spu_run_fixture import build, il, rr
from make_spu_selection_fixture import imm


def main():
    code = [
        il(1,0x11), rr(0x10d,1,1), rr(0xd,2,0),
        rr(0x10d,2,28), rr(0x10d,2,2), rr(0xd,3,29), rr(0x10d,3,28),
        imm(0x208,4,0x4000), imm(0x304,4,4), rr(0x10d,4,22),
        il(5,2), rr(0x10d,5,23), rr(0xd,2,0), rr(0x10d,2,28),
        rr(0x10d,2,2), rr(0xd,3,24), rr(0x10d,3,28), 0x102,
    ]
    Path(sys.argv[1]).write_bytes(build(code))


if __name__ == "__main__":
    main()
