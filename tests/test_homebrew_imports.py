"""Original sectioned ELF regressions: no executable or import data from games."""
from pathlib import Path
import struct
import sys
import unittest
ROOT=Path(__file__).resolve().parents[1]
sys.path[:0]=[str(ROOT/'ios'),str(ROOT/'tools')]
from make_scene_demo import program
from ppu_aot import generate,InputError

class ImportTables(unittest.TestCase):
    def setUp(self):
        self.raw=program(streaming=True,external=True,fifo=True,opd32=True,imports=True)
        sh=struct.unpack_from('>Q',self.raw,40)[0]
        self.rec=struct.unpack_from('>Q',self.raw,sh+2*64+24)[0]
        self.rw=struct.unpack_from('>Q',self.raw,64+56+8)[0]

    def reject(self,offset,format,value,msg):
        data=bytearray(self.raw);struct.pack_into(format,data,offset,value)
        with self.assertRaisesRegex(InputError,msg):
            generate(data,entry_format='opd32',import_sysfs=True)

    def test_unambiguous_supported_imports_are_opt_in(self):
        buf=bytearray(self.raw)
        bound=generate(buf,entry_format='opd32',import_sysfs=True)
        self.assertEqual(buf,self.raw)
        self.assertNotEqual(bound,generate(buf,entry_format='opd32'))
        self.assertIn('0xdf',bound)

    def test_bad_records_are_refused_before_emission(self):
        self.reject(self.rec,'>I',0x2c001111,'unsupported function import')
        self.reject(self.rec+6,'>H',129,'unsupported function import')
        self.reject(self.rec+8,'>I',1,'unsupported function import')
        self.reject(self.rec+20,'>I',0x20001,'misaligned import')
        self.reject(self.rec+24,'>I',0x10000,'suitable file-backed')
        self.reject(self.rec+24,'>I',0xfffffffc,'suitable file-backed')
        id_addr=struct.unpack_from('>I',self.raw,self.rec+20)[0]
        self.reject(self.rw+id_addr-0x20000,'>I',0xdeadbeef,'unsupported sys_fs import')

    def test_sections_are_required_and_bounded(self):
        self.reject(60,'>H',5000,'bounded ELF section table')
        sh=struct.unpack_from('>Q',self.raw,40)[0]
        self.reject(sh+2*64+32,'>Q',45,'unsupported .lib.stub')
        self.reject(sh+2*64+24,'>Q',self.rec+4,'inconsistent .lib.stub')

    def test_modules_do_not_share_nid_or_slot_namespaces(self):
        raw=program(streaming=True,external=True,fifo=True,opd32=True,imports=True,pad=True)
        with self.assertRaisesRegex(InputError,'unsupported import module'):
            generate(raw,entry_format='opd32',import_sysfs=True)
        def make():return generate(data,entry_format='opd32',import_homebrew=True)
        data=bytearray(raw)
        self.assertIn('0xdf',make())
        sh=struct.unpack_from('>Q',raw,40)[0]
        first=struct.unpack_from('>Q',raw,sh+2*64+24)[0]; second=first+44
        # Give the IO module a known FS NID. Accepting NIDs globally would pass.
        off=struct.unpack_from('>Q',raw,64+56+8)[0]+struct.unpack_from('>I',raw,second+20)[0]-0x20000
        struct.pack_into('>I',data,off,0x718bf5f8)
        with self.assertRaisesRegex(InputError,'unsupported sys_io import'):make()
        data=bytearray(raw)
        data[second+24:second+28]=raw[first+24:first+28]
        with self.assertRaisesRegex(InputError,'overlapping import slots'):make()
