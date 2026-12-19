"""Construct the original scene fixture's minimal named import record, not an SDK."""
import struct

def tables(data,pad=False,gcm=False):
    base=0x20000
    data=bytearray(data)
    def append(blob,alignment=4):
        data.extend(bytes(-len(data)%alignment));off=len(data);data.extend(blob);return off
    records=[]; slots={}
    def add_module(name,functions):
        name_off=append(name)
        ids=append(struct.pack('>'+str(len(functions))+'I',*(nid for _,nid in functions)))
        first=append(bytes(len(functions)*4))
        for i,(fn,_) in enumerate(functions):slots[fn]=first+i*4
        records.append(struct.pack('>IHH9I',0x2c000001,9,len(functions),0,0,base+name_off,base+ids,base+first,0,0,0,0))
    add_module(b'sys_fs\0',[(801,0x718bf5f8),(802,0x4d5ff8e2),(804,0x2cb51f0d)])
    if pad:add_module(b'sys_io\0',[('init',0x1cf98800),('poll',0x8b72cda1),('end',0x4d9b75d5)])
    if gcm:add_module(b'cellGcmSys\0',[('gcm_init',0x15bae46b),('control',0xa547adde),('offset',0x21ac3697)])
    table=append(b''.join(records))
    return bytes(data),slots,table

def sectioned(raw,table,record_count=1):
    blob=bytearray(raw)
    # Fixture helper puts its runtime RW payload in the second program header.
    offset=struct.unpack_from('>Q',blob,64+56+8)[0]+table
    names=b'\0.shstrtab\0.lib.stub\0'; names_off=len(blob);blob.extend(names)
    blob.extend(bytes(-len(blob)%8));shoff=len(blob)
    fmt='>IIQQQQIIQQ'
    blob.extend(bytes(64))
    blob.extend(struct.pack(fmt,1,3,0,0,names_off,len(names),0,0,1,0))
    blob.extend(struct.pack(fmt,names.index(b'.lib.stub'),1,2,0x20000+table,offset,44*record_count,0,0,4,0))
    struct.pack_into('>Q',blob,40,shoff);struct.pack_into('>HHH',blob,58,64,3,1)
    return bytes(blob)
