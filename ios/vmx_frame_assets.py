"""Prepare the original VMX display ELF, immutable RGBA resource and identity."""
import argparse
import hashlib
import json
from pathlib import Path

from scanout_assets import read_guest

ELF = "vmx-frame.elf"
RESOURCE = "vmx-frame.rgba"
MANIFEST = "vmx-frame-manifest.json"
PROFILE = "original-psl1ght-vmx-frame"
SKY = (28, 51, 82)
SIZE = 64


def read_rgba(path):
    with path.open("rb") as source:
        data = source.read(SIZE + 1)
    if len(data) != SIZE:
        raise ValueError("expected exactly two original pairs of four RGBA pixels")
    return data


def identity(elf, rgba):
    return {"profile": PROFILE, "guest_sha256": hashlib.sha256(elf).hexdigest(),
            "asset_sha256": hashlib.sha256(rgba).hexdigest(),
            "asset_bytes": len(rgba), "frame_width": 16, "frame_height": 9}


def expected_argb(raw):
    """Independent scalar layout and per-channel saturation/round-up oracle."""
    rows = []
    for offset in (0,16):
        a,b=raw[offset:offset+16],raw[offset+32:offset+48]
        rows.append([x if i%4==3 else (min(x+y,255)+max(x-y,0)+1)//2
                     for i,(x,y) in enumerate(zip(a,b))])
    out = bytearray()
    for y in range(9):
        for x in range(16):
            if 0<x<15 and 0<y<8:
                i=(x%4)*4
                r,g,b,a=rows[(y//2+x//4)%2][i:i+4]
                out.extend((a,r,g,b))
            else:
                out.extend((255,*SKY))
    return out


def check_bundle(bundle, source):
    elf = read_guest(source/ELF)
    expected = read_rgba(source/RESOURCE)
    actual = read_rgba(bundle/RESOURCE)
    manifest = json.loads((bundle/MANIFEST).read_text(encoding="utf-8"))
    if actual != expected or manifest != identity(elf, actual):
        raise ValueError("bundle resource or identity does not match the original inputs")
    if (bundle/ELF).exists():
        raise ValueError("the app must not contain the untranslated PowerPC ELF")
    return actual


def main():
    p=argparse.ArgumentParser(description=__doc__)
    sub=p.add_subparsers(dest="mode",required=True)
    prep=sub.add_parser("prepare")
    prep.add_argument("input",type=Path)
    prep.add_argument("staging",type=Path)
    prep.add_argument("bundle",type=Path)
    check=sub.add_parser("verify")
    check.add_argument("input",type=Path)
    check.add_argument("bundle",type=Path)
    check.add_argument("--frame",type=Path)
    check.add_argument("--screenshot",type=Path)
    a=p.parse_args()
    try:
        if a.mode=="prepare":
            elf,rgba=read_guest(a.input/ELF),read_rgba(a.input/RESOURCE)
            (a.staging/ELF).write_bytes(elf)
            (a.bundle/RESOURCE).write_bytes(rgba)
            (a.bundle/MANIFEST).write_text(json.dumps(identity(elf,rgba),indent=2)+"\n",encoding="utf-8")
            return
        raw=check_bundle(a.bundle,a.input)
        expected=expected_argb(raw)
        if a.frame:
            with a.frame.open("rb") as image:
                if image.read(len(expected)+1)!=expected:
                    raise ValueError("portable frame does not match the independent RGBA oracle")
            print("Verified exact ARGB for all 144 output pixels.")
        if a.screenshot:
            from PIL import Image
            from verify_scene_screenshot import canvas,distance
            image=Image.open(a.screenshot).convert("RGB")
            left,top,right,bottom=canvas(image,SKY)
            for i in range(16*9):
                x,y=i%16,i//16
                want=tuple(expected[4*i+1:4*i+4])
                for dx,dy in ((.3,.3),(.3,.7),(.7,.3),(.7,.7)):
                    got=image.getpixel((int(left+(right-left)*(x+dx)/16),
                                        int(top+(bottom-top)*(y+dy)/9)))
                    if distance(got,want)>16:
                        raise ValueError(f"VMX frame texel {x},{y}: {got} != {want}")
            print("Verified all 576 sampled RGB values against the original input.")
    except (KeyError,OSError,ValueError) as exc:
        p.exit(2,f"VMX frame: {exc}\n")


if __name__=="__main__":
    main()
