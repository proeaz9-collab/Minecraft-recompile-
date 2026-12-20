#!/usr/bin/env python3
"""Static homebrew ELF64/PowerPC64 -> portable C11 (compile to native ahead of use)."""
import argparse
from collections import deque
from dataclasses import dataclass
from pathlib import Path
import struct
import sys
from homebrew_imports import bind_imports

MAX_INPUT = 8 * 1024 * 1024
MAX_MAPPED = 64 * 1024 * 1024
MAX_INSNS = 131072
STACK = 0xdff00000
STACK_SIZE = 1024*1024
RETURN = 0xfffffffffffffffc
TLS_BASE = 0xdfc00000
TLS_MAX = 64 * 1024
TLS_TP_OFFSET = 0x7000

class InputError(ValueError): pass

@dataclass
class Segment:
    base: int
    size: int
    flags: int
    data: bytes

def compact_opd(fetch,address):
    if address<0 or address>0xfffffff8 or address%4:
        raise InputError('compact OPD32 descriptor address is invalid')
    target,toc=struct.unpack('>II',fetch(address,8,4))
    if target%4:raise InputError('misaligned OPD32 function address')
    fetch(target,4,1)  # Only target code, not descriptor location, must be executable.
    return target,toc

def read_elf(raw,entry_format='auto',static_tls=False):
    if len(raw)>MAX_INPUT: raise InputError('input exceeds 8 MiB homebrew limit')
    if raw[:7] != b'\x7fELF\x02\x02\x01' or len(raw)<64:
        raise InputError('expected a readable big-endian ELF64, not a game container')
    typ,machine,version,entry,phoff,_,abi,ehsize,phsize,phnum,*_=struct.unpack_from('>HHIQQQIHHHHHH',raw,16)
    if (typ,machine,version,ehsize,phsize)!=(2,21,1,64,56) or not (1<=phnum<=256):
        raise InputError('expected static PPC64 ET_EXEC with ordinary program headers')
    if phoff<64 or phoff+phnum*phsize>len(raw):raise InputError('truncated program headers')
    abi &= 3
    if abi==3:raise InputError('unknown PPC64 ELF ABI')
    cell=raw[7]==102 and entry_format=='opd32'
    if static_tls and not cell:raise InputError('static TLS requires a CELL-OSABI OPD32 executable')
    seg=[]; load_offsets=[]; total=0; tls=None; tls_seen=False
    for i in range(phnum):
        kind,flags,off,addr,phys,n,m,align=struct.unpack_from('>IIQQQQQQ',raw,phoff+i*phsize)
        if cell: # ordinary CELL LV2 ELF, explicit profile
            # Exact segment/access flags emitted by PSL1GHT lv2.ld. Keep the
            # actual low R/W/X bits. Do not accept arbitrary vendor flag bits.
            if kind==1 and flags in (0x00400004,0x00600006):
                flags &= 7
            # Never map a vendor graphics segment.
            elif kind==1 and flags==0x06600006 and addr==n==m==0 and off<=len(raw):continue
        if kind==7 and cell:
            if tls_seen:raise InputError('duplicate PT_TLS')
            tls_seen=True
            if flags==4 and addr==phys==n==m==off==0:continue # observed inert placeholder
            if not static_tls:raise InputError('nonempty PT_TLS requires explicit --static-tls')
            if (flags!=4 or not addr or phys!=addr or not 0<m<=TLS_MAX or n>m or
                off+n>len(raw) or addr+m>2**32 or not 0<align<=TLS_MAX or align&(align-1) or
                addr%align or (n and off%align)):
                raise InputError('invalid static TLS template layout or alignment')
            tls=(addr,off,n,m)
            continue
        if kind in (2,3,7): raise InputError('dynamic loader, interpreter or unsupported TLS profile')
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
        seg.append(Segment(addr,m,flags,raw[off:off+n]));load_offsets.append(off)
    tls_segment=None
    tls_base=0
    if tls is not None:
        addr,off,n,m=tls
        # .tdata must be exactly the same read-capable, non-executable
        # file-backed bytes also mapped by a normal PT_LOAD. A pure .tbss
        # segment has no template bytes to resolve. Its vaddr is alignment
        # metadata; GNU ld can place it just beyond the surrounding LOAD.
        if n and not any(s.flags&4 and not s.flags&1 and s.base<=addr and addr+n<=s.base+len(s.data)
                         and off==origin+addr-s.base for s,origin in zip(seg,load_offsets)):
            raise InputError('initialized TLS outside a suitable file-backed PT_LOAD')
        if total+m>MAX_MAPPED or len(seg)>=63 or any(
            TLS_BASE<s.base+s.size and s.base<TLS_BASE+m for s in seg):
            raise InputError('static TLS region collides or exceeds guest mapping limits')
        tls_segment=Segment(TLS_BASE,m,6,raw[off:off+n])
        seg.append(tls_segment)
        tls_base=TLS_BASE
    def fetch(addr,n,access):
        for s in seg:
            if s is tls_segment:continue # runtime copy is not ELF metadata/code
            if s.flags & access == access and s.base<=addr and addr+n<=s.base+len(s.data):
                return s.data[addr-s.base:addr-s.base+n]
        raise InputError(f'address 0x{addr:x} is not in a suitable file-backed segment')
    def resolve(addr):
        toc=env=0
        if not any(s.flags&1 and s.base<=addr<s.base+s.size for s in seg):
            if abi==2 or addr%8:
                raise InputError('entry is neither executable code nor an aligned ELFv1 descriptor')
            addr,toc,env=struct.unpack('>QQQ',fetch(addr,24,4))
        if addr%4:raise InputError('misaligned entry')
        fetch(addr,4,1)
        return addr,toc,env
    if entry_format=='opd32':
        if abi==2:raise InputError('OPD32 entry conflicts with ELFv2 global-entry ABI')
        descriptor=entry
        entry,toc=compact_opd(fetch,descriptor)
        env=descriptor # r11 retains the process entry descriptor address
    elif entry_format=='auto':
        entry,toc,env=resolve(entry)
    else:raise InputError('unknown entry format')
    return seg,entry,toc,env,fetch,abi,resolve,tls_base

