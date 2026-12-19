"""Verify two triangles with identical XY/order whose depth planes cross."""
import argparse
from pathlib import Path
from PIL import Image
from verify_scene_screenshot import canvas,distance

def verify(path,enabled):
    im=Image.open(path).convert('RGB');left,top,right,bottom=canvas(im);pixels=im.load()
    # Test stable interior samples far from silhouette and plane intersection.
    # First/red Z grows left to right across x=128, second/cyan Z is constant.
    for low,high,want in [(74,106,(229,109,70) if enabled else (67,189,222)),(150,182,(67,189,222))]:
        tests=[(x,y) for x in range(low,high,2) for y in range(37,57,2)]
        hits=sum(distance(pixels[int(left+(right-left)*(x+.5)/256),int(top+(bottom-top)*(y+.5)/144)],want)<12 for x,y in tests)
        if hits<len(tests)*.98:raise ValueError(f'depth={enabled}, x=[{low},{high}): {hits}/{len(tests)}')
        print(f'depth={enabled}, x=[{low},{high}): {hits}/{len(tests)}')
if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('png',type=Path);p.add_argument('enabled',type=int,choices=[0,1])
    a=p.parse_args();verify(a.png,bool(a.enabled))
