"""Original public-group SPU fixtures with GET, data updates, PUT and exit."""
from pathlib import Path
import sys
from make_spu_run_fixture import build,il,rr
from make_spu_selection_fixture import imm
from make_spu_shuffle_fixture import shufb
from make_spu_quad_fixture import quad

SCATTER_CONSTANT=0x380

def get_code(command=0x40, eal_register=3):
    # Guest arguments supply guest effective addresses via preferred words.
    return [il(7,0x100),rr(0x10d,7,16),rr(0x10d,eal_register,18),
            il(8,16),rr(0x10d,8,19),il(9,1),rr(0x10d,9,20),
            il(10,command),rr(0x10d,10,21)]

def encode(mode):
    delta=100 if mode=="narrow" else 7
    code=get_code()+[rr(0x1a0,11,7),il(12,delta),rr(0xc0,11,11,12),rr(0x120,11,7)]
    if mode=="narrow":
        code += [il(7,0x104),rr(0x10d,7,16),il(8,4),rr(0x10d,8,19)]
    code += [rr(0x10d,4,18),il(10,0x20),rr(0x10d,10,21)]
    if mode=="late":code.append(0xffffffff)
    if mode=="limit":code.extend([rr(0x10d,10,21)]*32)
    code.extend([rr(0x10d,11,28),0x102])
    return code

def gather_code(mode):
    pause=mode.startswith('pause')
    code = [il(19,0x180), il(21,4)]  # Two big-endian size/EA descriptors.
    code += [imm(0x208,20,0x8000),imm(0x304,20,16)] if pause else [il(20,16)]
    if mode.endswith('bad'):
        code += [imm(0x208,24,0xf100), imm(0x304,24,4)]
    else:
        code += [(0xe0<<21)|(20<<14)|(3<<7)|24]  # ai $24,$3,20 (a word in the guard).
    for source, byte in ((3,4),(21,8),(24,12)):
        code += [rr(0x1f6,22,19,byte), shufb(20,source,20,22)]
    code += [rr(0x120,20,19)]
    if pause:
        code += [il(26,2),rr(0x10d,26,1)]
    code += get_code(0x45,19)
    if pause:
        code += [
            rr(0x1a0,24,7), (0x108<<21)|(2<<7)|24, 0xffffffff, # first quad visible
            rr(0xd,25,0), (0xe0<<21)|(1022<<14)|(25<<7)|25,
            (0x100<<21)|(2<<7)|25, 0xffffffff, # event must be 0x02
            rr(0xd,25,25), (0xe0<<21)|(1022<<14)|(25<<7)|25,
            (0x100<<21)|(2<<7)|25, 0xffffffff, # stalled tag 1 has bit 0x02
            il(26,2), rr(0x10d,26,2),
        ]
        if mode=='pause-stop':
            return code + [il(26,42),rr(0x10d,26,28),0x102] # exits with unfinished DMA
        code += [il(26,1),rr(0x10d,26,26)] # resume tag 1
    code += [
        rr(0x1a0,24,7,1), # The short result begins four bytes into the next quad.
        imm(0x208,19,0x0405), imm(0x304,19,0x0607), shufb(24,24,24,19),
        imm(0x208,25,0xb0b0), imm(0x304,25,0xb0b0), rr(0x3c0,24,24,25),
        (0x108<<21)|(2<<7)|24, 0xffffffff,
    ]
    return code