def symbol_roots(raw,names,resolve):
    if not names:return []
    # Optional link-time .symtab/.strtab input only; runtime never parses symbols.
    shoff=struct.unpack_from('>Q',raw,40)[0]
    entsize,count=struct.unpack_from('>HH',raw,58)
    if not shoff or entsize!=64 or not count or shoff+entsize*count>len(raw):
        raise InputError('code-symbol requires a normal ELF64 section table')
    wanted={name.encode('utf-8'):set() for name in names}
    maxlen=max(map(len,wanted))
    if len(wanted)>256 or maxlen>255 or b'' in wanted:
        raise InputError('invalid code-symbol count or length')
    fmt='>IIQQQQIIQQ'
    def section(i):return struct.unpack_from(fmt,raw,shoff+i*entsize)
    for i in range(1,count):
        _,kind,_,_,off,size,link,_,_,sym_stride=section(i)
        if kind!=2:continue
        if not (0<link<count) or sym_stride!=24 or size%sym_stride or off+size>len(raw):
            raise InputError('malformed ELF symbol table')
        _,string_kind,_,_,st_off,st_size,*_=section(link)
        if string_kind!=3 or st_off+st_size>len(raw):raise InputError('malformed ELF string table')
        strings=bytes(raw[st_off:st_off+st_size])
        for pos in range(off,off+size,sym_stride):
            nameoff,info,_,index,value,_=struct.unpack_from('>IBBHQQ',raw,pos)
            if info&15!=2 or not (0<index<count):continue
            if nameoff>=len(strings):raise InputError('invalid ELF function name offset')
            end=strings.find(b'\0',nameoff,nameoff+maxlen+1)
            if end<0:continue
            name=strings[nameoff:end]
            if name in wanted:wanted[name].add(value)
    roots=[]
    for name in names:
        addresses=wanted[name.encode('utf-8')]
        if len(addresses)!=1:raise InputError(f'missing or ambiguous function symbol {name!r}')
        addr=next(iter(addresses))
        roots.append(resolve(addr)[0])
    return roots

def signed(x,bits):
    return x-(1<<bits) if x & (1<<(bits-1)) else x

def u64(x):
    return f'UINT64_C(0x{x&((1<<64)-1):x})'

# D/DS and X-form bus operations have the same fixed-width big-endian semantics.
# Each tuple: width, store, update base, load signed.
D_MEMORY = {
    32:(4,0,0,0), 33:(4,0,1,0), 34:(1,0,0,0), 35:(1,0,1,0),
    36:(4,1,0,0), 37:(4,1,1,0), 38:(1,1,0,0), 39:(1,1,1,0),
    40:(2,0,0,0), 41:(2,0,1,0), 42:(2,0,0,1), 43:(2,0,1,1),
    44:(2,1,0,0), 45:(2,1,1,0),
}
DS_MEMORY = {
    (58,0):(8,0,0,0), (58,1):(8,0,1,0), (58,2):(4,0,0,1),
    (62,0):(8,1,0,0), (62,1):(8,1,1,0),
}
X_MEMORY = {
    23:(4,0,0,0), 55:(4,0,1,0), 87:(1,0,0,0), 119:(1,0,1,0),
    151:(4,1,0,0), 183:(4,1,1,0), 215:(1,1,0,0), 247:(1,1,1,0),
    279:(2,0,0,0), 311:(2,0,1,0), 343:(2,0,0,1), 375:(2,0,1,1),
    407:(2,1,0,0), 439:(2,1,1,0), 21:(8,0,0,0), 53:(8,0,1,0),
    149:(8,1,0,0), 181:(8,1,1,0), 341:(4,0,0,1), 373:(4,0,1,1),
}

