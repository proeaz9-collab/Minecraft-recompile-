"""Check the native Simulator app's exact frame, PCM and screenshot evidence."""
import argparse
import json
from pathlib import Path
import sys
from pad_av_assets import ELF_SHA

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "examples"))
from check_pad_av import CONNECTED, DISCONNECTED, STEPS, verify_step


def check_app(proof, step, pid):
    if not isinstance(proof, dict):
        raise ValueError("expected a native app proof object")
    done = step == len(STEPS)+1
    wants_pcm = not done and STEPS[step-1][3] is not None
    wanted = {"environment": "iOS Simulator", "renderer": "Metal",
              "input": "scripted-project-fixture", "guest_sha256": ELF_SHA, "app_pid": pid,
              "step": step, "ok": True, "rc": 0, "result": 42 if done else 0,
              "flips": 0 if done else step, "guest_open": not done,
              "scanout_valid": not done, "id": 0 if done else 4, "pcm_blocks": int(wants_pcm)}
    for key, value in wanted.items():
        got = proof.get(key)
        if got != value or type(got) is not type(value):
            raise ValueError(f"step {step}: proof {key}: {got!r}, expected {value!r}")
    scheduled = proof.get("audio_scheduled")
    if type(scheduled) is not bool or (scheduled and not wants_pcm):
        raise ValueError(f"step {step}: invalid AVAudioEngine scheduling record")
    return scheduled  # Never use this as evidence of audible audio.


def check_pixels(path, step):
    from PIL import Image
    from verify_scene_screenshot import canvas, distance, rgb
    name, x, marker, _ = STEPS[step-1]
    bg = rgb(DISCONNECTED if x is None else CONNECTED)
    with Image.open(path) as f:
        image = f.convert("RGB")
    x0, y0, x1, y1 = canvas(image, bg)
    for row in range(9):
        for col in range(16):
            expected = rgb(marker) if col == x and row in range(2, 7) else bg
            for dx in (.25, .75):
                for dy in (.25, .75):
                    pixel = image.getpixel((int(x0 + (x1-x0)*(col+dx)/16), int(y0 + (y1-y0)*(row+dy)/9)))
                    if distance(pixel, expected) > 8:
                        raise ValueError(f"{name}: screenshot texel ({col},{row}) {pixel} != {expected}")


def main():
    p = argparse.ArgumentParser(description=__doc__)
    sub = p.add_subparsers(dest="mode", required=True)
    s = sub.add_parser("step")
    s.add_argument("proof", type=Path)
    s.add_argument("step", type=int, choices=range(1,12))
    s.add_argument("pid", type=int)
    s.add_argument("--packet", type=Path)
    img = sub.add_parser("pixels")
    img.add_argument("image", type=Path)
    img.add_argument("step", type=int, choices=range(1,11))
    a = p.parse_args()
    try:
        if a.mode == "step":
            proof = json.loads(a.proof.read_text(encoding="utf-8"))
            scheduled = check_app(proof, a.step, a.pid)
            if a.step <= len(STEPS):
                if a.packet is None:
                    raise ValueError("a video step must supply the native app packet")
                verify_step(a.packet.read_bytes(), a.step)
            elif a.packet is not None:
                raise ValueError("guest exit must not publish a frame")
            print(f"Step {a.step}: exact native app proof, AVAudioEngine scheduled={scheduled}.")
        else:
            check_pixels(a.image, a.step)
            print(f"Step {a.step}: 576/576 screenshot samples.")
    except (OSError, ValueError) as exc:
        p.exit(2, f"Pad A/V validation: {exc}\n")


if __name__ == "__main__":
    main()
