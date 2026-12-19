"""Validate exact ARGB, preview pixels, and platform-specific alpha evidence."""
import argparse
from io import BytesIO
import json
import struct
from pathlib import Path
from uuid import UUID

from PIL import Image, ImageCms

from alpha_assets import SHA256, manifest
from verify_scene_screenshot import canvas, distance

FRAMES = 9
BG = 0xFF273A55
COLORS = (0x00B04315, 0x7F237699, 0x80DC8444, 0xFF40B985)
MASK = (0, 3, 4, 7, 8, 11, 12, 15, 15)
SIMULATOR = "iPhone Simulator"
DEVICE = "physical iPhone"


def pixels(step):
    for y in range(9):
        for x in range(16):
            if 4 <= x < 12 and 2 <= y < 6:
                quadrant = (x - 4) // 4 + 2 * ((y - 2) // 2)
                if MASK[step - 1] & (1 << quadrant):
                    yield COLORS[quadrant]
                    continue
            yield BG


def rgb(value):
    return ((value >> 16) & 255, (value >> 8) & 255, value & 255)


def check_raw(data, step):
    if data != struct.pack(">144I", *pixels(step)):
        raise ValueError(f"step {step}: raw 16×9 ARGB does not match reference")


def check_screen(im, step):
    profile = im.info.get("icc_profile")
    im = (ImageCms.profileToProfile(im, BytesIO(profile), ImageCms.createProfile("sRGB"), outputMode="RGB")
          if profile else im.convert("RGB"))
    x0, y0, x1, y1 = canvas(im, rgb(BG))
    px = im.load()
    for i, color in enumerate(pixels(step)):
        y, x = divmod(i, 16)
        for dx in (.25, .75):
            for dy in (.25, .75):
                got = px[int(x0 + (x1 - x0) * (x + dx) / 16), int(y0 + (y1 - y0) * (y + dy) / 9)]
                if distance(got, rgb(color)) > 8:
                    raise ValueError(f"step {step}: preview pixel ({x},{y}) {got} != {rgb(color)}")


def check_proof(row, step, environment, renderer, pid, run_id):
    if not isinstance(row, dict):
        raise ValueError(f"step {step}: proof is not a JSON object")
    done = step == FRAMES + 1
    writes = sum(bin(m).count("1") for m in MASK[:step]) * 8
    want = {
        "environment": environment, "renderer": renderer, "app_pid": pid, "run_id": run_id,
        "guest_sha256": SHA256, "step": step, "ok": True, "result": 42 if done else 0,
        "failure": 0, "guest_open": not done, "scanout_valid": not done,
        "id": 0 if done else 4, "flips": 0 if done else step, "drains": 0 if done else step,
        "surface_fragments": 0 if done else writes, "texture_samples": 0 if done else 32 * step,
        "alpha_rejected": 0 if done else 32 * step - writes,
    }
    for key, expected in want.items():
        got = row.get(key)
        if got != expected or type(got) is not type(expected):
            raise ValueError(f"step {step}: {key} {got!r} != {expected!r}")


def load(path):
    return json.loads(path.read_text(encoding="utf-8"))


def run_identity(folder, pid=None):
    row = load(folder / "hb-alpha-proof-1.json")
    run_id, observed_pid = row["run_id"], row["app_pid"]
    if type(observed_pid) is not int or observed_pid <= 0 or (pid is not None and pid != observed_pid):
        raise ValueError("invalid or mismatched app PID")
    if type(run_id) is not str or UUID(run_id).version != 4:
        raise ValueError("invalid app run identifier")
    return observed_pid, run_id


def step_evidence(folder, screens, step, environment, renderer, pid):
    pid, run_id = run_identity(folder, pid)
    check_proof(load(folder / f"hb-alpha-proof-{step}.json"), step, environment, renderer, pid, run_id)
    if step <= FRAMES:
        check_raw((folder / f"hb-alpha-frame-{step}.argb").read_bytes(), step)
        with Image.open(screens / f"alpha-step-{step}.png") as image:
            check_screen(image, step)


def local(output):
    for step in range(1, FRAMES + 1):
        check_raw((output / f"alpha-{step}.argb").read_bytes(), step)
        bgra = (output / f"alpha-{step}.bgra").read_bytes()
        want = [bytes((*reversed(rgb(value)), 255)) for value in pixels(step)]
        expected = b"".join(b"".join(pixel * 16 for pixel in want[y*16:(y+1)*16]) * 16 for y in range(9))
        if bgra != expected:
            raise ValueError(f"step {step}: opaque BGRA preview does not match reference")
        frame = Image.frombytes("RGBA", (256, 144), bgra, "raw", "BGRA").convert("RGB")
        for width, height in ((390, 844), (844, 390)):
            w = min(int(width*.93), (height-80)*16//9)
            h = round(w*9/16)
            art = Image.new("RGB", (width, height), (9, 11, 17))
            art.paste(frame.resize((w, h), Image.Resampling.NEAREST), ((width-w)//2, (height-h)//2))
            check_screen(art, step)
            wrong = 2 if step == 1 else 1
            try:
                check_screen(art, wrong)
            except ValueError:
                pass
            else:
                raise ValueError(f"wrong preview accepted for local step {step}")
    print("Portable host proof: 9 exact ARGB/BGRA pairs, 18 synthetic layouts, no Apple execution.")


def main():
    p = argparse.ArgumentParser(description=__doc__)
    commands = p.add_subparsers(dest="mode", required=True)
    commands.add_parser("local").add_argument("output", type=Path)
    step = commands.add_parser("sim-step")
    step.add_argument("folder", type=Path)
    step.add_argument("screens", type=Path)
    step.add_argument("step", type=int, choices=range(1, FRAMES + 2))
    step.add_argument("pid", type=int)
    step.add_argument("renderer", choices=("Metal", "UIKit"))
    device = commands.add_parser("device")
    device.add_argument("folder", type=Path)
    device.add_argument("screens", type=Path)
    a = p.parse_args()
    try:
        if a.mode == "local":
            local(a.output)
        elif a.mode == "sim-step":
            step_evidence(a.folder, a.screens, a.step, SIMULATOR, a.renderer, a.pid)
        else:
            if load(a.folder / "alpha-manifest.json") != manifest():
                raise ValueError("wrong alpha profile manifest")
            for step in range(1, FRAMES + 2):
                step_evidence(a.folder, a.screens, step, DEVICE, "Metal", None)
            print("Physical iPhone evidence validated: 9 ARGB and screenshot pairs, exit 42.")
    except (OSError, ValueError, TypeError, KeyError) as exc:
        p.exit(2, f"GCM alpha check failed: {exc}\n")


if __name__ == "__main__":
    main()