FP_X_MEMORY={
    535:(4,0,0),567:(4,0,1),599:(8,0,0),631:(8,0,1),
    663:(4,1,0),695:(4,1,1),727:(8,1,0),759:(8,1,1),
}

def power_mask(bits,first,last):
    # The architectural range can cross bit zero.
    return sum(1<<(bits-1-i) for i in range(bits)
               if (first<=i<=last if first<=last else i>=first or i<=last))

def translate(pc,w):
    op=w>>26; rt=(w>>21)&31; ra=(w>>16)&31; rb=(w>>11)&31; imm=w&65535
    t=f's->r[{rt}]'; a=f's->r[{ra}]'; b=f's->r[{rb}]'; z=a if ra else 'UINT64_C(0)'
    fall=pc+4; nxt=f's->pc={u64(fall)};'; rc=w&1
    def fail(reason):raise InputError(f'{reason}: 0x{w:08x} at 0x{pc:x}')
    def straight(body):return body+' '+nxt,[fall]
    def cr0(reg):return f'set_cr(s,0,{reg},0,64,1);'
    def memory(form,addr):
        width,store,update,sign=form
        if update and (ra==0 or (not store and rt==ra)):
            fail('invalid update addressing registers')
        body=f'uint64_t ea={addr};'
        if store:body+=f'if(ppu_write(s,ea,{width},{t}))return PPU_MEMORY;'
        else:
            body+=f'if(ppu_read(s,ea,{width},&{t}))return PPU_MEMORY;'
            if sign:body+=f'{t}=sign_extend({t},{width*8});'
        if update:body+=f'{a}=ea;'
        return straight(body)
    def fp_memory(width,store,update,addr,intword=False):
        if update and not ra:fail('invalid floating update base register')
        ft=f's->f[{rt}]'
        body=f'uint64_t ea={addr};'
        if store:
            value=f'ppu_f32bits(ppu_f64({ft}))' if width==4 and not intword else ft
            body+=f'if(ppu_write(s,ea,{width},{value}))return PPU_MEMORY;'
        else:
            body+=f'if(ppu_read(s,ea,{width},&{ft}))return PPU_MEMORY;'
            if width==4:body+=f'{ft}=ppu_fbits(ppu_f32((uint32_t){ft}));'
        if update:body+=f'{a}=ea;'
        return straight(body)
    if op==4:
        vx=w&2047
        byte={512:'ADDS',1536:'SUBS',1026:'AVG',1028:'AND',1092:'ANDC',1156:'OR',1220:'XOR'}
        if vx in byte:
            return straight(f'ppu_vmx_byte(s,{rt},{ra},{rb},PPU_VMX_{byte[vx]});')
        if (w&63)==42:return straight(f'ppu_vmx_select(s,{rt},{ra},{rb},{(w>>6)&31});')
        if vx==1540 and not (ra or rb):return straight(f'ppu_vmx_mfvscr(s,{rt});')
        if vx==1604 and not (rt or ra):return straight(f'ppu_vmx_mtvscr(s,{rb});')
        fail('unsupported VMX instruction or reserved fields')
    if 48<=op<=55:
        return fp_memory(8 if op&2 else 4,bool(op&4),bool(op&1),f'{z}+{u64(signed(imm,16))}')
    if op in (59,63):
        xo=(w>>1)&1023; xa=(w>>1)&31; frc=(w>>6)&31
        ft=f's->f[{rt}]';fa=f's->f[{ra}]';fb=f's->f[{rb}]';fc=f's->f[{frc}]'
        if rc:fail('floating record and FPSCR modes unsupported')
        if xa in (28,29,30,31):
            subtract=int(xa in (28,30)); negate=int(xa in (30,31))
            if op==59:
                return straight(f'if(ppu_fma32({fa},{fc},{fb},{subtract},{negate},&{ft}))return PPU_FP_FORMAT;')
            return straight(f'{ft}=ppu_fma64({fa},{fc},{fb},{subtract},{negate});')
        if xa in (18,20,21,25):
            if (rb if xa==25 else frc):fail('reserved floating arithmetic field')
            other=fc if xa==25 else fb
            if op==59:
                return straight(f'if(ppu_f32_binary({fa},{other},{xa},&{ft}))return PPU_FP_FORMAT;')
            sym={18:'/',20:'-',21:'+',25:'*'}[xa]
            return straight(f'{ft}=ppu_fbits(ppu_f64({fa}){sym}ppu_f64({other}));')
        if op==59:fail('unsupported single-precision floating opcode')
        if xo==0 and not rt&3:
            return straight(f'ppu_fcmpu(s,{rt>>2},{fa},{fb});')
        if ra==0 and xo in (12,15,40,72,136,264,814,815,846):
            exp={12:f'ppu_fbits(ppu_f32(ppu_f32bits(ppu_f64({fb}))))',
                 15:f'ppu_fctiwz(ppu_f64({fb}))',40:f'{fb}^UINT64_C(0x8000000000000000)',
                 72:fb,136:f'{fb}|UINT64_C(0x8000000000000000)',
                 264:f'{fb}&UINT64_C(0x7fffffffffffffff)',
                 814:f'ppu_fcti64(ppu_f64({fb}),0)',815:f'ppu_fcti64(ppu_f64({fb}),1)',
                 846:f'ppu_fcfid({fb})'}[xo]
            return straight(f'{ft}={exp};')
        fail('unsupported scalar floating opcode')
    if op==7: # mulli: r0 is a normal source; lower 64 result bits.
        return straight(f'{t}={a}*{u64(signed(imm,16))};')
    if op in (14,15):
        return straight(f'{t}={z}+{u64(signed(imm,16)<<(16 if op==15 else 0))};')
    if op in (8,12,13):
        v=u64(signed(imm,16))
        left,right,carry=(v,f'~{a}',1) if op==8 else (a,v,0)
        return straight(f'{t}=add_flags(s,{left},{right},{carry},1,0);'+(cr0(t) if op==13 else ''))
    if op in (24,25,26,27,28,29):
        sym={24:'|',25:'|',26:'^',27:'^',28:'&',29:'&'}[op]
        v=imm << (16 if op&1 else 0)
        return straight(f'{a}={t}{sym}{u64(v)};'+(cr0(a) if op>=28 else ''))
    if op in (20,21,23):
        # In 64-bit mode Power rotates a *duplicated* low word and uses
        # a 64-bit mask at bit positions 32+MB and 32+ME. A wrapping mask
        # can therefore include high GPR bits; do not truncate the result.
        mb,me=(w>>6)&31,(w>>1)&31
        mask=u64(power_mask(64,32+mb,32+me))
        sh=f'(unsigned)({b}&31)' if op==23 else str(rb)
        expr=f'word_rotate({t},{sh})&{mask}'
        if op==20:expr=f'({a}&~{mask})|({expr})'
        return straight(f'{a}={expr};'+(cr0(a) if rc else ''))
    if op==30:
        # MD/MDS bit offsets use the Power ISA numbering: bit zero is the MSB.
        maskpos=((w>>6)&31)|((w&32))
        kind=(w>>2)&7
        if kind<=3:
            sh=rb|((w&2)<<4)
            mb,me=((maskpos,63),(0,maskpos),(maskpos,63-sh),(maskpos,63-sh))[kind]
            mask=u64(power_mask(64,mb,me))
            expr=f'rotate64({t},{sh})&{mask}'
            if kind==3:expr=f'({a}&~{mask})|({expr})'
        else:
            xo=(w>>1)&15
            if xo not in (8,9):fail('unsupported doubleword rotate')
            mb,me=(maskpos,63) if xo==8 else (0,maskpos)
            expr=f'rotate64({t},(unsigned)({b}&63))&{u64(power_mask(64,mb,me))}'
        return straight(f'{a}={expr};'+(cr0(a) if rc else ''))
    if op==31:
        xo=(w>>1)&1023
        xo9=xo&511
        if w in (0x7c0004ac,0x7c2004ac,0x7c0006ac):
            return straight('/* serial, single-PPE memory model */')
        if xo in (103,231) and not rc:
            name='load' if xo==103 else 'store'
            return straight(f'if(ppu_vmx_{name}(s,{z}+{b},{rt}))return PPU_MEMORY;')
        if xo==1014: # PPE dcbz; alternate/reserved cache-zero forms are not accepted.
            if rt or rc:fail('reserved dcbz fields')
            return straight(f'if(ppu_zero_cache_block(s,{z}+{b}))return PPU_MEMORY;')
        if xo in (20,84) and not rc:
            return straight(f'if(ppu_load_reserve(s,{z}+{b},{4 if xo==20 else 8},&{t}))return PPU_MEMORY;')
        if xo in (150,214) and rc:
            return straight(f'if(ppu_store_conditional(s,{z}+{b},{4 if xo==150 else 8},{t}))return PPU_MEMORY;')
        if xo in FP_X_MEMORY and not rc:
            return fp_memory(*FP_X_MEMORY[xo],f'{z}+{b}')
        if xo==983 and not rc:
            return fp_memory(4,True,False,f'{z}+{b}',intword=True)
        if xo9 in (266,40,10,8,138,136,202,200,104):
            oe=int(bool(xo&512)); cout=int(xo9 in (10,8,138,136,202,200))
            carry='(unsigned)((s->xer>>29)&1)' if xo9 in (138,136,202,200) else '0'
            left,right=a,b
            if xo9 in (40,8,136,200,104):
                left,right=b,f'~{a}'
                if xo9 in (40,8,104):carry='1'
            if xo9 in (202,200,104):
                if rb:fail('reserved RB field')
                if xo9==202:right='0'
                else:left='0'
            body=f'{t}=add_flags(s,{left},{right},{carry},{cout},{oe});'
            dest=t
        elif xo9 in (457,459,489,491): # divdu, divwu, divd, divw
            bits=32 if xo9 in (459,491) else 64
            signed_div=int(xo9 in (489,491)); oe=int(bool(xo&512))
            body=f'{t}=divide_fixed(s,{a},{b},{bits},{signed_div},{oe});'
            if rc:body+=f'set_cr(s,0,{t},0,{bits},1);'
            return straight(body)
        elif xo in (233,235): # mulld and mullw without OE
            expr=f'{a}*{b}' if xo==233 else f'sign_extend({a}*{b},32)'
            body=f'{t}={expr};';dest=t
        elif xo in (444,316,28,124,60,412,284,476):
            expr={444:f'{t}|{b}',316:f'{t}^{b}',28:f'{t}&{b}',124:f'~({t}|{b})',
                  60:f'{t}&~{b}',412:f'{t}|~{b}',284:f'~({t}^{b})',476:f'~({t}&{b})'}[xo]
            body=f'{a}={expr};';dest=a
        elif xo in (26,58):
            if rb:fail('reserved count-leading-zero RB field')
            body=f'{a}=leading_zeros({t},{32 if xo==26 else 64});';dest=a
        elif xo in (954,922,986) and rb==0:
            body=f'{a}=sign_extend({t},{ {954:8,922:16,986:32}[xo] });';dest=a
        elif xo in (792,794,824,826,827):
            bits=32 if xo in (792,824) else 64
            shift=f'(unsigned)({b}&{bits*2-1})' if xo in (792,794) else str(rb+(32 if xo==827 else 0))
            body=f'{a}=algebraic_right(s,{t},{bits},{shift});';dest=a
        elif xo in (24,536,27,539):
            bits=64 if xo in (27,539) else 32
            val=t if bits==64 else f'(uint32_t){t}'
            sym='<<' if xo in (24,27) else '>>'
            body=f'unsigned shift=(unsigned)({b}&{bits*2-1});'
            body+=f'{a}=shift>={bits}?0:(uint{bits}_t)({val}{sym}shift);';dest=a
        elif xo in (534,662,790,918) and not rc:
            width=2 if xo in (790,918) else 4
            body=f'uint64_t ea={z}+{b};'
            if xo in (662,918):
                body+=f'if(ppu_write(s,ea,{width},reverse_bytes({t},{width})))return PPU_MEMORY;'
            else:
                body+=f'uint64_t raw;if(ppu_read(s,ea,{width},&raw))return PPU_MEMORY;'
                body+=f'{t}=reverse_bytes(raw,{width});'
            return straight(body)
        elif xo in X_MEMORY and not rc:
            return memory(X_MEMORY[xo],f'{z}+{b}')
        elif xo in (0,32) and not rc and not (w&0x00400000):
            return straight(f'set_cr(s,{rt>>2},{a},{b},{64 if rt&1 else 32},{int(xo==0)});')
        elif xo in (339,467) and not rc:
            spr=ra | (rb<<5)
            reg={1:'xer',8:'lr',9:'ctr'}.get(spr)
            if reg is None:fail(f'unsupported SPR {spr}')
            return straight(f'{t}=s->{reg};' if xo==339 else f's->{reg}={t};')
        elif xo==19 and not (w&0x1ff801): # mfcr, not mfocrf
            return straight(f'{t}=s->cr;')
        elif xo==19 and w&0x100000 and not (w&0x801): # mfocrf: exactly one CR field
            fxm=(w>>12)&255
            if not fxm or fxm&(fxm-1):fail('mfocrf requires a single CR field')
            return straight(f'{t}=s->cr&UINT32_C({15<<(4*(fxm.bit_length()-1))});')
        elif xo==144 and not (w&0x801): # mtcrf and mtocrf
            fxm=(w>>12)&255
            if w&0x100000 and (not fxm or fxm&(fxm-1)):
                fail('mtocrf requires a single CR field')
            mask=sum(15<<(i*4) for i in range(8) if fxm & (1<<i))
            return straight(f's->cr=(s->cr&~UINT32_C({mask}))|((uint32_t){t}&UINT32_C({mask}));')
        else:fail('unsupported op31')
        return straight(body+(cr0(dest) if rc else ''))
    if op in (10,11) and not (w & 0x00400000):
        crf=(w>>23)&7; bits=64 if w&0x00200000 else 32
        v=signed(imm,16) if op==11 else imm
        return straight(f'set_cr(s,{crf},{a},{u64(v)},{bits},{int(op==11)});')
    if op in D_MEMORY:
        return memory(D_MEMORY[op],f'{z}+{u64(signed(imm,16))}')
    if op in (58,62):
        form=DS_MEMORY.get((op,w&3))
        if form is None:fail('unsupported DS subopcode')
        return memory(form,f'{z}+{u64(signed(imm&~3,16))}')
    if w==0x4c00012c:
        return straight('/* ordering is already serial in the homebrew runtime */')
    if op==19:
        xo=(w>>1)&1023
        logic={257:'x&y',129:'x&(y^1u)',289:'(x^y)^1u',225:'(x&y)^1u',
               33:'(x|y)^1u',449:'x|y',417:'x|(y^1u)',193:'x^y'}
        if xo in logic:
            if rc:fail('reserved condition-register logic bit')
            dst,left,right=31-rt,31-ra,31-rb
            body=f'uint32_t x=(s->cr>>{left})&1u,y=(s->cr>>{right})&1u;'
            return straight(body+f's->cr=(s->cr&~UINT32_C({1<<dst}))|(({logic[xo]})<<{dst});')
        if xo==0:
            if rc or (rt&3) or (ra&3) or rb:fail('reserved mcrf bits')
            dst,src=4*(7-(rt>>2)),4*(7-(ra>>2))
            return straight(f'uint32_t field=(s->cr>>{src})&15u;'
                            f's->cr=(s->cr&~UINT32_C({15<<dst}))|(field<<{dst});')
    if op in (16,18,19):
        link=f's->lr={u64(fall)};' if rc else ''
        if op not in (16,18):
            xo=(w>>1)&1023
            if xo not in (16,528) or (w&0xe000):fail('unsupported XL branch')
            if xo==528 and not rt&4:fail('bcctr must not decrement CTR')
            original='s->lr' if xo==16 else 's->ctr'
            pre=f'uint64_t target={original}&~UINT64_C(3);';target='target';edges=[]
        else:
            disp=signed(w & (0xfffc if op==16 else 0x03fffffc),16 if op==16 else 26)
            address=disp if w&2 else pc+disp
            target=u64(address);pre='';edges=[address & ((1<<64)-1)]
            if op==18:return f'{link}s->pc={target};',edges+([fall] if rc else [])
        bo=rt;bi=ra
        if bo&20==20:
            return f'{pre}{link}s->pc={target};',edges+([fall] if rc else [])
        dec='' if bo&4 else 's->ctr--;'
        ctrtest='1' if bo&4 else ('s->ctr==0' if bo&2 else 's->ctr!=0')
        crtest='1' if bo&16 else f'((s->cr>>{31-bi})&1u)=={int(bool(bo&8))}'
        return f'{pre}{dec}{link}s->pc=(({ctrtest})&&({crtest}))?{target}:{u64(fall)};',edges+[fall]
    if w==0x44000002:
        return (f'int sr=syscall?syscall(s,context):PPU_SYSCALL;'
                f'if(sr!=PPU_OK && sr!=PPU_YIELD)return PPU_SYSCALL; '
                f'{nxt} if(sr==PPU_YIELD)return PPU_YIELD;'),[fall]
    fail('unsupported instruction')

