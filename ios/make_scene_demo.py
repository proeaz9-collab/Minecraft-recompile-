"""Build Cell Valley, an original PowerPC homebrew that emits colored triangles."""
import argparse
import math
from pathlib import Path
import struct
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "examples"))
from make_demo import fixture
from scene_imports import tables,sectioned

PALETTE = {
    "sun":0xfff9cd83, "far":0xff5e5382, "farbright":0xff886e96,
    "mid":0xff3d5476, "snow":0xffa4b3c4, "grass":0xff427f79,
    "copper":0xffa86855, "slope":0xff275356, "water":0xff43afbf,
    "wake":0xff9de2d3, "stone":0xff813f75, "light":0xffe59892,
    "shadow":0xff542c58, "tree":0xff345866, "leaves":0xff75a788,
    "near":0xff23495a,
}
CLEAR=0xff1c3352
WIDTH, HEIGHT=256,144

def mesh(shift=0):
    vertices=[]
    def triangle(color,a,b,c):
        vertices.extend((x+shift,y,PALETTE[color]) for x,y in (a,b,c))
    def quad(color,a,b,c,d):
        triangle(color,a,b,c); triangle(color,a,c,d)
    def poly(color,*pts):
        for i in range(1,len(pts)-1):triangle(color,pts[0],pts[i],pts[i+1])
    def island(x,y,w,d,h):
        top=(x,y-d); right=(x+w,y); bottom=(x,y+d); left=(x-w,y)
        quad("stone",top,right,bottom,left)
        quad("light",left,bottom,(x,y+d+h),(x-w,y+h))
        quad("shadow",bottom,right,(x+w,y+h),(x,y+d+h))
    # Sun and overlapping mountain silhouettes.
    disc=[(round(179+22*math.cos(i*math.pi/6)),round(34+22*math.sin(i*math.pi/6))) for i in range(12)]
    for i in range(len(disc)):triangle("sun",(179,34),disc[i],disc[(i+1)%len(disc)])
    triangle("farbright",(18,86),(72,39),(115,90))
    triangle("far",(26,91),(94,47),(139,92))
    triangle("far",(95,91),(151,38),(207,92))
    triangle("farbright",(137,91),(194,53),(236,91))
    triangle("mid",(19,104),(59,61),(103,104))
    triangle("mid",(68,103),(124,51),(173,103))
    triangle("mid",(137,103),(166,69),(224,103))
    triangle("snow",(110,65),(124,51),(140,67))
    # Valley plane, river bend and contrasting shoreline.
    quad("slope",(20,96),(234,95),(231,139),(22,139))
    poly("grass",(26,92),(104,84),(125,89),(130,97),(94,107),(25,130))
    poly("grass",(158,88),(233,92),(236,136),(170,134),(158,113),(143,100))
    quad("water",(122,89),(158,89),(146,104),(100,121))
    quad("water",(146,104),(100,121),(124,139),(174,137))
    triangle("water",(146,104),(174,137),(186,130))
    triangle("wake",(107,122),(157,112),(126,125))
    triangle("wake",(138,130),(175,125),(154,132))
    # A three-layer floating stone form and two little trees.
    island(76,82,26,8,12)
    island(76,66,20,7,15)
    island(76,55,12,4,10)
    for x,y in ((39,116),(203,114),(215,125)):
        quad("copper",(x-1,y-8),(x+2,y-8),(x+2,y+2),(x-1,y+2))
        triangle("tree",(x-8,y-4),(x,y-26),(x+9,y-4))
        triangle("leaves",(x-8,y-4),(x,y-26),(x+1,y-5))
    triangle("near",(24,139),(47,123),(68,139))
    triangle("near",(184,139),(201,126),(227,139))
    return vertices

def d(op,t,a,i):return op<<26|t<<21|a<<16|(i&65535)
def x(t,a,b,xo):return 31<<26|t<<21|a<<16|b<<11|xo<<1
def li(t,i):return d(14,t,0,i)

def indexed_geometry(vertices):
    # Deterministic unique table, deliberately not traversal order. Shared
    # (x,y,color) tuples can genuinely reuse transformed vertex attributes.
    unique=sorted(set(vertices)); lookup={v:i for i,v in enumerate(unique)}
    return unique,[lookup[v] for v in vertices]

def scene_asset(corrupt=False,indexed=False):
    vertices=mesh()
    if indexed:
        unique,indices=indexed_geometry(vertices)
        if corrupt:indices[-1]=65535
        packed=struct.pack(">IHH",0x48424958,len(unique),len(indices))
        packed+=b"".join(struct.pack(">III",*v) for v in unique)
        packed+=struct.pack(">"+str(len(indices))+"H",*indices)
        return packed+bytes(-len(packed)%4)+struct.pack(">I",0x4842454e)
    packet=struct.pack(">II",0x48425343,len(vertices))
    packet+=b"".join(struct.pack(">III",vx,vy,c) for vx,vy,c in vertices)
    packet+=struct.pack(">I",0 if corrupt else 0x4842454e)
    return packet

