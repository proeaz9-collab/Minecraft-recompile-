"""Check every guest texel in a captured drawable against a flip-indexed oracle."""
import argparse
from PIL import Image
from verify_scene_screenshot import canvas,distance

SKY=(28,51,82); HOT=(235,23,80); CHANGED=(18,202,136)

def raw_buffer(slot,x,y):
    if not (0<x<15 and 0<y<8):
        return SKY
    if slot==2:
        return (237,101,69) if (x+y)%2 else (93,221,170)
    return (67,94,229) if x<8 else (249,198,73)

def pass_b(flip,x,y):
    color=raw_buffer(5,x,y)
    if flip>=3 and 3<=x<13 and 2<=y<7:
        color=(182,86,219)
    if flip>=4 and 5<=x<8 and 3<=y<7:
        color=(240,128,48) if x+y<10 else (104,210,112)
    if flip>=5 and 2<=x<10 and 2<=y<6:
        u=(9-x)//2;v=y-2
        color=HOT if flip>=6 and (u,v)==(2,1) else (48+48*u,48+48*v,16+7*u+14*v)
    if flip==8 and (x,y)==(5,3):
        color=CHANGED
    return color

def expect(flip,x,y):
    if not 1<=flip<=8 or not (0<=x<16 and 0<=y<9):
        raise ValueError('invalid scanout coordinate or flip')
    if flip==1:
        return raw_buffer(2,x,y)
    if flip<=6:
        return pass_b(flip,x,y)
    if not (2<=x<10 and 2<=y<6):
        return raw_buffer(2,x,y)
    # Pixel-centre sample of the entire 16x9 surface into an 8x4 area,
    # horizontally reflected. Integer math is independent of the raster code.
    i,j=x-2,y-2
    sx=((2*(8-i)-1)*16)//(2*8)
    sy=(2*j+1)*9//8
    return pass_b(flip,sx,sy)

def verify(path,flip):
    im=Image.open(path).convert('RGB')
    l,t,r,b=canvas(im);pixels=im.load();hits=0
    for y in range(9):
        for x in range(16):
            want=expect(flip,x,y)
            for dx,dy in ((.3,.3),(.7,.3),(.3,.7),(.7,.7)):
                got=pixels[int(l+(r-l)*(x+dx)/16),int(t+(b-t)*(y+dy)/9)]
                if distance(got,want)>16:raise ValueError(f'flip {flip} texel {x},{y}: {got} != {want}')
                hits+=1
    print(f'Original guest flip {flip}: {hits}/576 screenshot samples across all 144 texels.')

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('png'); mode=p.add_mutually_exclusive_group(required=True)
    mode.add_argument('id',nargs='?',type=int,choices=[2,5],help='legacy: initial display 2 or 5')
    mode.add_argument('--flip',type=int,choices=range(1,9))
    a=p.parse_args();verify(a.png,a.flip if a.flip else {2:1,5:2}[a.id])
