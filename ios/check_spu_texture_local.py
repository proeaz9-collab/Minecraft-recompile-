"""Test the screenshot checker with actual Linux BGRA frames on artificial canvases."""
import sys
from pathlib import Path
from PIL import Image
from verify_spu_texture_screenshot import expected, pixels


def main(out):
    previous = None
    for step in range(1, 4):
        data = (out / f"spu-texture-{step-1}.bgra").read_bytes()
        assert len(data) == 256 * 144 * 4
        frame = Image.frombytes("RGBA", (256, 144), data, "raw", "BGRA")
        with Image.open(out / f"spu-texture-{step-1}.ppm") as raw:
            original = raw.convert("RGB")
        for y in range(144):
            for x in range(256):
                want = expected(step, x // 16, y // 16)
                assert want == original.getpixel((x // 16, y // 16))
                assert frame.getpixel((x, y)) == want + (255,)
        if previous:
            assert sum(previous.getpixel((x, y)) != original.getpixel((x, y)) for y in range(9) for x in range(16)) == 32
        previous = original
        for w, h in ((390, 844), (1290, 2796), (844, 390)):
            width = int(min(w * .94, (h - 80) * 16 / 9))
            height = round(width * 9 / 16)
            im = Image.new("RGB", (w, h), (9, 11, 17))
            im.paste(frame.resize((width, height), Image.Resampling.NEAREST).convert("RGB"),
                     ((w - width) // 2, (h - height) // 2))
            png = out / f"artificial-canvas-{w}x{h}-step-{step}.png"
            im.save(png)
            pixels(png, step)
            try:
                pixels(png, step % 3 + 1)
            except ValueError:
                pass
            else:
                raise AssertionError("screenshot checker accepted a different frame")
    print("Portable only: all BGRA pixels match, 32 texels changed per pass; "
          "9 artificial-canvas checks passed and 9 wrong-frame checks rejected.")


if __name__ == "__main__":
    main(Path(sys.argv[1]))