def program(corrupt=False,streaming=False,external=False,fifo=False,opd32=False,imports=False,pad=False,queue=False,arrays=False,indexed=False,bad_index_window=False,public_gcm=False):
    vertices=mesh()
    packet=scene_asset(corrupt,indexed)
    if bad_index_window and not indexed:raise ValueError("bad index window requires indexed fixture")
    if public_gcm and not (indexed and pad and imports and not bad_index_window):raise ValueError("public GCM demo needs ordinary indexed/imported profile")
    if indexed and not arrays:raise ValueError("indexed fixture requires arrays")
    vertex_count=len(indexed_geometry(vertices)[0]) if indexed else len(vertices)
    clear=struct.pack(">III",0x00081d90,CLEAR,0xf0)
    sc=0x44000002
    if imports and not external:raise ValueError('import demo needs its separate asset')
    if pad and not imports:raise ValueError('pad demo needs module imports')
    if queue and not (fifo and external and streaming):raise ValueError("queue profile needs FIFO + streaming + external mesh")
    if arrays and not queue:raise ValueError("array draw must use the guest IO queue")
    table=None
    body=[
        # Allocate a 64 KiB guest page using the stock sys_memory_allocate ABI.
        # [sp+64] holds the returned 32-bit address. Stop on any guest error.
        d(15,3,0,16 if public_gcm else 1),li(4,0x400 if public_gcm else 0x200),d(14,5,1,64),li(11,348),sc,
        d(11,0,3,0),0x4c820020, # bnelr
        d(32,8,1,64),d(15,10,0,2),
    ]
    if public_gcm:body += [d(36,8,1,88),d(14,8,8,4096),d(36,8,1,64)]
    clear_off=len(packet)
    source=10
    data=packet+clear
    if external:
        # Only the path and clear command are linked into this ELF. Mesh bytes
        # must arrive from the bundle through the guest read-only file ABI.
        data=clear+b"/app_home/cell-valley.mesh\0"
        clear_off=0
        if imports:data,slots,table=tables(data,pad,public_gcm)
        def call(n):
            if not imports:return [li(11,n),sc]
            off=slots[n]
            # Invoke the loader-bound descriptor through its import slot.
            # Save/restore caller LR and TOC; BL via CTR returns to the next word.
            return [x(22,8,0,339),d(14,23,2,0),d(32,12,10,off),d(32,0,12,0),
                    d(32,2,12,4),x(0,9,0,467),0x4e800421,d(14,2,23,0),x(22,8,0,467)]
        # Keep the immutable mesh at heap+0x6000; the draw buffer remains at heap+0.
        # Open arguments occupy r3..r8, so recover the heap base after open.
        check=[d(11,0,3,0),0x4c820020]
        body += [d(14,3,10,len(clear)),li(4,0),d(14,5,1,72),li(6,0),li(7,0),li(8,0),
                 *call(801),*check,d(32,8,1,64),d(14,14,8,0x6000),
                 d(32,3,1,72),d(14,4,14,0),li(5,len(packet)),d(14,6,1,80),*call(802),*check,
                 d(58,3,1,80),d(11,0,3,len(packet)),0x4c820020,
                 d(32,3,1,72),*call(804),*check]
        source=14
        if indexed:
            # Check the original indexed mesh header, counts and tail in PPU
            # code. Copy its big-endian indices once into the mapped IO window.
            body += [li(3,-1),d(32,6,source,0),d(15,7,0,0x4842),d(24,7,7,0x4958),x(0,6,7,0),0x4c820020,
                     d(40,6,source,4),d(11,0,6,vertex_count),0x4c820020,
                     d(40,6,source,6),d(11,0,6,len(vertices)),0x4c820020,
                     d(32,6,source,len(packet)-4),d(15,7,0,0x4842),d(24,7,7,0x454e),x(0,6,7,0),0x4c820020,
                     d(14,12,8,0x1c00),d(14,5,source,8+12*vertex_count),li(7,len(vertices)),x(7,9,0,467)]
            loop=len(body)
            body += [d(40,6,5,0),d(10,0,6,vertex_count),0x4c800020,d(44,6,12,0),d(14,5,5,2),d(14,12,12,2)]
            body.append(0x42000000|(4*(loop-len(body))&0xfffc))
    if pad:body += [li(3,1),*call('init'),*check]
    if queue:
        # Fixed setup only: register our guest RAM ring and a control record.
        # IO base 0x10000 is not the PPU effective address in r8.
        if arrays:
            # Ordinary method words, offsets into the mapped guest main-memory
            # aperture. Offset 0x11000 is the start of the guest-written vertices.
            cmds=[0x41740,0xc22,0x41680,0x80011000,0x4174c,0xc44,0x4168c,0x80011008,
                  0x400c1714,0,0,0,0x41808,5,0x41814,(len(vertices)-1)<<24,0x41808,1 if corrupt else 0]
            if indexed:
                cmds=cmds[:12]+[0x8181c,0x11ffc if bad_index_window else 0x11c00,0x11,0x41808,5,0x41824,(len(vertices)-1)<<24,0x41808,0]
                assert 0x1000+12*vertex_count<=0x1c00 and 0x1c00+2*len(vertices)<=8192
            frame_bytes=12+4*len(cmds)
            assert 0x1000+12*len(vertices)<=8192 and frame_bytes*2+4<0x1000
        else:frame_bytes=12+16+16*len(vertices)
        assert frame_bytes*2+4<8192
        if public_gcm:
            body += [d(14,3,1,96),d(15,4,0,4),d(15,5,0,16),d(32,6,1,88),*call('gcm_init'),*check,
                     *call('control'),d(14,26,3,0),d(32,31,1,96),d(32,3,31,8),x(0,3,8,0),0x4c820020]
            for off,reg in [(0,28),(0x1000,29),(0x1c00,30)]:
                body += [d(14,3,8,off),d(14,4,1,104),*call('offset'),*check,d(32,reg,1,104)]
            body += [d(25,29,29,0x8000),d(14,27,28,0)]
            cmds[3]='position';cmds[7]='color';cmds[13]='indices'
        else:body += [d(14,26,8,0x5000),d(14,3,26,0),d(14,4,8,0),li(5,8192),d(15,6,0,1),
                 li(11,0x4847),sc,d(11,0,3,0),0x4c820020,d(15,28,0,1),d(14,27,28,0)]
    frame_pc=len(body)
    if pad:
        # The report stays in guest memory across frames. len==0 leaves the
        # previous button fields intact; left-stick X is button[6], a BE u16.
        body += [li(3,0),d(14,4,8,0x4800),*call('poll'),*check,d(40,9,8,0x4810)]
    else:body += [li(11,0x4840),sc,d(28,3,9,255)]
    body += [li(7,4),x(9,9,7,539)] # shift = unsigned X >> 4
    if fifo:
        def method(reg,offset):return [d(15,reg,0,4),d(24,reg,reg,offset)] # (count=1)<<18 | offset
        # Build actual method headers and packed arguments in writable guest
        # memory, using asset geometry (not a pre-recorded GPU trace).
        dest=8
        if queue:
            # Require consumer GET == our previous PUT. On the third
            # frame the producer places an explicit RSX old jump at the
            # current GET before recycling the first half of guest RAM.
            body += [d(32,3,26,4),x(0,3,27,0),0x4c820020,x(25,28,27,40),
                     d(11,0,25,frame_bytes*2),0x40820010,
                     d(25,28,24,0x2000),d(36,24,8,frame_bytes*2),li(25,0),
                     x(24,8,25,266)]
            for k in (0,4,8):body += [d(32,6,10,clear_off+k),d(36,6,24,k)]
            body += [d(14,24,24,12)]
            dest=24
        if arrays:
            # Translate the original mesh into an interleaved F32x2/U8x4 array.
            # PPU does camera transform + int->float; GPU consumer only fetches it.
            body += [d(14,12,8,0x1000),d(14,5,source,8),li(7,vertex_count),x(7,9,0,467)]
            loop=len(body)
            body += [d(32,6,5,0),x(6,6,9,266),d(62,6,8,0x3000),d(50,0,8,0x3000),
                     0xfc00069c,d(52,0,12,0), # fcfid f0,f0; stfs x
                     d(32,6,5,4),d(62,6,8,0x3000),d(50,0,8,0x3000),0xfc00069c,d(52,0,12,4),
                     d(32,6,5,8),21<<26|6<<21|6<<16|8<<11|31<<1, # rotate ARGB -> RGBA
                     d(36,6,12,8),d(14,12,12,12),d(14,5,5,12)]
            body.append(0x42000000|(4*(loop-len(body))&0xfffc))
            for j,word in enumerate(cmds):
                if word=='position':body.append(d(36,29,dest,j*4))
                elif word=='color':body += [d(14,6,29,8),d(36,6,dest,j*4)]
                elif word=='indices':body.append(d(36,30,dest,j*4))
                else:body += [d(15,6,0,word>>16),d(24,6,6,word),d(36,6,dest,j*4)]
        else:
            body += [*method(15,0x1808),*method(16,0x194c),*method(17,0x1900),
                     d(36,15,dest,0),li(6,5),d(36,6,dest,4),d(14,12,dest,8),d(14,5,source,8),
                     li(7,len(vertices)),x(7,9,0,467)]
            loop=len(body)
            body += [d(36,16,12,0),d(32,6,5,8),d(36,6,12,4),
                     d(34,6,5,9),d(38,6,12,7),d(34,6,5,11),d(38,6,12,5), # ARGB -> AABBGGRR
                     d(36,17,12,8),d(32,6,5,4),d(44,6,12,12),          # signed 16-bit y, then x
                     d(32,6,5,0),x(6,6,9,266),d(44,6,12,14),
                     d(14,12,12,16),d(14,5,5,12)]
            body.append(0x42000000|(4*(loop-len(body))&0xfffc))
            body += [d(36,15,12,0),li(6,1 if corrupt else 0),d(36,6,12,4)]
            draw_size,submit=16+16*len(vertices),0x4846
    else:
        body += [
        d(14,12,8,0),d(14,5,source,0),
        # Copy the original triangle packet to the new mapping as guest words.
        li(7,len(packet)//4),x(7,9,0,467),
        d(32,6,5,0),d(36,6,12,0),d(14,5,5,4),d(14,12,12,4),0x4200fff0,
        d(14,12,8,8),li(7,len(vertices)),x(7,9,0,467),
        d(32,6,12,0),x(6,6,9,266),d(36,6,12,0),d(14,12,12,12),0x4200fff0,
        ]
        draw_size,submit=len(packet),0x4844
    if queue:
        # Producer publishes the new IO offset with an ordinary stw. It
        # never passes the host an address/length of a completed draw.
        if public_gcm:body += [x(6,8,25,266),d(14,6,6,frame_bytes),d(36,6,31,8)]
        body += [x(27,28,25,266),d(14,27,27,frame_bytes),0x7c0004ac,d(36,27,26,0)]
        if public_gcm:body += [*call('control'),d(32,3,26,4),x(0,3,27,0),0x4c820020]
    else:body += [d(14,3,10,clear_off),li(4,len(clear)),li(11,0x4841),sc,
             d(14,3,8,0),li(4,draw_size),li(11,submit),sc]
    if streaming:
        # Sequence number lives in the allocated page, outside the draw packet.
        body += [d(32,3,8,0x4000),d(14,3,3,1),d(36,3,8,0x4000),li(11,0x4845),sc]
        body.append(0x48000000 | (4*(frame_pc-len(body)) & 0x03fffffc))
    else:
        if pad:body += [*call('end'),*check]
        body += [d(14,3,8,0),li(11,349),sc,d(11,0,3,0),0x4c820020,
                 li(3,len(vertices)//3),0x4e800020]
    assert len(vertices)<=240
    if opd32:
        # Keep the original data layout and place an explicit compact entry
        # descriptor at the end of this test guest's own initialized data.
        data+=bytes((-len(data))%4)
        descriptor=0x20000+len(data)
        raw=bytearray(fixture(body,data+struct.pack(">II",0x10000,0x20000)))
        struct.pack_into(">Q",raw,24,descriptor)
    else:raw=fixture(body,data)
    return sectioned(raw,table,1+int(pad)+int(public_gcm)) if imports else bytes(raw)

if __name__=="__main__":
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("elf",type=Path)
    p.add_argument("--corrupt",action="store_true")
    p.add_argument("--streaming",action="store_true")
    p.add_argument("--asset",type=Path,help="emit separate bundled stock-FS mesh, never a fallback inside ELF")
    p.add_argument("--fifo",action="store_true",help="emit standard RSX immediate triangle method words")
    p.add_argument("--opd32",action="store_true",help="use a compact PPU-style entry descriptor")
    p.add_argument("--imports",action="store_true",help="use ordinary sys_fs import slots instead of direct fs syscalls")
    p.add_argument("--pad-imports",action="store_true",help="read camera input via the sys_io pad report")
    p.add_argument("--queue",action="store_true",help="produce clear/draw via RAM PUT/GET and an explicit wrap jump")
    p.add_argument("--arrays",action="store_true",help="use main-memory F32x2 and U8x4 vertex arrays and batch draw")
    p.add_argument("--indexed",action="store_true",help="load original unique vertices and U16 element list; issue indexed batch")
    p.add_argument("--bad-index-window",action="store_true",help="negative fixture: truncated guest index buffer")
    p.add_argument("--public-gcm",action="store_true",help="bootstrap using imported public GCM init/control/address calls")
    args=p.parse_args();args.elf.write_bytes(program(args.corrupt,args.streaming,bool(args.asset),args.fifo,args.opd32,args.imports,args.pad_imports,args.queue,args.arrays,args.indexed,args.bad_index_window,args.public_gcm))
    if args.asset:args.asset.write_bytes(scene_asset(args.corrupt,args.indexed))
