"""Source-and-run tests: only synthetic programs authored here."""
import os
import shlex
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import unittest
ROOT=Path(__file__).resolve().parents[1]
sys.path[:0]=[str(ROOT/'examples'),str(ROOT/'tools')]
from make_demo import fixture
from ppu_aot import generate, InputError

def d(op,rt,ra,imm):return op<<26|rt<<21|ra<<16|(imm&65535)
def xo(dst,a,b,x,rc=0):return 31<<26|dst<<21|a<<16|b<<11|x<<1|rc
BLR=0x4e800020
CC=shlex.split(os.environ.get('CC','cc'))
HOST_RUNNER=shlex.split(os.environ.get('PPU_TEST_RUNNER',''))

class PpuTests(unittest.TestCase):
    def run_guest(self,elf,budget=10000,hook='NULL',extra=()):
        with tempfile.TemporaryDirectory() as tmp:
            t=Path(tmp); (t/'guest.c').write_text(generate(elf,extra))
            host='#include "ppu.h"\n#include <stdio.h>\n#include <inttypes.h>\n'
            if hook!='NULL':host+='static int hook(PpuState *s,void *ctx){(void)ctx;s->r[3]+=s->r[11];return 0;}\n'
            host+=('int main(void){uint64_t r=0;int rc=ppu_guest_run(%d,&r,%s,NULL);'
                   'printf("%%d %%" PRIu64 "\\n",rc,r);return 0;}'%(budget,hook))
            (t/'main.c').write_text(host+'\n')
            subprocess.run([*CC,'-std=c11','-Wall','-Wextra','-Werror','-pedantic',
                           '-I',str(ROOT/'runtime'),str(t/'guest.c'),str(ROOT/'runtime/ppu.c'),
                           str(t/'main.c'),'-lm','-o',str(t/'host')],check=True)
            return tuple(map(int,subprocess.check_output([*HOST_RUNNER,str(t/'host')]).split()))
    def test_word_rotate_wrap_insert_and_variable_count(self):
        def m(op,rs,ra,n,b,e):return op<<26|rs<<21|ra<<16|n<<11|b<<6|e<<1
        # A wrapping word mask in 64-bit mode can include the upper GPR.
        self.assertEqual(self.run_guest(fixture([d(14,4,0,-1),m(21,4,3,0,31,0),BLR])),
                         (0,0xffffffff80000001))
        # Insertion preserves untouched high bits of old destination.
        self.assertEqual(self.run_guest(fixture([d(14,3,0,-1),d(14,4,0,0),m(20,4,3,0,8,15),BLR])),
                         (0,0xffffffffff00ffff))
        self.assertEqual(self.run_guest(fixture([d(14,4,0,3),d(14,3,0,33),m(23,4,3,3,0,31),BLR])),
                         (0,6))

    def test_signed_multiply_immediate_with_r0_and_wrap(self):
        for left,right in ((3,-14),(-9,-32768),(0,32767),(0x7fffffffffffffff,3)):
            data=(left&((1<<64)-1)).to_bytes(8,'big')
            words=[d(15,4,0,2),d(58,0,4,0),d(7,3,0,right),BLR]
            self.assertEqual(self.run_guest(fixture(words,data)),(0,(left*right)&((1<<64)-1)))

    def test_integer_divide_width_and_sign(self):
        def check(op,a,b,want):
            data=(a&((1<<64)-1)).to_bytes(8,'big')+(b&((1<<64)-1)).to_bytes(8,'big')
            insn=[d(15,4,0,2),d(58,5,4,0),d(58,6,4,8),xo(3,5,6,op),BLR]
            self.assertEqual(self.run_guest(fixture(insn,data)),(0,want))
        check(491,0xff00aa00ffffffa3,0xaaccbb000000000a,0xfffffff7)
        check(459,0xf0000037,0x100000010,0x0f000003)
        check(489,-47000000019,1000000000,2**64-47)
        check(457,0xf200000000000007,16,0x0f20000000000000)
        check(489,2**63,2**64-1,0) # project-defined result for the undefined quotient
        check(491,2**31,2**64-1,0)
        check(459,41,0x100000000,0) # divisor truncates to zero for word form

    def test_integer_divide_overflow_record_and_sticky_flags(self):
        carry=[d(15,5,0,0x2000),xo(5,1,0,467)]
        arg=[d(14,6,0,-93),d(14,7,0,0),d(14,8,0,10)]
        err=xo(9,6,7,489+512,1)
        valid=xo(9,6,8,489+512,1)
        xer=xo(3,1,0,339); cr=xo(3,0,0,19)
        self.assertEqual(self.run_guest(fixture(carry+arg+[err,xer,BLR])),(0,0xe0000000))
        self.assertEqual(self.run_guest(fixture(carry+arg+[err,valid,xer,BLR])),(0,0xa0000000))
        self.assertEqual(self.run_guest(fixture(carry+arg+[err,valid,cr,BLR])),(0,0x90000000))
        plain=xo(9,6,7,489)
        self.assertEqual(self.run_guest(fixture(carry+arg+[plain,xer,BLR])),(0,0x20000000))
        # The record form compares even the unsigned 64-bit result like a signed value.
        unsigned_record=[d(14,6,0,-1),d(14,8,0,1),xo(9,6,8,457,1),cr,BLR]
        self.assertEqual(self.run_guest(fixture(unsigned_record)),(0,0x80000000))

    def test_endian_reversed_memory_and_protection(self):
        for width,ld,st in ((2,790,918),(4,534,662)):
            values=bytes.fromhex('dead8f230f7183f3')
            init=[d(15,4,0,2),d(14,5,0,2)]
            self.assertEqual(self.run_guest(fixture(init+[xo(3,4,5,ld),BLR],values)),
                             (0,int.from_bytes(values[2:2+width],'little')))
            # Normal BE reload must see only the selected span replaced; 16-bit writes
            # leave the other six bytes untouched. RA=0 is encoded base zero.
            store=[d(15,4,0,2),d(14,4,4,2),d(15,3,0,0x1234),
                   d(24,3,3,0xeea5),xo(3,0,4,st),d(15,4,0,2),d(58,3,4,0),BLR]
            new=values[:2]+(0x1234eea5&((1<<(8*width))-1)).to_bytes(width,'little')+values[2+width:]
            self.assertEqual(self.run_guest(fixture(store,values)),(0,int.from_bytes(new,'big')))
            self.assertEqual(self.run_guest(fixture([d(15,4,0,1),xo(3,0,4,st),BLR]))[0],3)
            self.assertEqual(self.run_guest(fixture([d(15,4,0,2),d(14,4,4,63),xo(3,0,4,ld),BLR]))[0],3)
            self.assertEqual(self.run_guest(fixture([d(15,4,0,2),d(14,4,4,63),xo(3,0,4,st),BLR]))[0],3)
            for op in (ld,st):
                with self.assertRaises(InputError):
                    generate(fixture([xo(3,4,5,op,1),BLR]))

    def test_cache_block_zero_index_flags_and_protection(self):
        init=[d(15,4,0,2),d(14,5,0,165),d(14,0,0,192)]
        data=bytes([0xa5])*384
        for offset,wanted in ((127,0xa5),(128,0),(255,0),(256,0xa5)):
            with self.subTest(offset=offset):
                program=init+[xo(0,4,5,1014),d(34,3,4,offset),BLR]
                self.assertEqual(self.run_guest(fixture(program,data)),(0,wanted))
        base_zero=[d(14,5,4,165),xo(0,0,5,1014),d(34,3,4,128),BLR]
        self.assertEqual(self.run_guest(fixture(init+base_zero,data)),(0,0))
        self.assertEqual(self.run_guest(fixture(init+[xo(0,4,5,1014),BLR],data[:170]))[0],3)
        self.assertEqual(self.run_guest(fixture([d(15,5,0,1),xo(0,0,5,1014),BLR]))[0],3)
        flags=[d(14,6,0,-1),(31<<26)|(6<<21)|(255<<12)|(144<<1),xo(6,1,0,467),
               xo(0,4,5,1014),xo(3,0,0,19),xo(7,1,0,339),xo(3,3,7,28),BLR]
        self.assertEqual(self.run_guest(fixture(init+flags,data)),(0,0xffffffff))
        for invalid in (xo(0,4,5,1014,1),xo(1,4,5,1014)):
            with self.assertRaisesRegex(InputError,'reserved dcbz'):
                generate(fixture([invalid,BLR],data))

    def test_vmx_align_down_and_vscr_layout(self):
        data=bytes(range(16))+bytes([0xff])*16
        # RA=0 ignores the nonzero r0; both effective addresses are unaligned.
        program=[d(14,0,0,16),d(15,4,0,2),d(14,4,4,7),xo(1,0,4,103),
                 d(14,5,4,24),xo(1,0,5,231),d(14,5,5,-15),d(58,3,5,0),BLR]
        self.assertEqual(self.run_guest(fixture(program,data)),
                         (0,int.from_bytes(data[:8],'big')))
        # Write all bits; only defined NJ/SAT may survive in the low word of v2.
        mtvscr=(4<<26)|(1<<11)|1604; mfvscr=(4<<26)|(2<<21)|1540
        state=[d(15,4,0,2),xo(1,0,4,103),mtvscr,mfvscr,xo(2,0,4,231)]
        self.assertEqual(self.run_guest(fixture(state+[d(58,3,4,0),BLR],bytes([255])*16)),(0,0))
        self.assertEqual(self.run_guest(fixture(state+[d(58,3,4,8),BLR],bytes([255])*16)),(0,0x10001))
        for ins in (mtvscr|(1<<21),mfvscr|(1<<11),(4<<26)|2047):
            with self.assertRaisesRegex(InputError,'VMX'):
                generate(fixture([ins,BLR]))

    def test_condition_logic_aliasing_routing_and_reserved_fields(self):
        def xl(t,a,b,x,tail=0):return 19<<26|t<<21|a<<16|b<<11|x<<1|tail
        cmp0=0x2c040002
        cmp1=cmp0|(1<<23)
        # compare 2 with 2 (CR0 EQ), and 2 with 2 (CR1 EQ);
        # xnor the two bits into CR0 EQ then move CR0 into CR7.
        prog=[d(14,4,0,2),cmp0,cmp1,xl(2,2,6,289),xl(28,0,0,0),
              (16<<26)|(12<<21)|(30<<16)|8,d(14,3,0,99),BLR]
        self.assertEqual(self.run_guest(fixture([d(14,3,0,42)]+prog)),(0,42))
        for bad in (xl(0,1,2,257,1),xl(1,0,0,0),xl(0,1,0,0),
                    xl(0,0,1,0),xl(0,0,0,0,1)):
            with self.assertRaises(InputError):
                generate(fixture([bad,BLR]))

    def test_mtocrf_single_field(self):
        mt=(31<<26)|(3<<21)|(144<<1)
        li, mf=d(14,3,0,-1),xo(3,0,0,19)
        self.assertEqual(self.run_guest(fixture([li,mt|(1<<20)|(32<<12),mf,BLR])),(0,0xf00000))
        for invalid in (0,3<<12,255<<12,(1<<12)|1,(1<<12)|(1<<11)):
            with self.assertRaises(InputError):
                generate(fixture([li,mt|(1<<20)|invalid,mf,BLR]))

    def test_signed_shift_edges_and_carry(self):
        get_xer=xo(3,1,0,339)
        base=[d(14,4,0,-8),d(14,5,0,32),xo(4,3,5,792)]
        self.assertEqual(self.run_guest(fixture(base+[BLR])),(0,2**64-1))
        self.assertEqual(self.run_guest(fixture(base+[get_xer,BLR])),(0,1<<29))
        # Right shift -8 by three loses only zeros; clear old CA.
        self.assertEqual(self.run_guest(fixture(base+[xo(4,3,3,824),get_xer,BLR])),(0,0))
        # The immediate doubleword form stores its sixth count bit next to Rc.
        self.assertEqual(self.run_guest(fixture([d(14,4,0,-1),xo(4,3,31,827,1),BLR])),(0,2**64-1))

    def test_count_leading_zeros_edge_cases(self):
        for op,width in ((26,32),(58,64)):
            self.assertEqual(self.run_guest(fixture([d(14,3,0,0),xo(3,3,0,op),BLR])),(0,width))
            with self.assertRaises(InputError):
                generate(fixture([xo(3,3,1,op),BLR]))

    def test_demo(self):self.assertEqual(self.run_guest(fixture()),(0,42))
    def test_descriptor_toc(self):
        self.assertEqual(self.run_guest(fixture([d(14,3,2,7),BLR],descriptor=True)),(0,0x20007))
    def test_bounds_and_bss(self):
        self.assertEqual(self.run_guest(fixture([d(15,4,0,2),d(32,3,4,60),BLR])),(0,0))
        self.assertEqual(self.run_guest(fixture([d(15,4,0,2),d(32,3,4,62),BLR]))[0],3)
    def test_permissions(self):
        self.assertEqual(self.run_guest(fixture([d(15,4,0,1),d(36,3,4,0),BLR]))[0],3)
    def test_budget(self):
        self.assertEqual(self.run_guest(fixture([0x48000000]),11),(1,0))
        self.assertEqual(self.run_guest(fixture([d(14,3,0,-1),BLR]),2),(0,2**64-1))
    def test_lr_call_return(self):
        # save caller LR in r9, bl the add-one routine, restore LR, return.
        words=[xo(9,8,0,339),d(14,3,0,41),0x4800000d,xo(9,8,0,467),BLR,d(14,3,3,1),BLR]
        self.assertEqual(self.run_guest(fixture(words)),(0,42))
    def test_ctr_loop(self):
        self.assertEqual(self.run_guest(fixture([d(14,4,0,3),xo(4,9,0,467),d(14,3,3,2),0x4200fffc,BLR])),(0,6))
    def test_signed_compare_indexed_cr(self):
        # cmpdi cr1,r3,0; blt cr1,+8 skips clearing r3.
        words=[d(14,3,0,-2),0x2ca30000,0x41840008,d(14,3,0,0),BLR]
        self.assertEqual(self.run_guest(fixture(words)),(0,2**64-2))
    def test_64bit_endian(self):
        words=[d(15,4,0,2),d(58,3,4,0),d(62,3,4,8),d(42,3,4,8),BLR]
        self.assertEqual(self.run_guest(fixture(words,bytes.fromhex('8001020304050607'))),(0,2**64-32767))
    def test_syscall(self):
        elf=fixture([d(14,3,0,32),d(14,11,0,10),0x44000002,BLR])
        self.assertEqual(self.run_guest(elf)[0],5)
        self.assertEqual(self.run_guest(elf,hook='hook'),(0,42))
    def test_unsupported_and_bad_branch(self):
        for words in ([0xffffffff],[0x4800f000],[d(58,3,2,1)]):
            with self.subTest(words=words),self.assertRaises(InputError):generate(fixture(words))
    def test_non_elf(self):
        for v in (b'',b'SCE\0'+bytes(100),b'\x7fELF'+bytes(100),fixture()[:100]):
            with self.subTest(size=len(v)),self.assertRaises(InputError):generate(v)
    def test_cell_segment_flags_are_narrow_not_generic_permissions(self):
        raw=bytearray(fixture([BLR],bytes(8)))
        # Compact descriptor in an ordinary tagged, initialized RO section.
        raw[7]=102;struct.pack_into('>Q',raw,24,0x20000)
        data_off=struct.unpack_from('>Q',raw,120+8)[0]
        struct.pack_into('>II',raw,data_off,0x10000,0)
        struct.pack_into('>I',raw,120+4,0x00400004)
        self.assertIn('ppu_session_open',generate(raw,entry_format='opd32'))
        for flag in (0x00400007,0x00400006,0x06600006,0x00800004):
            struct.pack_into('>I',raw,120+4,flag)
            with self.assertRaises(InputError):generate(raw,entry_format='opd32')
        struct.pack_into('>I',raw,120+4,0x00400004);raw[7]=0
        with self.assertRaises(InputError):generate(raw,entry_format='opd32')

    def test_invalid_segments(self):
        for off,fmt,v in [(64+4,'I',7),(120+16,'Q',0x10000),(120+16,'Q',2**32),
                           (120+32,'Q',20000),(120,'I',2),(64+48,'Q',511)]:
            x=bytearray(fixture());struct.pack_into('>'+fmt,x,off,v)
            with self.subTest(off=off),self.assertRaises(InputError):generate(x)
    def test_stack_frame_and_indirect_link(self):
        # Standard stack frame with preserved LR and an address taken via CTR.
        entry=0x10000
        body=[xo(0,8,0,339),d(62,0,1,16),d(62,1,1,-31),d(15,12,0,1),
              d(14,12,12,52),xo(12,9,0,467),0x4e800421,d(14,3,3,1),
              d(58,1,1,0),d(58,0,1,16),xo(0,8,0,467),d(24,0,0,0),BLR,
              d(14,3,0,41),BLR]
        self.assertEqual(self.run_guest(fixture(body),extra=[entry+52]),(0,42))
        self.assertEqual(self.run_guest(fixture(body))[0],2)
        with self.assertRaises(InputError):generate(fixture(body),[entry+53])
    def test_carry_signed_summary_overflow_and_cr(self):
        getxer=xo(3,1,0,339)
        compute_carry=[d(14,4,0,-1),d(12,4,4,1),
                       xo(3,0,0,138),BLR] # r0 is not a constant except in specified forms
        self.assertEqual(self.run_guest(fixture(compute_carry)),(0,1))
        # Build INT64_MAX and add 1 using addo.; signed overflow sets OV and sticky SO.
        words=[d(15,4,0,2),d(58,4,4,0),d(14,5,0,1),
               xo(6,4,5,266|512,1),xo(3,0,0,19),BLR]
        elf=fixture(words,bytes.fromhex('7fffffffffffffff'))
        self.assertEqual(self.run_guest(elf),(0,0x90000000)) # CR0 LT|SO
        words[-2]=getxer
        self.assertEqual(self.run_guest(fixture(words,bytes.fromhex('7fffffffffffffff'))),
                         (0,0xc0000000))
        words[-2:-2]=[xo(6,5,5,266|512,1)]
        self.assertEqual(self.run_guest(fixture(words,bytes.fromhex('7fffffffffffffff'))),
                         (0,0x80000000)) # OV clears, SO does not
    def test_mfocrf_invalid_fields(self):
        base=(31<<26)|(3<<21)|(1<<20)|(19<<1)
        for bad in (0,3<<12,255<<12,(1<<12)|1,(1<<12)|(1<<11)):
            with self.subTest(bad=bad),self.assertRaises(InputError):generate(fixture([base|bad,BLR]))

    def test_load_store_index_update_and_sign(self):
        words=[d(15,4,0,2),d(14,5,0,8),d(14,3,0,-7),
               xo(3,4,5,181),d(14,5,0,6),xo(3,4,5,375),BLR]
        self.assertEqual(self.run_guest(fixture(words)),(0,2**64-7))
        for instr in (d(33,4,4,4),d(63,4,0,1),d(62,2,0,1),0x4c000420):
            with self.subTest(instr=instr),self.assertRaises(InputError):generate(fixture([instr,BLR]))
    def test_cmpd_and_logical_shift_width(self):
        words=[d(14,4,0,-1),d(14,5,0,32),xo(4,3,5,24),BLR]
        self.assertEqual(self.run_guest(fixture(words)),(0,0))
        words[2]=xo(4,3,5,539)
        self.assertEqual(self.run_guest(fixture(words)),(0,2**32-1))
        # cmpd r4,r5; blt +8: signed compare differs from unsigned compare.
        words=[d(14,4,0,-1),d(14,5,0,4),xo(1,4,5,0),
               0x41800008,d(14,3,0,9),BLR]
        self.assertEqual(self.run_guest(fixture(words)),(0,0))
        words[2]=xo(1,4,5,32)
        self.assertEqual(self.run_guest(fixture(words)),(0,9))
    def test_conditional_lr_and_unconditional_bc(self):
        # bclr not taken, then unconditional bc jumps over unsupported data.
        words=[d(14,3,0,1),d(11,0,3,0),0x4d820020,0x42800008,0xffffffff,
               d(14,3,0,42),BLR]
        self.assertEqual(self.run_guest(fixture(words)),(0,42))
    def test_elfv2_global_entry_and_rotate(self):
        # Fixed instruction emitted by clang: rldicl r3,r6,62,2.
        raw=bytearray(fixture([d(14,6,0,168),0x78c3f082,BLR]))
        struct.pack_into('>I',raw,48,2)
        self.assertEqual(self.run_guest(raw),(0,42))
        raw=bytearray(fixture([d(14,3,12,0),BLR]))
        struct.pack_into('>I',raw,48,2)
        self.assertEqual(self.run_guest(raw),(0,0x10000))
        raw=bytearray(fixture([BLR],descriptor=True))
        struct.pack_into('>I',raw,48,2)
        with self.assertRaisesRegex(InputError,'aligned ELFv1 descriptor'):generate(raw)

    def test_symbol_roots_for_elfv1_descriptor(self):
        raw=bytearray(fixture([d(14,3,0,42),BLR],descriptor=True))
        strtab=b'\0sample\0'
        off=len(raw); raw.extend(strtab)
        sym=len(raw); raw.extend(bytes(24)+struct.pack('>IBBHQQ',1,0x12,0,1,0x20000,24))
        shoff=len(raw)
        fmt='>IIQQQQIIQQ'
        raw.extend(bytes(64)+struct.pack(fmt,0,3,0,0,off,len(strtab),0,0,1,0)
                   +struct.pack(fmt,0,2,0,0,sym,48,1,1,8,24))
        struct.pack_into('>Q',raw,40,shoff)
        struct.pack_into('>HH',raw,58,64,3)
        self.assertEqual(generate(raw,symbols=['sample']),generate(raw))
        with self.assertRaisesRegex(InputError,'missing or ambiguous'):generate(raw,symbols=['missing'])
        with self.assertRaisesRegex(InputError,'section table'):generate(raw[:shoff+70],symbols=['sample'])
        raw[sym+24:sym+28]=bytes.fromhex('ffffffff')
        with self.assertRaisesRegex(InputError,'name offset'):generate(raw,symbols=['sample'])
    def test_scalar_double_arithmetic_load_store(self):
        # Original raw encodings plus binary64 fixture, including FRC in fmul.
        def fx(t,a,b,c,n):return (63<<26)|(t<<21)|(a<<16)|(b<<11)|(c<<6)|(n<<1)
        words=[d(15,4,0,2),d(50,1,4,0),d(50,2,4,8),fx(3,1,2,0,20),
               fx(4,3,0,2,25),fx(5,4,2,0,18),fx(6,5,1,0,21),d(54,6,4,16),
               d(58,3,4,16),BLR]
        data=struct.pack('>dd',49.25,3.5)
        exp=struct.unpack('>Q',struct.pack('>d',95.0))[0]
        self.assertEqual(self.run_guest(fixture(words,data)),(0,exp))
        self.assertEqual(self.run_guest(fixture([d(15,4,0,3),d(50,1,4,0),BLR]))[0],3)

    def test_fused_double_precision_rounding_and_operand_alias(self):
        # FRT aliases FRC: all original inputs must be read before the store.
        def fused(op,a,c,b,rc=0,primary=63):
            instr=(primary<<26)|(2<<21)|(1<<16)|(3<<11)|(2<<6)|(op<<1)|rc
            words=[d(15,4,0,2),d(50,1,4,0),d(50,2,4,8),d(50,3,4,16),
                   instr,d(54,2,4,24),d(58,3,4,24),BLR]
            return fixture(words,struct.pack('>ddd',a,c,b))
        a,c=1+2**-27,1-2**-27
        for op,b,want in ((29,-1,-2**-54),(28,1,-2**-54),(31,-1,2**-54),(30,1,2**-54),
                          (30,1,-0.0)):
            with self.subTest(op=op,want=want):
                x,y=(1,1) if want==0 else (a,c)
                check=int.from_bytes(struct.pack('>d',want),'big')
                self.assertEqual(self.run_guest(fused(op,x,y,b)),(0,check))
        largest=float.fromhex('0x1.fffffffffffffp+1023')
        self.assertEqual(self.run_guest(fused(28,largest,2,largest)),(0,0x7fefffffffffffff))
        with self.assertRaisesRegex(InputError,'floating record'):
            generate(fused(29,a,c,-1,rc=1))
        with self.assertRaisesRegex(InputError,'floating record'):
            generate(fused(29,a,c,-1,rc=1,primary=59))

    def test_scalar_single_precision_rounds_and_rejects_out_of_profile_input(self):
        def one(op,a,b,c=0,narrow=False,rc=0,reserved=0):
            fB=0 if op==25 else 2
            fC=3 if op>=25 else 0
            opword=(59<<26)|(1<<21)|(1<<16)|(fB<<11)|(fC<<6)|(op<<1)|rc|reserved
            prog=[d(15,4,0,2),d(50,1,4,0),d(50,2,4,8),d(50,3,4,16)]
            if narrow:prog += [(63<<26)|(1<<21)|(1<<11)|(12<<1)] # frsp f1,f1
            prog += [opword,d(54,1,4,24),d(58,3,4,24),BLR]
            return fixture(prog,struct.pack('>ddd',a,b,c))
        for op,a,b,c,expected in (
            (21,1.0+2**-23,2**-24,0,1.0+2**-22),
            (20,1.0+2**-23,2**-24,0,1.0),
            (25,2**-149,0,3.0,3*2**-149),
            (18,7.0,3.0,0,float.fromhex('0x1.2aaaaap1')),
            (29,1+2**-13,-1.0,1-2**-13,-2**-26),
            (31,1+2**-13,-1.0,1-2**-13,2**-26),
            (30,1.0,1.0,1.0,-0.0),
        ):
            with self.subTest(op=op,expected=expected):
                want=int.from_bytes(struct.pack('>d',expected),'big')
                self.assertEqual(self.run_guest(one(op,a,b,c)),(0,want))
        for bad in (1.0+2**-24,2**-150,float.fromhex('0x1.fffffffffffffp1023')):
            self.assertEqual(self.run_guest(one(21,bad,1.0))[0],8)
        self.assertEqual(self.run_guest(one(21,1.0+2**-24,1.0,narrow=True)),
                         (0,0x4000000000000000))
        self.assertEqual(self.run_guest(one(29,1.0,0.0,1.0+2**-24))[0],8)
        with self.assertRaisesRegex(InputError,'floating record'):
            generate(one(21,1.0,1.0,rc=1))
        with self.assertRaisesRegex(InputError,'reserved floating arithmetic field'):
            generate(one(21,1.0,1.0,reserved=1<<6))

    def test_float_to_signed_doubleword_and_nearest_ties(self):
        def program(op,value,ra=0,rc=0):
            instr=(63<<26)|(1<<21)|(ra<<16)|(1<<11)|(op<<1)|rc
            words=[d(15,4,0,2),d(50,1,4,0),instr,d(54,1,4,8),d(58,3,4,8),BLR]
            return fixture(words,struct.pack('>d',value))
        mask=(1<<64)-1
        for op,value,want in (
            (814,2.5,2),(814,3.5,4),(814,-3.5,-4),(814,-2.5,-2),
            (815,-3.875,-3),(815,float.fromhex('0x1.00000002p32'),4294967298),
            (814,float.fromhex('0x1.fffffffffffffp62'),(1<<63)-1024),
            (815,float('inf'),(1<<63)-1),(814,float('-inf'),-(1<<63)),
            (815,float('nan'),-(1<<63)),(815,float.fromhex('0x1p63'),(1<<63)-1),
        ):
            with self.subTest(op=op,value=value):
                self.assertEqual(self.run_guest(program(op,value)),(0,want&mask))
        with self.assertRaisesRegex(InputError,'floating record'):
            generate(program(815,1.0,rc=1))
        with self.assertRaises(InputError):
            generate(program(814,1.0,ra=2))

    def test_fcmpu_unordered_and_toward_zero(self):
        addr=d(15,4,0,2)
        load=[addr,d(50,1,4,0),d(50,2,4,8)]
        cmp_insn=(63<<26)|(1<<16)|(2<<11) # fcmpu cr0,f1,f2
        self.assertEqual(self.run_guest(fixture(load+[cmp_insn,xo(3,0,0,19),BLR],
                                                struct.pack('>Qd',0x7ff8000000000001,1.0))),
                         (0,0x10000000))
        iwz=(63<<26)|(1<<21)|(1<<11)|(15<<1)
        instr=[addr,d(50,1,4,0),iwz,d(14,5,0,12),xo(1,4,5,983),d(42,3,4,14),BLR]
        self.assertEqual(self.run_guest(fixture(instr,struct.pack('>d',-42.8))),
                         (0,2**64-42))
        with self.assertRaisesRegex(InputError,'floating record'):
            generate(fixture([iwz|1,BLR]))
    def test_fp_single_memory_and_sign_bits(self):
        insn=[d(15,4,0,2),d(48,1,4,0), (63<<26)|(1<<21)|(1<<11)|(40<<1),
              d(53,1,4,4),d(32,3,4,0),BLR]
        self.assertEqual(self.run_guest(fixture(insn,struct.pack('>f',0.0))),(0,0x80000000))
    def test_reserve_store_and_barriers(self):
        # A real single-PPE LL/SC loop, including full and lightweight sync.
        addr=d(15,4,0,2)
        for width,loadop,storeop,resultop in ((4,20,150,32),(8,84,214,58)):
            with self.subTest(width=width):
                words=[addr,0x7c0004ac,xo(3,0,4,loadop),d(14,3,3,1),
                       xo(3,0,4,storeop,1),0x4082fff4,0x4c00012c,0x7c2004ac,
                       d(resultop,3,4,0),BLR]
                self.assertEqual(self.run_guest(fixture(words,(41).to_bytes(width,'big'))),(0,42))
    def test_reserve_invalidated_only_on_same_granule(self):
        # Use the pre-mapped stack to touch an address 128 bytes away.
        root=[d(14,4,1,0),xo(3,0,4,20),d(14,3,0,42)]
        finish=[xo(3,0,4,150,1),d(32,3,4,0),BLR]
        self.assertEqual(self.run_guest(fixture(root+[d(36,3,4,4)]+finish)),(0,0))
        self.assertEqual(self.run_guest(fixture(root+[d(36,3,4,128)]+finish)),(0,42))
        for address,want in ((127,0),(128,42)):
            zero=[d(14,5,0,address),xo(0,4,5,1014)]
            self.assertEqual(self.run_guest(fixture(root+zero+finish)),(0,want))
    def test_store_conditional_clears_reservation_and_checks_alignment(self):
        initial=[d(15,4,0,2),xo(3,0,4,20),d(14,3,0,42),xo(3,0,4,150,1)]
        stale=[d(14,3,0,3),xo(3,0,4,150,1),d(32,3,4,0),BLR]
        self.assertEqual(self.run_guest(fixture(initial+stale)),(0,42))
        unaligned=[d(14,4,4,1),xo(3,0,4,150,1),BLR]
        self.assertEqual(self.run_guest(fixture(initial+unaligned))[0],3)
    def test_compact_descriptor_bounds_and_abi_isolation(self):
        data=struct.pack('>II',0x10000,0x20000)
        raw=bytearray(fixture([BLR],data))
        struct.pack_into('>Q',raw,24,0x20000)
        self.assertIn('s->r[2]=UINT64_C(0x20000)',generate(raw,entry_format='opd32'))
        with self.assertRaises(InputError):generate(raw) # no implicit format guess
        with self.assertRaisesRegex(InputError,'descriptor address'):
            generate(raw,entry_format='opd32',opd_roots=[0x20001])
        with self.assertRaises(InputError):generate(raw,entry_format='opd32',opd_roots=[0x20004])
        with self.assertRaises(InputError):generate(raw,entry_format='opd32',opd_roots=[0]*257)
        for target in (0x10002,0x20000,0x10004):
            bad=bytearray(raw);struct.pack_into('>I',bad,0x200,target)
            with self.assertRaises(InputError):generate(bad,entry_format='opd32')
        struct.pack_into('>I',raw,48,2)
        with self.assertRaisesRegex(InputError,'ELFv2'):generate(raw,entry_format='opd32')

    def test_real_cli(self):
        with tempfile.TemporaryDirectory() as tmp:
            elf=Path(tmp)/'demo.elf'; c=Path(tmp)/'demo.c'
            subprocess.run([sys.executable,str(ROOT/'examples/make_demo.py'),str(elf)],check=True)
            sub=[sys.executable,str(ROOT/'tools/ppu_aot.py'),str(elf),'-o',str(c)]
            subprocess.run(sub,check=True);before=c.read_bytes();self.assertIn(b'ppu_demo_run',before)
            elf.write_bytes(b'not ELF')
            failed=subprocess.run(sub,stdout=subprocess.PIPE,stderr=subprocess.PIPE)
            self.assertNotEqual(failed.returncode,0);self.assertEqual(c.read_bytes(),before)