PROLOGUE = """/* Generated from a readable homebrew ELF. Do not edit. */
#include "ppu.h"
static inline void set_cr(PpuState *s,unsigned field,uint64_t a,uint64_t b,unsigned bits,int sign_cmp){
 uint64_t mask=bits==32?UINT32_MAX:UINT64_MAX;
 uint64_t bias=sign_cmp?(UINT64_C(1)<<(bits-1)):0;
 a=(a&mask)^bias;b=(b&mask)^bias;
 unsigned shift=(7-field)*4; uint32_t c=(a<b?8u:(a>b?4u:2u))|(uint32_t)((s->xer>>31)&1);
 s->cr=(s->cr&~(15u<<shift))|(c<<shift);
}
"""
ROTATE64 = """static inline uint64_t rotate64(uint64_t x,unsigned n){
 return (x<<n)|(x>>((64-n)&63));
}"""
REVERSE_BYTES = """static inline uint64_t reverse_bytes(uint64_t value,unsigned width){
 uint64_t out=0;
 for(unsigned i=0;i<width;i++,value>>=8)out=(out<<8)|(value&UINT64_C(255));
 return out;
}"""
ALGEBRAIC_RIGHT = """static inline uint64_t algebraic_right(PpuState *s,uint64_t value,unsigned bits,unsigned n){
 uint64_t mask=bits==32?UINT32_MAX:UINT64_MAX;
 uint64_t x=value&mask, sign=x&(UINT64_C(1)<<(bits-1)),result,ca=0;
 if(n>=bits){result=sign?UINT64_MAX:0;ca=!!sign;}
 else{
  result=x>>n;
  if(sign){result|=~(mask>>n);ca=(x&((UINT64_C(1)<<n)-1))!=0;}
 }
 s->xer=(s->xer&~UINT64_C(0x20000000))|(ca<<29);
 return result;
}"""
LEADING_ZEROS = """static inline unsigned leading_zeros(uint64_t value,unsigned width){
 uint64_t bit=UINT64_C(1)<<(width-1);unsigned count=0;
 for(;bit && !(value&bit);bit>>=1)++count;
 return count;
}"""
WORD_ROTATE = """static inline uint64_t word_rotate(uint64_t x,unsigned n){
 uint32_t w=(uint32_t)x, r=(uint32_t)((w<<n)|(w>>((32-n)&31)));
 return ((uint64_t)r<<32)|r;
}"""
SIGN_EXTEND = """static inline uint64_t sign_extend(uint64_t x,unsigned n){
 uint64_t bias=UINT64_C(1)<<(n-1), mask=(bias<<1)-1;
 return ((x&mask)^bias)-bias;
}"""
ADD_FLAGS = """static inline uint64_t add_flags(PpuState *s,uint64_t a,uint64_t b,
  unsigned carry,unsigned write_carry,unsigned write_ov){
 uint64_t sum=a+b, result=sum+carry;
 if(write_carry) s->xer=(s->xer&~UINT64_C(0x20000000)) |
  ((sum<a || result<sum)?UINT64_C(0x20000000):0);
 if(write_ov){
  s->xer&=~UINT64_C(0x40000000);
  if(((~(a^b)&(a^result))>>63)!=0) s->xer|=UINT64_C(0xc0000000);
 }
 return result;
}"""

