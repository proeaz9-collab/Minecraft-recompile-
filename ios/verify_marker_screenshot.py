"""Verify captured marker pixels and proof, independent from the guest and renderer."""
import argparse
import json
from pathlib import Path
from PIL import Image
from marker_assets import digest
from verify_scene_screenshot import canvas,distance

BG=(0x16,0x2e,0x42);IDLE=(0x48,0xe6,0x71);DOWN=(0xfa,0x43,0x9c)
TIMELINE=[(7,4,False),(0,0,False),(14,7,True),(14,7,True),(14,7,False),(3,5,False)]
INPUTS=[0x8080,0,0x100ffff,0x100ffff,0xffff,0xbf40,0x8080]

def expect(step,x,y):
    sx,sy,pressed=TIMELINE[step-1]
    return (DOWN if pressed else IDLE) if sx<=x<sx+2 and sy<=y<sy+2 else BG

def verify(path,step):
    im=Image.open(path).convert('RGB')
    left,top,right,bottom=canvas(im,BG);pixels=im.load()
    for y in range(9):
        for x in range(16):
            want=expect(step,x,y)
            for dx in (.25,.75):
                for dy in (.25,.75):
                    got=pixels[int(left+(right-left)*(x+dx)/16),int(top+(bottom-top)*(y+dy)/9)]
                    if distance(got,want)>16:raise ValueError(f'step {step}, texel ({x},{y}): {got} != {want}')
    print(f'Original marker step {step}: 576/576 screenshot samples.')

def require_proof(row,step,pid,renderer):
    done=step==7
    expected={'environment':'iOS Simulator','renderer':renderer,'app_pid':pid,'step':step,
              'input':INPUTS[step-1],'result':42 if done else 0,'failure':0,'guest_open':not done,
              'scanout_valid':not done,'id':0 if done else 3,'flips':0 if done else step,
              'drains':0 if done else 2*step,'clears':0 if done else 2*step,
              'clear_pixels':0 if done else 148*step,'queue_get':0 if done else 4096+144*step,
              'flip_pending':False,'flip_status_reads':0 if done else 2*step-1,
              'flip_status_resets':0 if done else step,'palette_bytes':12}
    for key,val in expected.items():
        if row.get(key)!=val:raise ValueError(f'step {step}, proof {key}: {row.get(key)} != {val}')

def require_manifest(path,elf,palette):
    info=json.loads(Path(path).read_text())
    if (info.get('profile')!='original-psl1ght-marker' or
        info.get('input_elf_sha256')!=digest(Path(elf).read_bytes()) or
        info.get('palette_sha256')!=digest(Path(palette).read_bytes()) or
        info.get('palette_bytes')!=12 or Path(palette).stat().st_size!=12):
        raise ValueError('marker package provenance does not match the tested ELF and palette')

def main():
    p=argparse.ArgumentParser(description=__doc__)
    sub=p.add_subparsers(dest='mode',required=True)
    png=sub.add_parser('pixels');png.add_argument('png');png.add_argument('step',type=int,choices=range(1,7))
    proof=sub.add_parser('proof');proof.add_argument('json');proof.add_argument('step',type=int,choices=range(1,8))
    proof.add_argument('pid',type=int);proof.add_argument('renderer',choices=('Metal','UIKit'))
    meta=sub.add_parser('manifest');meta.add_argument('json');meta.add_argument('elf');meta.add_argument('palette')
    a=p.parse_args()
    if a.mode=='pixels':verify(a.png,a.step)
    elif a.mode=='proof':require_proof(json.loads(Path(a.json).read_text()),a.step,a.pid,a.renderer)
    else:require_manifest(a.json,a.elf,a.palette)

if __name__=='__main__':main()
