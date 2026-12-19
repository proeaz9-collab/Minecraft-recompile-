"""Emit pair of original big-endian PPU/SPU ELF fixtures. No production assets."""
import argparse,struct,sys
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parent.parent/'examples'))
from make_demo import fixture
from make_bridge_demo import d_form,li,SC,BLR

MODES=('normal','bad-elf','bad-size','readonly','overlap','outside','repeat-get','wrong-reply',
       'wrong-stop','no-put','late-opcode','stall','budget','duplicate')
SC_JOB=0x4848
SC_CLEAR=0x4841
LANES=(0xff203045,0,0x10001,0xfffffffd)
SPU_PAYLOAD=0x100
ELF_OFFSET=0x100

def rr(op,t,ch):
    return op<<21|ch<<7|t

def il(t,value):
    return 0x204<<21|(value&65535)<<7|t

def ri10(op,t,a,n):
    return op<<21|(n&1023)<<14|a<<7|t

def spu_program(mode):
    words=[rr(0xd,5,29),il(4,SPU_PAYLOAD),rr(0x10d,4,16)]
    if mode=='outside':words.append(ri10(0xe0,5,5,16))
    words += [rr(0x10d,5,18),il(6,16),rr(0x10d,6,19),il(7,1),rr(0x10d,7,20),
              il(8,0x40),rr(0x10d,8,21)]
    if mode=='repeat-get':words.append(rr(0x10d,8,21))
    words += [ri10(0x1a0,9,4,0),ri10(0xe0,9,9,7),ri10(0x120,9,4,0)]
    if mode!='no-put':words += [il(8,0x20),rr(0x10d,8,21)]
    if mode=='late-opcode':words.append(0xffffffff)
    if mode=='stall':words.append(rr(0xd,5,29))
    if mode=='budget':words.append(0x190<<21)
    words += [il(3,41 if mode=='wrong-reply' else 42),rr(0x10d,3,28),
              0x1235 if mode=='wrong-stop' else 0x1234]
    code=struct.pack('>'+'I'*len(words),*words)
    ident=b'\x7fELF'+bytes((1,2,1))+bytes(9)
    hdr=ident+struct.pack('>HHIIIIIHHHHHH',2,23,1,0x200,52,0,0,52,32,1,0,0,0)
    seg=struct.pack('>8I',1,0x100,0x200,0x200,len(code),len(code),5,16)
    result=(hdr+seg).ljust(ELF_OFFSET,b'\0')+code
    return b'\0'+result[1:] if mode=='bad-elf' else result

def ppu_program(mode):
    image=spu_program(mode)
    expected=0 if mode in ('normal','duplicate') else (2 if mode=='bad-elf' else 1 if mode in ('bad-size','readonly','overlap') else 3)
    words=[d_form(15,8,0,2)] # R8 stays at guest data base.
    fail=[]
    def check(reg,n):
        words.append(d_form(11,0,reg,n));fail.append(len(words));words.append(0)
    def call_job(overlap=False, size=None):
        words.extend((d_form(14,3,8,ELF_OFFSET),li(4,len(image) if size is None else size),
                      d_form(14,5,8,ELF_OFFSET if overlap else 0),li(11,SC_JOB),SC))
    call_job(mode=='overlap',4097 if mode=='bad-size' else None)
    check(3,expected)
    if mode=='duplicate':
        call_job()
        check(3,1)
    for k,lane in enumerate(LANES):
        value=(lane+(0 if expected else 7))&0xffffffff
        # Compare complete 32-bit lane using xor and 64-bit equality.
        words.extend((d_form(32,6,8,4*k),d_form(15,7,0,value>>16),
                      d_form(24,7,7,value),0x78e70020, # clrldi r7,r7,32
                      (31<<26)|(6<<21)|(6<<16)|(7<<11)|(316<<1)))
        check(6,0)
    if not expected:
        words += [d_form(32,6,8,0),d_form(36,6,8,36),d_form(14,3,8,32),li(4,12),li(11,SC_CLEAR),SC]
    words += [li(3,42),BLR]
    for patch in fail:words[patch]=0x40820000|(4*(len(words)-patch))
    words += [li(3,43),BLR]
    data=(struct.pack('>4I',*LANES)+bytes(16)+struct.pack('>III',0x81d90,0,0xf0)).ljust(ELF_OFFSET,b'\0')+image
    whole=bytearray(fixture(words,data))
    if mode=='readonly':struct.pack_into('>I',whole,120+4,4)
    return whole

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('elf',type=Path)
    p.add_argument('--mode',choices=MODES,default='normal');p.add_argument('--spu-elf',type=Path)
    args=p.parse_args();args.elf.write_bytes(ppu_program(args.mode))
    if args.spu_elf:args.spu_elf.write_bytes(spu_program(args.mode))
