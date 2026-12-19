#!/usr/bin/env python3
"""Static homebrew ELF64/PowerPC64 -> portable C11 (compile to native ahead of use)."""
import argparse
from collections import deque
from dataclasses import dataclass
from pathlib import Path
import struct
import sys

MAX_INPUT = 8 * 1024 * 1024
MAX_MAPPED = 64 * 1024 * 1024
MAX_INSNS = 131072
STACK = 0xdff00000
STACK_SIZE = 1024*1024
RETURN = 0xfffffffffffffffc

class InputError(ValueError): pass

@dataclass
class Segment:
    base: int
    size: int
    flags: int
    data: bytes

def read_elf(raw):
    if len(raw)>MAX_INPUT: raise InputError('input exceeds 8 MiB homebrew limit')
    if raw[:7] != b'\x7fELF\x02\x02\x01' or len(raw)<64:
        raise InputError('expected a readable big-endian ELF64, not a game container')
    typ,machine,version,entry,phoff,_,abi,ehsize,phsize,phnum,*_=struct.unpack_from('>HHIQQQIHHHHHH',raw,16)
    if (typ,machine,version,ehsize,phsize)!=(2,21,1,64,56) or not (1<=phnum<=256):
        raise InputError('expected static PPC64 ET_EXEC with ordinary program headers')
    if phoff<64 or phoff+phnum*phsize>len(raw):raise InputError('truncated program headers')
    if (abi & 3) == 2:raise InputError('ELFv2 local entry ABI not implemented')
    seg=[]; total=0
    for i in range(phnum):
        kind,flags,off,addr,_,n,m,align=struct.unpack_from('>IIQQQQQQ',raw,phoff+i*phsize)
        if kind in (2,3,7): raise InputError('dynamic loader, imports and TLS unsupported')
        if kind!=1:continue
        if n>m or off+n>len(raw) or addr+m>2**32 or flags & ~7 or flags & 3 == 3:
            raise InputError('invalid size, address, or permissions on PT_LOAD')
        if align>1 and (align & (align-1) or addr%align!=off%align):
            raise InputError('invalid PT_LOAD alignment')
        if not m:continue
        total+=m
        if total>MAX_MAPPED or len(seg)>=63:raise InputError('guest mapping limit exceeded')
        if addr<STACK+STACK_SIZE and STACK<addr+m:raise InputError('segment overlaps reserved stack')
        if any(addr<s.base+s.size and s.base<addr+m for s in seg):raise InputError('overlapping segments')
        seg.append(Segment(addr,m,flags,raw[off:off+n]))
    def fetch(addr,n,access):
        for s in seg:
            if s.flags & access == access and s.base<=addr and addr+n<=s.base+len(s.data):
                return s.data[addr-s.base:addr-s.base+n]
        raise InputError(f'address 0x{addr:x} is not in a suitable file-backed segment')
    toc=env=0
    if not any(s.flags&1 and s.base<=entry<s.base+s.size for s in seg):
        entry,toc,env=struct.unpack('>QQQ',fetch(entry,24,4))
    if entry%4:raise InputError('misaligned entry')
    fetch(entry,4,1)
    return seg,entry,toc,env,fetch

def signed(x,bits):
    return x-(1<<bits) if x & (1<<(bits-1)) else x

def u64(x):
    return f'UINT64_C(0x{x&((1<<64)-1):x})'

def translate(pc,w):
    op=w>>26; rt=(w>>21)&31; ra=(w>>16)&31; rb=(w>>11)&31; imm=w&65535
    t=f's->r[{rt}]'; a=f's->r[{ra}]'; b=f's->r[{rb}]'; z=a if ra else 'UINT64_C(0)'
    fall=pc+4; nxt=f's->pc={u64(fall)};'
    def straight(body):return body+' '+nxt,[fall]
    if op in (14,15):
        return straight(f'{t}={z}+{u64(signed(imm,16)<<(16 if op==15 else 0))};')
    if op in (24,25,26,27,28,29):
        sym={24:'|',25:'|',26:'^',27:'^',28:'&',29:'&'}[op]
        v=imm << (16 if op&1 else 0)
        extra=f'set_cr(s,0,{a},0,64,1);' if op>=28 else ''
        return straight(f'{a}={t}{sym}{u64(v)};{extra}')
    if op==31:
        xo=(w>>1)&1023
        if xo in (266,40):body=f'{t}={a}+{b};' if xo==266 else f'{t}={b}-{a};'; dest=t
        elif xo in (444,316,28):
            sym={444:'|',316:'^',28:'&'}[xo];body=f'{a}={t}{sym}{b};';dest=a
        elif xo in (339,467) and not w&1:
            spr=ra | (rb<<5)
            if spr not in (8,9):raise InputError(f'unsupported SPR {spr} at 0x{pc:x}')
            reg='s->lr' if spr==8 else 's->ctr'
            return straight(f'{t}={reg};' if xo==339 else f'{reg}={t};')
        else:raise InputError(f'unsupported op31 0x{w:08x} at 0x{pc:x}')
        if w&1:body+=f'set_cr(s,0,{dest},0,64,1);'
        return straight(body)
    if op in (10,11) and not (w & 0x00400000):
        crf=(w>>23)&7; bits=64 if w&0x00200000 else 32
        v=signed(imm,16) if op==11 else imm
        return straight(f'set_cr(s,{crf},{a},{u64(v)},{bits},{int(op==11)});')
    if op in (32,34,36,38,40,42,44,58,62):
        if op in (58,62) and w&3:raise InputError(f'unsupported DS subopcode at 0x{pc:x}')
        width={32:4,34:1,36:4,38:1,40:2,42:2,44:2,58:8,62:8}[op]
        ea=f'{z}+{u64(signed(imm,16))}'
        if op in (36,38,44,62):body=f'if(ppu_write(s,{ea},{width},{t}))return PPU_MEMORY;'
        else:
            body=f'if(ppu_read(s,{ea},{width},&{t}))return PPU_MEMORY;'
            if op==42:body+=f'if({t}&0x8000u){t}|=UINT64_C(0xffffffffffff0000);'
        return straight(body)
    if op in (16,18):
        disp=signed(w & (0xfffc if op==16 else 0x03fffffc),16 if op==16 else 26)
        target=(disp if w&2 else pc+disp)&((1<<64)-1)
        link=bool(w&1); side=f's->lr={u64(fall)};' if link else ''
        if op==18:return f'{side}s->pc={u64(target)};',[target]+([fall] if link else [])
        bo=rt; bi=ra
        dec='' if bo&4 else 's->ctr--;'
        ctrtest='1' if bo&4 else ('s->ctr==0' if bo&2 else 's->ctr!=0')
        crtest='1' if bo&16 else f'((s->cr>>{31-bi})&1u)=={int(bool(bo&8))}'
        return f'{dec}{side}s->pc=(({ctrtest})&&({crtest}))?{u64(target)}:{u64(fall)};',[target,fall]
    if w==0x4e800020:return 's->pc=s->lr&~UINT64_C(3);',[]
    if w==0x44000002:return straight('if(!syscall||syscall(s,context)!=0)return PPU_SYSCALL;')
    raise InputError(f'unsupported instruction 0x{w:08x} at 0x{pc:x}')