DIVIDE_FIXED = """static inline uint64_t divide_fixed(PpuState *s,uint64_t a,uint64_t b,
  unsigned bits,int signed_div,int oe){
 const uint64_t mask=bits==32?UINT32_MAX:UINT64_MAX;
 const uint64_t sign=UINT64_C(1)<<(bits-1);
 a&=mask;b&=mask;
 const int overflow=!b || (signed_div && a==sign && b==mask);
 uint64_t q=0; /* Architecturally undefined quotient: keep the narrow host model deterministic. */
 if(!overflow){
  const int an=signed_div && (a&sign)!=0, bn=signed_div && (b&sign)!=0;
  /* Divide unsigned magnitudes, so host signed overflow is impossible. */
  q=(an?(-a&mask):a)/(bn?(-b&mask):b);
  if(an!=bn)q=-q&mask;
 }
 if(oe){
  s->xer&=~UINT64_C(0x40000000);
  if(overflow)s->xer|=UINT64_C(0xc0000000);
 }
 return q;
}"""

def generate(raw, extra_entries=(), symbols=(), entry_format='auto', opd_roots=(), import_sysfs=False, import_homebrew=False, static_tls=False):
    seg,entry,toc,env,fetch,abi,resolve,tls=read_elf(raw,entry_format,static_tls)
    if len(opd_roots)>256:raise InputError('too many explicit OPD32 roots')
    imported=bind_imports(raw,seg,fetch,Segment,InputError,import_homebrew) if import_sysfs or import_homebrew else []
    decoded=[compact_opd(fetch,addr)[0] for addr in opd_roots]
    if any(pc%4 for pc in extra_entries):raise InputError('misaligned extra code entry')
    pending=deque([entry,*extra_entries,*imported,*decoded,*symbol_roots(raw,symbols,resolve)]); compiled={}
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
    out+=[' default:return PPU_BAD_PC;}}}', 'int ppu_session_open(PpuSession *g){',
          ' if(!g||g->opened)return PPU_STATE;', ' PpuState *s=&g->cpu;int rc;']
    for i,ss in enumerate(seg):
        img=f'image{i}' if ss.data else 'NULL'
        out.append(f' if((rc=ppu_map(s,{ss.base}u,{ss.size}u,{ss.flags}u,{img},{len(ss.data)}u)))goto done;')
    out += [f' if((rc=ppu_map(s,{STACK}u,{STACK_SIZE}u,6,NULL,0)))goto done;',
            f' s->r[1]={u64(STACK+STACK_SIZE-0x100)};s->r[2]={u64(toc)};s->r[11]={u64(env)};',
            f' s->r[12]={u64(entry if abi==2 else 0)};s->r[13]={u64(tls+TLS_TP_OFFSET if tls else 0)};',
            f' s->pc={u64(entry)};s->lr={u64(RETURN)};g->opened=1;return PPU_OK;',
            'done: ppu_session_close(g);return rc;}',
            'int ppu_session_step(PpuSession *g,uint64_t budget,uint64_t *result,PpuSyscall syscall,void *context){',
            ' if(!g||!g->opened)return PPU_STATE;',
            ' if(!g->terminal){g->status=execute(&g->cpu,budget,syscall,context);',
            '  g->terminal=g->status!=PPU_BUDGET && g->status!=PPU_YIELD;}',
            ' if(result)*result=g->cpu.r[3];',
            ' return g->status;}',
            'int ppu_guest_run(uint64_t budget,uint64_t *result,PpuSyscall syscall,void *context){',
            ' PpuSession g={0};int rc=ppu_session_open(&g);',
            ' if(!rc)rc=ppu_session_step(&g,budget,result,syscall,context);',
            ' ppu_session_close(&g);return rc;}',
            'int ppu_demo_run(uint64_t budget,uint64_t *result){return ppu_guest_run(budget,result,NULL,NULL);}', '']
    # set_cr can be unused for extremely small guests.
    if not any('set_cr(' in b for b in compiled.values()):
        out[0]=PROLOGUE.split('static inline')[0]
    if any('sign_extend(' in b for b in compiled.values()):out.insert(1,SIGN_EXTEND)
    if any('add_flags(' in b for b in compiled.values()):out.insert(1,ADD_FLAGS)
    if any('divide_fixed(' in b for b in compiled.values()):out.insert(1,DIVIDE_FIXED)
    if any('reverse_bytes(' in b for b in compiled.values()):out.insert(1,REVERSE_BYTES)
    if any('algebraic_right(' in b for b in compiled.values()):out.insert(1,ALGEBRAIC_RIGHT)
    if any('leading_zeros(' in b for b in compiled.values()):out.insert(1,LEADING_ZEROS)
    if any('word_rotate(' in b for b in compiled.values()):out.insert(1,WORD_ROTATE)
    if any('rotate64(' in b for b in compiled.values()):out.insert(1,ROTATE64)
    if any('s->f[' in b for b in compiled.values()):out.insert(1,'#include "ppu_fpu.h"')
    if any('ppu_vmx_' in b for b in compiled.values()):out.insert(1,'#include "ppu_vmx.h"')
    return '\n'.join(out)

