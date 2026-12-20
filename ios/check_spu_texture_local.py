"""Test the screenshot checker with actual Linux BGRA frames on artificial canvases."""
import argparse
from pathlib import Path
from shutil import copyfile
from tempfile import TemporaryDirectory
from PIL import Image
from verify_spu_texture_screenshot import expected, pixels
from spu_texture_assets import MANIFEST, PACK_FILE, PPU_ELF, WORKER_ELF, require_bundle


def reject_altered_assets(out, mailbox):
    prepared = out / "spu-texture-prepared"
    pack = (prepared / PACK_FILE).read_bytes()
    worker = (prepared / WORKER_ELF).read_bytes()
    alterations = [
        (PACK_FILE, pack[:8] + pack[12:16] + pack[8:12] + pack[16:]),
        (WORKER_ELF, worker[:-1] + bytes([worker[-1] ^ 1])),
    ]
    for asset, data in alterations:
        with TemporaryDirectory() as temp:
            changed = Path(temp)
            for name in (MANIFEST, WORKER_ELF, PACK_FILE):
                if name == asset:
                    (changed / name).write_bytes(data)
                else:
                    copyfile(prepared / name, changed / name)
            try:
                require_bundle(prepared / PPU_ELF, changed, mailbox)
            except ValueError as exc:
                if str(exc).startswith(asset + ":"):
                    continue
                raise
            raise AssertionError(f"the packaged profile accepted a different {asset}")


def main(out, mailbox):
    reject_altered_assets(out, mailbox)
    prepared = out / "spu-texture-prepared"
    try:
        require_bundle(prepared / PPU_ELF, prepared, not mailbox)
    except ValueError:
        pass
    else:
        raise AssertionError("the other texture mode accepted these fixture identities")
    previous = None
    for step in range(1, 4):
        data = (out / f"spu-texture-{step-1}.bgra").read_bytes()
        assert len(data) == 256 * 144 * 4
        frame = Image.frombytes("RGBA", (256, 144), data, "raw", "BGRA")
        with Image.open(out / f"spu-texture-{step-1}.ppm") as raw:
            original = raw.convert("RGB")
        for y in range(144):
            for x in range(256):
                want = expected(step, x // 16, y // 16, mailbox)
                assert want == original.getpixel((x // 16, y // 16))
                assert frame.getpixel((x, y)) == want + (255,)
        if previous:
            changed = sum(previous.getpixel((x, y)) != original.getpixel((x, y))
                          for y in range(9) for x in range(16))
            assert changed == (0 if mailbox and step == 2 else 32)
        previous = original
        for w, h in ((390, 844), (1290, 2796), (844, 390)):
            width = int(min(w * .94, (h - 80) * 16 / 9))
            height = round(width * 9 / 16)
            im = Image.new("RGB", (w, h), (9, 11, 17))
            im.paste(frame.resize((width, height), Image.Resampling.NEAREST).convert("RGB"),
                     ((w - width) // 2, (h - height) // 2))
            png = out / f"artificial-canvas-{w}x{h}-step-{step}.png"
            im.save(png)
            pixels(png, step, mailbox)
            wrong = (1 if step == 3 else 3) if mailbox else step % 3 + 1
            try:
                pixels(png, wrong, mailbox)
            except ValueError:
                pass
            else:
                raise AssertionError("screenshot checker accepted a different frame")
    change = "0 after rejection, 32 after commit" if mailbox else "32 texels changed per pass"
    print(f"Portable only: all BGRA pixels match, {change}; 9 artificial-canvas checks passed, "
          "9 wrong-frame checks, altered assets and a different profile rejected.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--mailbox", action="store_true")
    parser.add_argument("out", type=Path)
    args = parser.parse_args()
    main(args.out, args.mailbox)
