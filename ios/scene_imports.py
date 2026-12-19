"""Construct the original scene fixture's minimal named import record, not an SDK."""
import struct

def tables(data):
    base=0x20000
    data=bytearray(data)
    def append(blob,alignment=4):
        data.extend(bytes(-len(data)%alignment));off=len(data);data.extend(blob);return off
    name=append(b'sys_fs\0')
    ids=append(struct.pack('>III',0x718bf5f8,0x4d5ff8e2,0x2cb51f0d))
    slots=append(bytes(12))
    table=append(struct.pack('>IHH9I',0x2c000001,9,3,0,0,base+name,base+ids,base+slots,0,0,0,0))
    return bytes(data),slots,table

def sectioned(raw,table):
    blob=bytearray(raw)
    # Fixture helper puts its runtime RW payload in the second program header.
    offset=struct.unpack_from('>Q',blob,64+56+8)[0]+table
    names=b'\0.shstrtab\0.lib.stub\0'; names_off=len(blob);blob.extend(names)
    blob.extend(bytes(-len(blob)%8));shoff=len(blob)
    fmt='>IIQQQQIIQQ'
    blob.extend(bytes(64))
    blob.extend(struct.pack(fmt,1,3,0,0,names_off,len(names),0,0,1,0))
    blob.extend(struct.pack(fmt,names.index(b'.lib.stub'),1,2,0x20000+table,offset,44,0,0,4,0))
    struct.pack_into('>Q',blob,40,shoff);struct.pack_into('>HHH',blob,58,64,3,1)
    return bytes(blob)
