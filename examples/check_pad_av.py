"""Independent oracle for frames and stereo output of the original PPU soundboard."""
import argparse
from pathlib import Path
import struct

DISCONNECTED = 0xFF12151C
CONNECTED = 0xFF15263E
READY = 0xFF51CF99
PRESSED_LEFT = 0xFFFFB347
PRESSED_RIGHT = 0xFFEB67A8
# Specify GUI outcomes from the play script, not from PPU state or code.
STEPS = [
    ("absent", None, None, None),
    ("connect", 8, READY, None),
    ("left press", 2, PRESSED_LEFT, (32, 0.5, -0.25)),
    ("held left", 2, PRESSED_LEFT, None),
    ("release and move right", 13, READY, None),
    ("right press", 13, PRESSED_RIGHT, (64, -0.125, 0.5)),
    ("unplug while held", None, None, None),
    ("reconnect already held", 8, PRESSED_RIGHT, None),
    ("release to re-arm", 8, READY, None),
    ("right press after reconnect", 13, PRESSED_RIGHT, (64, -0.125, 0.5)),
]
PIXELS = struct.Struct(">144I")
SAMPLES = struct.Struct(">512f")


def audio(period, l, r):
    phase = [1.0] * (period // 2) + [-1.0] * (period // 2)
    return tuple(gain * sign for sign in phase * (256 // period) for gain in (l, r))


def verify_step(packet, step):
    name, x, marker, cue = STEPS[step-1]
    pkt = 1 + PIXELS.size + (SAMPLES.size if cue is not None else 0)
    if len(packet) != pkt or packet[0] != int(cue is not None):
        raise ValueError(f"{name}: wrong count of submitted PCM blocks or missing frame")
    pixels = PIXELS.unpack_from(packet, 1)
    background = CONNECTED if x is not None else DISCONNECTED
    for i, got in enumerate(pixels):
        row, col = divmod(i, 16)
        expected = marker if col == x and row in range(2, 7) else background
        if got != expected:
            raise ValueError(f"{name}: pixel ({col},{row}) = {got:#x}, expected {expected:#x}")
    if cue is not None and SAMPLES.unpack_from(packet, 1+PIXELS.size) != audio(*cue):
        raise ValueError(f"{name}: stereo samples differ from the reference")


def verify(data):
    offset = 0
    for step, (_, _, _, cue) in enumerate(STEPS, 1):
        packet_bytes = 1 + PIXELS.size + (SAMPLES.size if cue is not None else 0)
        verify_step(data[offset:offset+packet_bytes], step)
        offset += packet_bytes
    if offset != len(data):
        raise ValueError("unexpected trailing frame or PCM data")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("capture", type=Path)
    args = parser.parse_args()
    capture = args.capture.read_bytes()
    verify(capture)
    # Check that the proof could not accept an extra cue on a held frame,
    # a leaked marker after unplug, or swapped stereo channels.
    frame_size = 1 + PIXELS.size
    first_pcm = 3 * frame_size
    held = first_pcm + SAMPLES.size
    unplug = 6 * frame_size + 2 * SAMPLES.size
    rejected = []
    data = bytearray(capture)
    data[held] = 1
    rejected.append(data)
    data = bytearray(capture)
    data[unplug + 1 + 4 * (2 * 16 + 13):unplug + 5 + 4 * (2 * 16 + 13)] = struct.pack(">I", PRESSED_RIGHT)
    rejected.append(data)
    data = bytearray(capture)
    data[first_pcm:first_pcm+8] = data[first_pcm+4:first_pcm+8] + data[first_pcm:first_pcm+4]
    rejected.append(data)
    for altered in rejected:
        try:
            verify(altered)
        except ValueError:
            continue
        raise AssertionError("oracle accepted an altered capture")
    print("10 guest frames (1440 pixels), 3 stereo blocks (1536 samples); hold, release and unplug do not retrigger.")


if __name__ == "__main__":
    main()
