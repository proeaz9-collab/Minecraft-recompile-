"""Build an original PPC64 ELF that exercises the project-local host ABI."""
import argparse
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "examples"))
from make_demo import fixture

SC_INPUT, SC_CLEAR, SC_TONE, SC_MENU = 0x4840, 0x4841, 0x4842, 0x4843
SC = 0x44000002
BLR = 0x4E800020

def d_form(op, rt, ra, immediate):
    return op << 26 | rt << 21 | ra << 16 | (immediate & 0xffff)

def li(rt, val):
    return d_form(14, rt, 0, val)

def program(mode):
    words = [
        li(11, SC_INPUT), SC,
        d_form(24, 3, 8, 0),              # mr r8,r3, encoded as ori r8,r3,0
        d_form(28, 3, 6, 0xffff),         # andi. r6,r3,0xffff
        d_form(25, 6, 6, 0xff20),         # oris r6,r6,0xff20 (ARGB)
        d_form(15, 3, 0, 2),              # lis r3,2 (guest writable data)
        d_form(36, 6, 3, 4),              # stw r6,4(r3) (set color argument)
        li(4, 12), li(11, SC_CLEAR), SC,
        d_form(29, 8, 7, 0x100),          # andis. r7,r8,0x0100 (press edge)
        0x4182000c,                       # beq +12: skip the tone when idle
        li(11, SC_TONE), SC,
        li(3, 42), BLR,
    ]
    if mode == "menu":
        # Keep the existing clear/tone fixture stable. Menu guest computes its
        # own row and activation output from the quantized host input.
        words=words[:10]+[
            d_form(28, 8, 9, 0xff00),      # Extract packed Y coordinate.
            d_form(10, 0, 9, 0x8c00),     # Around y=79 in the 144-pixel frame.
            li(3, 0), 0x41800008, li(3, 1),
            d_form(29, 8, 9, 0x100),
            li(4, 0), 0x41820008, li(4, 1),
            d_form(24, 3, 10, 0),         # preserve row across SC_MENU
            li(11, SC_MENU), SC,
            d_form(11, 0, 10, 1), 0x40820018,  # not AUDIO TEST → skip sound
            d_form(11, 0, 4, 1), 0x40820010,   # idle → skip sound
            li(11, SC_TONE), SC, 0x48000004,
            li(3, 42), BLR,
        ]
    if mode == "bad-length":
        words[7] = li(4, 36)
    elif mode == "bad-address":
        words[8:8] = [li(3, -4)]         # Replace the pointer after guest writes.
    elif mode == "late-fault":
        words[-2:] = [li(11, 0x7fff), SC, BLR]
    return fixture(words, struct.pack(">III", 0x00081d90, 0, 0xf0))

if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    parser.add_argument("--mode", choices=("normal", "menu", "bad-length", "bad-address", "late-fault"),
                        default="normal")
    args = parser.parse_args()
    args.output.write_bytes(program(args.mode))
