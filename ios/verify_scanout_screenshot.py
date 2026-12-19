"""Check every guest texel's interior in the actual Metal drawable screenshot."""
import argparse
from PIL import Image
from verify_scene_screenshot import canvas,distance

def verify(path,display):
    im=Image.open(path).convert('RGB')
    l,t,r,b=canvas(im);pixels=im.load();hits=0
    for y in range(9):
        for x in range(16):
            want=(28,51,82)
            if 0<x<15 and 0<y<8:
                if display==2:want=(237,101,69) if (x+y)%2 else (93,221,170)
                else:want=(67,94,229) if x<8 else (249,198,73)
            for dx,dy in ((.3,.3),(.7,.3),(.3,.7),(.7,.7)):
                got=pixels[int(l+(r-l)*(x+dx)/16),int(t+(b-t)*(y+dy)/9)]
                if distance(got,want)>16:raise ValueError(f'buffer {display} texel {x},{y}: {got} != {want}')
                hits+=1
    print(f'Guest local buffer {display}: {hits}/576 screenshot samples across all 144 texels.')
if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('png');p.add_argument('id',type=int,choices=[2,5])
    a=p.parse_args();verify(a.png,a.id)