def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('elf',type=Path);ap.add_argument('-o','--output',type=Path,required=True)
    ap.add_argument('--code-entry', action='append', default=[], type=lambda s: int(s,0),
                    help='add a known indirect branch target at translation time; repeatable')
    ap.add_argument('--code-symbol', action='append', default=[],
                    help='add an indirect-call target by ELF function symbol; repeatable')
    ap.add_argument('--entry-format',choices=['auto','opd32'],default='auto',
                    help='explicitly interpret e_entry as a big-endian {u32 PC,u32 TOC} descriptor')
    ap.add_argument('--opd32-root',action='append',default=[],type=lambda s:int(s,0),
                    help='compile the code target of an additional known compact descriptor (repeatable)')
    ap.add_argument('--bind-sysfs',action='store_true',
                    help='bind supported sys_fs imports from a sectioned homebrew .lib.stub table offline')
    ap.add_argument('--bind-homebrew',action='store_true',
                    help='bind the supported sys_fs, sys_io, cellGcmSys and cellAudio functions in sectioned ordinary ELFs')
    ap.add_argument('--static-tls',action='store_true',
                    help='one statically linked local-exec TLS block in an explicit CELL OPD32 guest; no TLS runtime')
    args=ap.parse_args()
    try:
        with args.elf.open('rb') as f:raw=f.read(MAX_INPUT+1)
        code=generate(raw,args.code_entry,args.code_symbol,args.entry_format,args.opd32_root,args.bind_sysfs,args.bind_homebrew,args.static_tls)
        args.output.write_text(code,encoding='utf-8')
    except (OSError,InputError) as exc:ap.exit(2,f'ppu-aot: {exc}\n')
if __name__=='__main__':main()
