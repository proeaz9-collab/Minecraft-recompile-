"""Offline allowlisted function import binding for ordinary, sectioned homebrew ELFs."""
import struct

STUB_BASE=0xdfe00000
# Public sys_fs NIDs. Writes require an explicitly attached host save slot.
FS={0x718bf5f8:801,0x4d5ff8e2:802,0xecdcf2ab:803,0x2cb51f0d:804,0x3f61245c:805,0x5c74903d:806,
    0xff42dcc3:807,0x7de6dced:808,0xef3efa34:809,0xa397d042:818}

# These private trap numbers connect generated guest thunks to the host pad
# and GCM adapters. They are deliberately NOT presented as guest-visible LV2 numbers.
GCM={0x15bae46b:0x4b00,0xa547adde:0x4b01,0x21ac3697:0x4b02,
     0xe315a0b2:0x4b03,0xa53d12ae:0x4b04,0xdc09357e:0x4b05,0x93806525:0x4b06,
     0x72a577ce:0x4b07,0xb2e761d4:0x4b08}
PAD={0x1cf98800:0x4a00,0x8b72cda1:0x4a01,0x4d9b75d5:0x4a02,0xa703a51d:0x4a03}
# Public cellAudio NIDs, private traps for the bounded stereo output profile.
AUDIO={0x0b168f92:0x4c00,0xca5ac370:0x4c01,0xcd7bc431:0x4c02,
       0x89be28f2:0x4c03,0x5b1e2c73:0x4c04,0x4129fe2d:0x4c05,0xdab029aa:0x4c06}

def bind_imports(raw,segments,fetch,segment_type,error,with_io=False):
    """Validate the entire table before publishing any patched loader image."""
    modules={b'sys_fs\0':FS}
    if with_io:modules.update({b'sys_io\0':PAD,b'cellGcmSys\0':GCM,b'cellAudio\0':AUDIO})
    shoff=struct.unpack_from('>Q',raw,40)[0]
    stride,count,names_idx=struct.unpack_from('>HHH',raw,58)
    if not shoff or stride!=64 or not 0<names_idx<count<=4096 or shoff+stride*count>len(raw):
        raise error('sys_fs binding requires a normal bounded ELF section table')
    def section(i):
        return struct.unpack_from('>IIQQQQIIQQ',raw,shoff+i*stride)
    _,kind,_,_,offset,n,*_=section(names_idx)
    if kind!=3 or not n or offset+n>len(raw):raise error('bad section-name string table')
    names=raw[offset:offset+n]
    records=None
    for i in range(1,count):
        key,kind,flags,addr,off,n,*_=section(i)
        if key>=len(names):raise error('bad section name offset')
        if not names.startswith(b'.lib.stub\0',key):continue
        if records is not None or kind!=1 or not flags&2 or addr%4 or not 0<n<=44*16 or n%44 or off+n>len(raw):
            raise error('unsupported .lib.stub section')
        records=fetch(addr,n,4)
        if records!=raw[off:off+n]:raise error('inconsistent .lib.stub file mapping')
    if records is None:raise error('no .lib.stub import table')
    bindings={}
    for i in range(0,len(records),44):
        tag,attrs,total,z1,z2,name,ids,slots,z3,z4,z5,z6=struct.unpack_from('>IHH9I',records,i)
        if (tag,attrs)!=(0x2c000001,9) or any((z1,z2,z3,z4,z5,z6)) or not 0<total<=128-len(bindings):
            raise error('unsupported function import record')
        # Module strings have different lengths, must end in NUL, and may
        # terminate at the last byte of a file-backed mapping.
        label=bytearray()
        for j in range(32):
            byte=fetch(name+j,1,4)[0];label.append(byte)
            if byte==0:break
        module=bytes(label)
        if module not in modules:raise error('unsupported import module')
        if ids%4 or slots%4:raise error('misaligned import table')
        tags=struct.unpack('>'+str(total)+'I',fetch(ids,4*total,4))
        fetch(slots,4*total,6) # mutable, initialized and non-executable
        for j,nid in enumerate(tags):
            slot=slots+j*4
            if slot in bindings:raise error('overlapping import slots')
            if nid not in modules[module]:
                raise error(f'unsupported {module[:-1].decode()} import 0x{nid:08x}')
            bindings[slot]=modules[module][nid]
    used=sorted(set(bindings.values()))
    addresses={op:STUB_BASE+n*64 for n,op in enumerate(used)}
    image=bytearray(64*len(used))
    if len(segments)>=63 or sum(s.size for s in segments)+len(image)>64*1024*1024:
        raise error('import mapping exceeds guest mapping limits')
    if any(s.base<STUB_BASE+len(image) and s.base+s.size>STUB_BASE for s in segments):
        raise error('reserved import descriptor range overlaps PT_LOAD')
    for op,base in addresses.items():
        # Compact descriptor, then straight-line PPC instructions. Open uses the
        # library's five args; adapt to the syscall's extra mode parameter.
        code=[0x39070000,0x38e60000,0x38c00000] if op==801 else []
        code.extend([0x39600000|op,0x44000002,0x4e800020])
        words=[base+8,0,*code]
        struct.pack_into('>'+str(len(words))+'I',image,base-STUB_BASE,*words)
    for s in segments:
        local=[(a-s.base,op) for a,op in bindings.items() if s.base<=a<s.base+len(s.data)]
        if not local:continue
        blob=bytearray(s.data)
        for pos,op in local:struct.pack_into('>I',blob,pos,addresses[op])
        s.data=bytes(blob)
    segments.append(segment_type(STUB_BASE,len(image),5,bytes(image)))
    return [addr+8 for addr in addresses.values()]