def scatter_code(mode,pc):
    pause=mode.startswith('pause')
    code = [
        quad(0x19c,22,SCATTER_CONSTANT-pc), quad(0x104,22,0x110),
        il(19,0x180),il(21,4), # Two descriptors for overlapping output spans.
    ]
    code += [imm(0x208,20,0x8000),imm(0x304,20,16)] if pause else [il(20,16)]
    if mode=='bad' or pause:
        code += [imm(0x208,24,0xf100),imm(0x304,24,4)]
    else:
        code += [(0xe0<<21)|(4<<14)|(4<<7)|24]  # ai $24,$4,4
    for source, byte in ((4,4),(21,8),(24,12)):
        code += [rr(0x1f6,22,19,byte), shufb(20,source,20,22)]
    code += [rr(0x120,20,19),rr(0x10d,19,18)]
    if pause:
        code += [il(26,2),rr(0x10d,26,1)]
    code += [il(10,0x26),rr(0x10d,10,21)]
    if pause:
        code += [
            rr(0xd,25,0), (0xe0<<21)|(1022<<14)|(25<<7)|25,
            (0x100<<21)|(2<<7)|25, 0xffffffff,
            rr(0xd,25,25), (0xe0<<21)|(1022<<14)|(25<<7)|25,
            (0x100<<21)|(2<<7)|25, 0xffffffff,
            il(26,2),rr(0x10d,26,2),rr(0x10d,26,22),
            il(26,0),rr(0x10d,26,23),rr(0xd,25,24),
            (0x100<<21)|(2<<7)|25, 0xffffffff, # incomplete tag, despite first staged write
        ]
        if mode=='pause-bad':
            code += [(0x100<<21)|(4<<7)|5,il(26,42),rr(0x10d,26,28),0x102]
        if mode=='pause':
            code += [(0xe0<<21)|(4<<14)|(4<<7)|24,rr(0x1f6,22,19,12),
                     shufb(20,24,20,22),rr(0x120,20,19)] # repair unread second EA
        code += [il(26,1),rr(0x10d,26,26)]
    return code

def encode_insert(fail, gather=None, scatter=None):
    code=(get_code(0x41) if gather is None else gather_code(gather))+[
        rr(0x1a0,11,7), il(13,0x0be9),
        rr(0x1f4,14,7,1), shufb(11,13,11,14),  # byte 1
        il(12,7), rr(0x1d5,14,7,12), shufb(11,13,11,14),  # aligned bytes 6-7
        imm(0x208,13,0x89ab), imm(0x304,13,0xcdef), il(12,0x110),
        rr(0x1f6,14,12,(-3)&127), shufb(11,13,11,14),   # bytes 12-15
        rr(0x120,11,7),
    ]
    code += ([rr(0x10d,4,18), il(10,0x22), rr(0x10d,10,21)] if scatter is None
             else scatter_code(scatter,0x200+4*len(code)))
    code += [
        il(10,0), rr(0x10d,10,16), rr(0x10d,10,17), rr(0x10d,10,18),
        rr(0x10d,10,19),  # The SDK ordering helpers submit zero transfer operands.
        il(10,0xc0), rr(0x10d,10,21), il(10,0xc8), rr(0x10d,10,21),
        il(10,0xcc), rr(0x10d,10,21),
        il(10,1), rr(0x10d,10,1), # enable tag-group status events.
        il(10,2), rr(0x10d,10,22), rr(0x10d,10,23), rr(0xd,12,0),
        (0xe0<<21)|(1023<<14)|(12<<7)|12, # ai $12,$12,-1: only the tag event.
        (0x100<<21)|(2<<7)|12, 0xffffffff,
        il(10,1), rr(0x10d,10,2), rr(0xd,12,24), # acknowledge, then read tag reply.
        (0xe0<<21)|(1022<<14)|(12<<7)|12, # ai $12,$12,-2: exactly the selected tag.
        (0x100<<21)|(2<<7)|12, 0xffffffff, # brz $12,+8; unexpected status faults.
    ]
    code += [0xffffffff] if fail else [rr(0x10d,11,28),0x102]
    if scatter is not None:
        words=(SCATTER_CONSTANT-0x200)//4
        assert len(code)<=words
        code += [0x00200000]*(words-len(code)) + [0xa1b2c3d4]*4
    return code

if __name__=='__main__':
    d=Path(sys.argv[1])
    for name in ('whole','narrow','late','limit'):
        d.joinpath(name+'.elf').write_bytes(build(encode(name)))
    for name in ('insert','insertlate'):
        d.joinpath(name+'.elf').write_bytes(build(encode_insert(name=='insertlate')))
    for name in ('gather','gatherbad'):
        d.joinpath(name+'.elf').write_bytes(build(encode_insert(False,'bad' if name=='gatherbad' else 'ok')))
    for name, mode in (('paused','pause'),('pausedbad','pause-bad'),('pausedstop','pause-stop')):
        d.joinpath(name+'.elf').write_bytes(build(encode_insert(False,mode)))
    for name in ('scatter','scatterbad','scatterlate'):
        d.joinpath(name+'.elf').write_bytes(build(encode_insert(name=='scatterlate',
            scatter='bad' if name=='scatterbad' else 'ok')))
    for name, mode in (('scatterpause','pause'),('scatterpausebad','pause-bad')):
        d.joinpath(name+'.elf').write_bytes(build(encode_insert(False,scatter=mode)))
