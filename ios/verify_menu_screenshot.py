"""Validate actual simulator screenshots against the shared portable menu's pixels."""
import argparse
from pathlib import Path
from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
BACKGROUND = (16, 25, 39)


def near(a, b, tolerance):
    return max(abs(x-y) for x, y in zip(a, b)) <= tolerance


def panel(im):
    """Find the large dark menu rectangle without assuming device resolution."""
    # Crop at a sufficiently high scale to locate the panel, not individual glyphs.
    step = max(1, min(im.size)//320)
    px = im.load()
    rows, cols = [], []
    for y in range(0, im.height, step):
        hits = [x for x in range(0, im.width, step) if near(px[x,y], BACKGROUND, 5)]
        if len(hits)*step >= im.width*.24:
            rows.append(y)
            cols.extend((hits[0],hits[-1]))
    if not rows or min(cols)==max(cols) or rows[0]==rows[-1]:
        raise ValueError("homebrew menu panel not found")
    x0,x1=min(cols),max(cols)
    y0,y1=rows[0],rows[-1]
    if not 1.83 < (x1-x0)/(y1-y0) < 2.26:
        raise ValueError(f"expected ~2:1 panel, got {x1-x0}x{y1-y0}")
    # Locate the exact panel limits near the sampled bounds at background-only borders.
    # The dark pixel at x=0 or x=255 is not covered by menu content.
    for probe in (y0+5*step, y1-5*step):
        while x0>0 and near(px[x0-1,probe],BACKGROUND,5):x0-=1
        while x1+1<im.width and near(px[x1+1,probe],BACKGROUND,5):x1+=1
    col=x0+max(1,(x1-x0)//64)
    while y0>0 and near(px[col,y0-1],BACKGROUND,5):y0-=1
    while y1+1<im.height and near(px[col,y1+1],BACKGROUND,5):y1+=1
    return x0,y0,x1+1,y1+1


def check(source, mode):
    raw = Image.open(source).convert("RGB")
    expected = Image.open(ROOT/"docs"/("homebrew-menu.png" if mode=="initial" else "homebrew-run-probe.png")).convert("RGB")
    other = Image.open(ROOT/"docs"/("homebrew-run-probe.png" if mode=="initial" else "homebrew-menu.png")).convert("RGB")
    x0,y0,x1,y1=panel(raw)
    def sample(x,y):
        return raw.getpixel((int(x0+(x+.5)*(x1-x0)/256),int(y0+(y-17+.5)*(y1-y0)/127)))
    title = [(x,y) for y in range(23,37) for x in range(14,158)
             if expected.getpixel((x,y)) != BACKGROUND]
    status = [(x,y) for y in range(118,125) for x in range(14,140)
              if expected.getpixel((x,y)) != other.getpixel((x,y))]
    for label, coordinates in [("title",title),("state marker",status)]:
        hits=sum(near(sample(x,y),expected.getpixel((x,y)),40) for x,y in coordinates)
        score=hits/len(coordinates)
        if score < .80:
            raise ValueError(f"{mode}: {label} did not match ({score:.1%})")
        print(f"{mode}: {label} matched {score:.1%}; panel {x1-x0}x{y1-y0}")


if __name__ == "__main__":
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("screenshot",type=Path)
    p.add_argument("state",choices=["initial","probe"])
    args=p.parse_args()
    try:check(args.screenshot,args.state)
    except (OSError,ValueError) as exc:p.exit(2,f"Simulator screenshot verification failed: {exc}\n")
