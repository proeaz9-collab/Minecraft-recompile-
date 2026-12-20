"""Original SPU workers: mailbox-submitted addresses, DMA and late exits."""
from pathlib import Path
import sys

from make_spu_dma_fixture import get_code
from make_spu_run_fixture import build, il, rr


def read_mailbox(register):
    return rr(0x00d, register, 29)  # rdch rN,SPU_RdInMbox


def expect_mailbox(word):
    # Read, subtract the expected word, and skip the fault only on equality.
    return [read_mailbox(16), (0x0e0 << 21) | ((-word & 1023) << 14) | (16 << 7) | 16,
            (0x100 << 21) | (2 << 7) | 16, 0xffffffff]


def worker(delta, trailer):
    return ([read_mailbox(16)] + get_code(eal_register=16) +
            [rr(0x1a0, 11, 7), il(12, delta), rr(0x0c0, 11, 11, 12), rr(0x120, 11, 7),
             rr(0x10d, 4, 18), il(10, 0x20), rr(0x10d, 10, 21)] +
            trailer + [rr(0x10d, 11, 28), 0x102])


def main(out):
    first = worker(7, expect_mailbox(73))
    second = worker(100, expect_mailbox(31) + expect_mailbox(63) + expect_mailbox(91))
    # The first interval retires 1020 instructions. A new budget after the
    # next mailbox would erroneously let this tiny tail reach a valid STOP.
    timeout = ([read_mailbox(16)] + [0x00200000] * 1019 +
               [read_mailbox(16)] + [0x00200000] * 5 +
               [il(11, 42), rr(0x10d, 11, 28), 0x102])
    for name, code in (("mail-first", first), ("mail-second", second), ("mail-budget", timeout)):
        out.joinpath(name + ".elf").write_bytes(build(code))


if __name__ == "__main__":
    main(Path(sys.argv[1]))
