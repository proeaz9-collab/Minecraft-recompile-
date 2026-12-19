"""Confirm Metal Simulator frames using independent CPU pixel expectations."""
import argparse
from pathlib import Path
from PIL import Image, ImageDraw
from make_scene_demo import CLEAR, HEIGHT, WIDTH, mesh


def rgb(argb):
    return ((argb>>16)&255,(argb>>8)&255,argb&255)


def distance(a,b):
    return max(abs(v-w) for v,w in zip(a,b))


def reference(shift):
    expected=Image.new("RGB",(WIDTH,HEIGHT),rgb(CLEAR))
    draw=ImageDraw.Draw(expected)
    vertices=mesh(shift)
    for off in range(0,len(vertices),3):
        triangle=vertices[off:off+3]
        draw.polygon([(x,y) for x,y,_ in triangle],fill=rgb(triangle[0][2]))
    return expected


def canvas(im,sky=None):
    sky=rgb(CLEAR) if sky is None else sky
    px=im.load()
    step=max(1,min(im.size)//340)
    rows,cols=[],[]
    for y in range(0,im.height,step):
        found=[x for x in range(0,im.width,step) if distance(px[x,y],sky)<=5]
        if len(found)*step>=im.width*.16:
            cols.extend((found[0],found[-1]));rows.append(y)
    if not rows or rows[0]==rows[-1]:raise ValueError("Metal scene canvas sky not found")
    x0,x1=min(cols),max(cols);y0,y1=rows[0],rows[-1]
    if not 1.66<(x1-x0)/(y1-y0)<1.90:raise ValueError("unexpected Metal scene canvas aspect ratio")
    for y in (y0+3*step,y1-3*step):
        while x0>0 and distance(px[x0-1,y],sky)<=5:x0-=1
        while x1+1<im.width and distance(px[x1+1,y],sky)<=5:x1+=1
    col=x0+2
    while y0>0 and distance(px[col,y0-1],sky)<=5:y0-=1
    while y1+1<im.height and distance(px[col,y1+1],sky)<=5:y1+=1
    return x0,y0,x1+1,y1+1


def check(path,shift):
    im=Image.open(path).convert("RGB")
    exp=reference(shift).load()
    other=reference(0 if shift else 15).load()
    x0,y0,x1,y1=canvas(im)
    px=im.load()
    scores=[0,0];totals=[0,0];colors=set()
    for y in range(2,HEIGHT-2):
        for x in range(2,WIDTH-2):
            e=exp[x,y]
            offsets=((2,0),(-2,0),(0,2),(0,-2))
            if e==rgb(CLEAR) or any(exp[x+dx,y+dy]!=e for dx,dy in offsets):continue
            color=px[int(x0+(x+.5)*(x1-x0)/WIDTH),int(y0+(y+.5)*(y1-y0)/HEIGHT)]
            okay=distance(color,e)<=19
            scores[0]+=okay;totals[0]+=1
            if okay:colors.add(e)
            diff=other[x,y]
            if distance(diff,e)>30 and all(other[x+dx,y+dy]==diff for dx,dy in offsets):
                scores[1]+=okay;totals[1]+=1
    if totals[0]<1000 or totals[1]<100 or len(colors)<10:
        raise ValueError(f"insufficient independent scene landmarks ({totals}, {len(colors)} colors)")
    shape,camera=(a/b for a,b in zip(scores,totals))
    if shape<.88 or camera<.80:raise ValueError(f"scene shape {shape:.1%}, camera-sensitive pixels {camera:.1%}")
    print(f"scene {path.name}: {totals[0]} geometry samples ({shape:.1%}), "
          f"{totals[1]} camera-sensitive samples ({camera:.1%}), {len(colors)} colors")


if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("image",type=Path)
    p.add_argument("pan",type=int,choices=[0,15])
    args=p.parse_args()
    try:check(args.image,args.pan)
    except (ValueError,OSError) as exc:p.exit(2,f"Scene verification failed: {exc}\n")
