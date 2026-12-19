"""Independent original PPU program: same two overlapping triangles, only depth changes."""
import argparse,struct
from pathlib import Path
from make_scene_demo import fixture,d,x,li,CLEAR

def program(corrupt=False,bad_state=None):
    # Same clockwise XY and draw order, crossing normalized Z planes. Red
    # is nearer than cyan only on the left side. No host-generated geometry.
    v=((32,24,.125),(224,24,.875),(128,122,.5))
    rw=bytearray(1040)
    for i in range(6):
        xx,yy,z=v[i%3]
        struct.pack_into('>fffI',rw,512+16*i,xx,yy,z if i<3 else (float('nan') if corrupt and i==5 else .5),
                         0xe56d46ff if i<3 else 0x43bddeff)
    words=[0x81d90,CLEAR,0xf0,0x41740,0x1032,0x41680,0x80010200,0x4174c,0x1044,0x4168c,0x8001020c,
           0xc0a6c,0x201,1,None,0x41808,5,0x41814,5<<24,0x41808,0]
    if bad_state:words[{"func":12,"write":13,"enable":14}[bad_state]]=0x207 if bad_state=="func" else 2
    n=len(words)*4;sc=0x44000002
    body=[d(15,8,0,2),d(14,26,8,1024),d(14,3,26,0),d(14,4,8,0),li(5,1024),d(15,6,0,1),
          li(11,0x4847),sc,d(15,28,0,1),d(14,27,28,0)]
    loop=len(body)
    body += [d(32,3,26,4),x(0,3,27,0),0x4c820020,x(25,28,27,40),d(11,0,25,2*n),0x40820010,
             d(15,24,0,0x2001),d(36,24,8,n*2),li(25,0),x(24,8,25,266),
             li(11,0x4840),sc,d(28,3,20,128),li(7,7),x(20,20,7,536)]
    for off,w in enumerate(words):
        if w is None:body.append(d(36,20,24,off*4))
        else:body += [d(15,6,0,w>>16),d(24,6,6,w),d(36,6,24,off*4)]
    body += [x(27,28,25,266),d(14,27,27,n),0x7c0004ac,d(36,27,26,0),
             d(32,3,8,1036),d(14,3,3,1),d(36,3,8,1036),li(11,0x4845),sc]
    body.append(0x48000000|(4*(loop-len(body))&0x03fffffc))
    return fixture(body,rw)
if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('elf',type=Path);p.add_argument('--corrupt',action='store_true')
    p.add_argument('--bad-state',choices=['func','write','enable'])
    a=p.parse_args();a.elf.write_bytes(program(a.corrupt,a.bad_state))
