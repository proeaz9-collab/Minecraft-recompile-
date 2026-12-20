"""Original SPU texture-row workers: arguments or mailbox, plus no-retarget control."""
import argparse
from pathlib import Path
from make_spu_run_fixture import build,il,rr
from make_spu_selection_fixture import imm
from make_spu_shuffle_fixture import shufb


def ai(t,a,value):
    return (0xe0<<21)|((value&1023)<<14)|(a<<7)|t


def require_channel(ch,value):
    # Leave the PC at an illegal instruction on a wrong value.
    return [rr(0xd,25,ch),ai(25,25,-value),(0x100<<21)|(2<<7)|25,0xffffffff]


def encode(retarget, mailbox=False):
    # Argument 0 supplies a 32-bit EA in its preferred word. Argument 1
    # contains two corresponding color additions (and two zero lanes).
    code = [rr(0xd,3,29)] if mailbox else []  # Receive row EA instead of an argument.
    code += [
        il(7,0x100),rr(0x10d,7,16),rr(0x10d,3,18),
        il(8,16),rr(0x10d,8,19),il(9,1),rr(0x10d,9,20),il(10,0x40),rr(0x10d,10,21),
        rr(0x1a0,11,7),rr(0xc0,11,11,4),rr(0x120,11,7),rr(0x120,11,7,1),
        # List: the first pixel has size 4 plus a stall; the second starts
        # skipped. A second local quad provides the matching low address bits.
        il(19,0x180),imm(0x208,20,0x8000),imm(0x304,20,4),
        il(27,0),rr(0x1f7,22,19,8),shufb(20,27,20,22),
        rr(0x1f6,22,19,4),shufb(20,3,20,22),rr(0x120,20,19),
        il(26,2),rr(0x10d,26,1),rr(0x10d,19,18),il(10,0x26),rr(0x10d,10,21),
    ]
    code += require_channel(0,2) + require_channel(25,2) + [
        rr(0x10d,26,2),rr(0x10d,26,22),rr(0x10d,27,23),
    ] + require_channel(24,0)
    if mailbox:
        code += require_channel(29,73)  # Release only after the first PUT segment staged.
    code += [
        il(21,4),ai(24,3,4),rr(0x1f6,22,19,8),shufb(20,21,20,22),
        rr(0x1f6,22,19,12),shufb(20,24,20,22),
        rr(0x120,20,19) if retarget else 0x00200000,
        rr(0x10d,9,26),rr(0x10d,26,23),
    ] + require_channel(24,2) + [rr(0x10d,11,28),0x102]
    return code


if __name__ == '__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('output',type=Path)
    mode=parser.add_mutually_exclusive_group()
    mode.add_argument('--no-retarget',action='store_true')
    mode.add_argument('--mailbox',action='store_true')
    args=parser.parse_args()
    args.output.write_bytes(build(encode(not args.no_retarget, args.mailbox)))