PROLOGUE = """/* Generated from a readable homebrew ELF. Do not edit. */
#include "ppu.h"
static inline void set_cr(PpuState *s,unsigned field,uint64_t a,uint64_t b,unsigned bits,int sign_cmp){
 uint64_t mask=bits==32?UINT32_MAX:UINT64_MAX;
 uint64_t bias=sign_cmp?(UINT64_C(1)<<(bits-1)):0;
 a=(a&mask)^bias;b=(b&mask)^bias;
 unsigned shift=(7-field)*4; uint32_t c=a<b?8u:(a>b?4u:2u);
 s->cr=(s->cr&~(15u<<shift))|(c<<shift);
}
"""
def generate(raw):
    seg,entry,toc,env,fetch=read_elf(raw)
    pending=deque([entry]); compiled={}
    while pending:
        pc=pending.popleft()
        if pc in compiled:continue
        if len(compiled)>=MAX_INSNS:raise InputError('static instruction limit exceeded')
        body,edges=translate(pc,int.from_bytes(fetch(pc,4,1),'big'))
        compiled[pc]=body;pending.extend(edges)
    out=[PROLOGUE]
    for i,s in enumerate(seg):
        if s.data:
            out.append(f'static const uint8_t image{i}[]={{')
            for j in range(0,len(s.data),16):out.append(','.join(f'0x{x:02x}' for x in s.data[j:j+16])+',')
            out.append('};')
    out+=['static int execute(PpuState *s,uint64_t budget,PpuSyscall syscall,void *context){',
          ' (void)syscall;(void)context;',
          f' for(;;){{if(s->pc=={u64(RETURN)})return PPU_OK;if(!budget)return PPU_BUDGET;--budget;switch(s->pc){{']
    for pc,body in sorted(compiled.items()):out.append(f' case {u64(pc)}: {{ {body} }} break;')
    out+=[' default:return PPU_BAD_PC;}}}', 'int ppu_guest_run(uint64_t budget,uint64_t *result,PpuSyscall syscall,void *context){',
          ' PpuState state={0};PpuState *s=&state;int rc;']
    for i,ss in enumerate(seg):
        img=f'image{i}' if ss.data else 'NULL'
        out.append(f' if((rc=ppu_map(s,{ss.base}u,{ss.size}u,{ss.flags}u,{img},{len(ss.data)}u)))goto done;')
    out += [f' if((rc=ppu_map(s,{STACK}u,{STACK_SIZE}u,6,NULL,0)))goto done;',
            f' s->r[1]={u64(STACK+STACK_SIZE-0x100)};s->r[2]={u64(toc)};s->r[11]={u64(env)};',
            f' s->pc={u64(entry)};s->lr={u64(RETURN)};rc=execute(s,budget,syscall,context);',
            ' if(result)*result=s->r[3];','done: ppu_drop(s);return rc;}',
            'int ppu_demo_run(uint64_t budget,uint64_t *result){return ppu_guest_run(budget,result,NULL,NULL);}', '']
    # set_cr can be unused for extremely small guests.
    if not any('set_cr(' in b for b in compiled.values()):
        out[0]=PROLOGUE.split('static inline')[0]
    return '\n'.join(out)

def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('elf',type=Path);ap.add_argument('-o','--output',type=Path,required=True);args=ap.parse_args()
    try:
        with args.elf.open('rb') as f:raw=f.read(MAX_INPUT+1)
        code=generate(raw)
        args.output.write_text(code,encoding='utf-8')
    except (OSError,InputError) as exc:ap.exit(2,f'ppu-aot: {exc}\n')
if __name__=='__main__':main()
