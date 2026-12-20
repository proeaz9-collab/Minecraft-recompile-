"""Check three original SPU-DMA frames, independent of the runtime and renderer."""
import argparse
import json
from pathlib import Path
from PIL import Image
from verify_scene_screenshot import canvas, distance
from spu_texture_assets import MAILBOX_PROFILE, PROFILE, PACK_FILE, WORKER_ELF, input_specs

BG = (0x15, 0x22, 0x37)
BASE = (((0x8A1E33, 0x298345), (0x24517E, 0x875D22)),
        ((0x1C668C, 0xB44F40), (0x507340, 0x472B86)))
DELTA = (0x100400, 0x000826)


def expected(step, x, y, mailbox=False):
    if not (4 <= x < 12 and 2 <= y < 6):
        return BG
    col, row = (x - 4) // 4, (y - 2) // 2
    palette = not mailbox and step == 3
    transitioned = step == 3 if mailbox else step > 1
    color = BASE[palette][row][col] + (DELTA[row] if transitioned else 0)
    return ((color >> 16) & 255, (color >> 8) & 255, color & 255)


def pixels(path, step, mailbox=False):
    with Image.open(path) as source:
        im = source.convert("RGB")
    x0, y0, x1, y1 = canvas(im, BG)
    px = im.load()
    for y in range(9):
        for x in range(16):
            want = expected(step, x, y, mailbox)
            for dx in (.25, .75):
                for dy in (.25, .75):
                    got = px[int(x0 + (x1 - x0) * (x + dx) / 16), int(y0 + (y1 - y0) * (y + dy) / 9)]
                    if distance(got, want) > 8:
                        raise ValueError(f"step {step}, texel ({x},{y}): {got} != {want}")
    print(f"Original SPU texture step {step}: 576/576 image samples")


def proof(row, step, pid, renderer, mailbox=False):
    done = step == 4
    specs = input_specs(mailbox)
    expected_row = {
        "profile": MAILBOX_PROFILE if mailbox else PROFILE,
        "environment": "iOS Simulator", "renderer": renderer, "app_pid": pid, "step": step,
        "ok": True, "result": 42 if done else 0, "failure": 0,
        "guest_open": not done, "scanout_valid": not done, "id": 0 if done else 4,
        "flips": 0 if done else step, "drains": 0 if done else step + 1,
        "texture_draws": 0 if done else step, "texture_samples": 0 if done else step * 32,
        "pack_bytes": specs[PACK_FILE][0], "worker_bytes": specs[WORKER_ELF][0],
    }
    for key, want in expected_row.items():
        got = row.get(key)
        if got != want or type(got) is not type(want):
            raise ValueError(f"step {step}, proof {key}: {got!r} != {want!r}")


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--mailbox", action="store_true")
    sub = p.add_subparsers(dest="mode", required=True)
    img = sub.add_parser("pixels")
    img.add_argument("png", type=Path)
    img.add_argument("step", type=int, choices=range(1, 4))
    meta = sub.add_parser("proof")
    meta.add_argument("json", type=Path)
    meta.add_argument("step", type=int, choices=range(1, 5))
    meta.add_argument("pid", type=int)
    meta.add_argument("renderer", choices=("Metal", "UIKit"))
    a = p.parse_args()
    try:
        if a.mode == "pixels":
            pixels(a.png, a.step, a.mailbox)
        else:
            proof(json.loads(a.json.read_text(encoding="utf-8")), a.step, a.pid, a.renderer, a.mailbox)
    except (OSError, ValueError) as exc:
        p.exit(2, f"SPU texture check failed: {exc}\n")


if __name__ == "__main__":
    main()