class CellIntegration(unittest.TestCase):
    def test_scalar_read_widths_unaligned_and_region_end(self):
        host=r"""
#include "ppu.h"
#include <assert.h>
int main(void){
    PpuState s={0};
    const uint8_t data[]={0x2a,0xff,0x09,0x81,0x34,0x00,0x5a,0xe3,0xd7};
    assert(ppu_map(&s,0x1000,sizeof data,PPU_R,data,sizeof data)==PPU_OK);
    assert(ppu_map(&s,0x1009,sizeof data,PPU_R,data,sizeof data)==PPU_OK);
    assert(ppu_map(&s,0x2000,sizeof data,PPU_W,data,sizeof data)==PPU_OK);
    assert(ppu_map(&s,0xffffffff,1,PPU_R,data,1)==PPU_OK);
    const unsigned sizes[]={1,2,4,8};
    for (unsigned i=0;i<sizeof sizes/sizeof sizes[0];i++) {
        unsigned n=sizes[i];
        for (unsigned off=0;off+n<=sizeof data;off++) {
            uint64_t want=0,result=1;
            for(unsigned b=0;b<n;b++)want=(want<<8)|data[off+b];
            assert(ppu_read(&s,0x1000+off,n,&result)==PPU_OK && result==want);
        }
    }
    uint64_t result;
    assert(ppu_read(&s,0xffffffff,1,&result)==PPU_OK && result==0x2a);
    const unsigned width[]={0,3,16,4,8,2,1,4};
    const uint64_t address[]={0x1000,0x1000,0x1000,0x1007,0x1002,0xffffffff,UINT64_C(1)<<32,0x2000};
    for (unsigned i=0;i<sizeof width/sizeof width[0];i++) {
        result=UINT64_C(0x123456789abcdef0);
        assert(ppu_read(&s,address[i],width[i],&result)==PPU_MEMORY);
        assert(result==UINT64_C(0x123456789abcdef0));
    }
    ppu_drop(&s);
}
"""
        with tempfile.TemporaryDirectory() as tmp:
            t=Path(tmp); (t/'host.c').write_text(host)
            subprocess.run([*CC,'-O2','-std=c11','-Wall','-Wextra','-Werror','-pedantic','-I',str(ROOT/'runtime'),
                            str(ROOT/'runtime/ppu.c'),str(t/'host.c'),'-o',str(t/'probe')],check=True)
            subprocess.run([*HOST_RUNNER,str(t/'probe')],check=True)

    def test_vmx_memory_requires_a_whole_region_and_invalidates_reservations(self):
        host=r"""
#include "ppu.h"
#include <assert.h>
#include <string.h>
int main(void) {
    PpuState cpu={0}; uint8_t sample[16]; uint64_t observed;
    memset(sample,0x42,sizeof sample);
    assert(ppu_map(&cpu,0x2000,8,PPU_R|PPU_W,sample,8)==PPU_OK);
    assert(ppu_map(&cpu,0x2008,8,PPU_R,sample+8,8)==PPU_OK);
    memset(cpu.v[3],0xab,16);
    assert(ppu_load_reserve(&cpu,0x2000,4,&observed)==PPU_OK);
    assert(ppu_vmx_load(&cpu,0x2007,3)==PPU_MEMORY);
    for(unsigned i=0;i<16;i++)assert(cpu.v[3][i]==0xab);
    assert(ppu_vmx_store(&cpu,0x2007,3)==PPU_MEMORY && cpu.reservation_width==4);
    assert(ppu_read(&cpu,0x2000,8,&observed)==PPU_OK && observed==UINT64_C(0x4242424242424242));
    assert(ppu_read(&cpu,0x2008,8,&observed)==PPU_OK && observed==UINT64_C(0x4242424242424242));
    assert(ppu_map(&cpu,0x2080,32,PPU_R|PPU_W,sample,16)==PPU_OK);
    assert(ppu_load_reserve(&cpu,0x2080,4,&observed)==PPU_OK);
    assert(ppu_vmx_store(&cpu,0x209f,3)==PPU_OK && cpu.reservation_width==0);
    assert(ppu_vmx_load(&cpu,0x2097,1)==PPU_OK && !memcmp(cpu.v[1],cpu.v[3],16));
    assert(ppu_vmx_load(&cpu,UINT64_C(0x100002090),1)==PPU_MEMORY);
    ppu_drop(&cpu);
    return 0;
}
"""
        with tempfile.TemporaryDirectory() as tmp:
            t=Path(tmp); (t/'host.c').write_text(host)
            subprocess.run([*CC,'-std=c11','-Wall','-Wextra','-Werror','-pedantic','-I',str(ROOT/'runtime'),
                            str(ROOT/'runtime/ppu.c'),str(t/'host.c'),'-o',str(t/'probe')],check=True)
            subprocess.run([*HOST_RUNNER,str(t/'probe')],check=True)
    def test_cache_zero_failed_store_leaves_memory_and_reservation_untouched(self):
        host=r"""
#include "ppu.h"
#include <assert.h>
#include <string.h>
int main(void) {
    PpuState cpu={0}; uint8_t sample[64]; uint64_t value;
    memset(sample,0x6e,sizeof sample);
    assert(ppu_map(&cpu,0x2000,64,PPU_R|PPU_W,sample,sizeof sample)==PPU_OK);
    assert(ppu_map(&cpu,0x2040,64,PPU_R,sample,sizeof sample)==PPU_OK);
    assert(ppu_load_reserve(&cpu,0x2000,4,&value)==PPU_OK);
    assert(ppu_zero_cache_block(&cpu,0x2013)==PPU_MEMORY);
    assert(cpu.reservation_width==4 && cpu.reservation_address==0x2000);
    for (uint64_t offset=0;offset<128;offset++) {
        assert(ppu_read(&cpu,0x2000+offset,1,&value)==PPU_OK && value==0x6e);
    }
    assert(ppu_zero_cache_block(&cpu,UINT64_C(0x100002000))==PPU_MEMORY);
    ppu_drop(&cpu);
    return 0;
}
"""
        with tempfile.TemporaryDirectory() as tmp:
            t=Path(tmp); (t/'host.c').write_text(host)
            subprocess.run([*CC,'-std=c11','-Wall','-Wextra','-Werror','-pedantic','-I',str(ROOT/'runtime'),
                            str(ROOT/'runtime/ppu.c'),str(t/'host.c'),'-o',str(t/'probe')],check=True)
            subprocess.run([*HOST_RUNNER,str(t/'probe')],check=True)
    def test_resumable_budget_yield_and_terminal_states(self):
        # Store to guest stack, yield once via sc, then finish by reloading.
        words=[d(14,4,0,5),d(36,4,1,0),0x44000002,d(32,4,1,0),xo(3,3,4,266),BLR]
        host=r"""
#include "ppu.h"
#include <assert.h>
static int calls;
static int emit(PpuState *s,void *ctx) { (void)ctx; calls++; s->r[3]=37; return PPU_YIELD; }
static int fail(PpuState *s,void *ctx) { (void)s; (void)ctx; calls++; return PPU_SYSCALL; }
int main(void) {
    PpuSession a={0},b={0}; uint64_t r=99;
    assert(ppu_session_step(&a,1,&r,emit,0)==PPU_STATE && r==99);
    assert(ppu_session_open(&a)==PPU_OK && ppu_session_open(&a)==PPU_STATE);
    assert(ppu_session_open(&b)==PPU_OK);
    assert(ppu_session_step(&a,0,&r,emit,0)==PPU_BUDGET && calls==0);
    assert(ppu_session_step(&a,2,&r,emit,0)==PPU_BUDGET && calls==0);
    assert(ppu_session_step(&a,1,&r,emit,0)==PPU_YIELD && calls==1 && r==37);
    assert(ppu_session_step(&a,0,&r,emit,0)==PPU_BUDGET && calls==1);
    assert(ppu_session_step(&b,3,&r,fail,0)==PPU_SYSCALL && calls==2);
    assert(ppu_session_step(&b,100,&r,emit,0)==PPU_SYSCALL && calls==2);
    assert(ppu_session_step(&a,2,&r,emit,0)==PPU_BUDGET && r==42 && calls==2);
    assert(ppu_session_step(&a,1,&r,emit,0)==PPU_OK && r==42);
    assert(ppu_session_step(&a,0,&r,fail,0)==PPU_OK && r==42 && calls==2);
    ppu_session_close(&a); ppu_session_close(&a); ppu_session_close(&b);
    assert(ppu_session_open(&a)==PPU_OK);
    assert(ppu_session_step(&a,6,&r,emit,0)==PPU_YIELD && calls==3);
    ppu_session_close(&a); return 0;
}
"""
        with tempfile.TemporaryDirectory() as tmp:
            t=Path(tmp); (t/'g.c').write_text(generate(fixture(words))); (t/'h.c').write_text(host)
            subprocess.run([*CC,'-std=c11','-Wall','-Wextra','-Werror','-pedantic','-I',str(ROOT/'runtime'),
                            str(ROOT/'runtime/ppu.c'),str(t/'g.c'),str(t/'h.c'),'-o',str(t/'probe')],check=True)
            subprocess.run([*HOST_RUNNER,str(t/'probe')],check=True)

    def test_guest_sc_reaches_lv2(self):
        words=[d(14,11,0,147),0x44000002,BLR]
        with tempfile.TemporaryDirectory() as tmp:
            t=Path(tmp); (t/'guest.c').write_text(generate(fixture(words)))
            (t/'main.c').write_text('#include "ppu_lv2.h"\nint main(void){uint64_t r=0;return ppu_guest_run(3,&r,ppu_lv2_dispatch,0)!=0 || r!=79800000;}\n')
            src=[t/'main.c',t/'guest.c',ROOT/'runtime/ppu.c',ROOT/'runtime/cell/ppu_lv2.c',ROOT/'runtime/cell/spu.c',ROOT/'runtime/cell/spu_elf.c',ROOT/'runtime/cell/rofs.c',ROOT/'runtime/cell/lv2.c']
            subprocess.run([*CC,'-std=c11','-Wall','-Wextra','-Werror','-pedantic',
                            '-I',str(ROOT/'runtime'),'-I',str(ROOT/'runtime/cell'),*map(str,src),'-o',str(t/'host')],check=True)
            subprocess.run([*HOST_RUNNER,str(t/'host')],check=True)
if __name__=='__main__':unittest.main()
