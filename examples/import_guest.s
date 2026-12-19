# Original source, linked by GNU as/ld. No OS binaries, SDK library or direct
# sc instruction: all file I/O is performed through the three import slots.
.text
.globl run_body
run_body:
    mflr 29
    mr 30,2
    lwz 3,0(30)         # path
    li 4,0
    addi 5,1,64
    li 6,0
    li 7,0
    li 8,99             # not a library arg; Open adapter must not treat as one
    lwz 12,4(30)
    bl call_import
    cmpwi 3,0
    bne done
    lwz 28,64(1)
    mr 3,28
    addi 4,1,96
    li 5,3
    addi 6,1,80
    lwz 12,8(30)
    bl call_import
    cmpwi 3,0
    bne done
    ld 3,80(1)
    cmpwi 3,3
    bne wrong_length
    mr 3,28
    addi 4,1,99
    li 5,1
    addi 6,1,80
    lwz 12,8(30)
    bl call_import
    cmpwi 3,0
    bne done
    ld 3,80(1)
    cmpwi 3,1
    bne wrong_length
    mr 3,28
    lwz 12,12(30)
    bl call_import
    cmpwi 3,0
    bne done
    lwz 3,96(1)         # word genuinely read from the mounted asset
    b done
wrong_length:
    li 3,-1
done:
    mr 2,30
    mtlr 29
    blr
call_import:
    lwz 12,0(12)        # bound slot -> compact descriptor
    lwz 0,0(12)         # function PC, then TOC
    lwz 2,4(12)
    mtctr 0
    bctr

.section .rodata
.balign 4
.globl entry_opd
entry_opd: .long run_body,lookup
lookup: .long path_str,open_slot,read_slot,close_slot
path_str: .asciz "/app_home/data.bin"
name: .asciz "sys_fs"

.section .rodata.sceFNID,"a"
.balign 4
# Non-adjacent operation numbers, intentionally ordered read/close/open.
nids: .long 0x4d5ff8e2,0x2cb51f0d,0x718bf5f8

.section .data.sceFStub,"aw"
.balign 4
slots:
read_slot: .long 0
close_slot: .long 0
open_slot: .long 0

.section .lib.stub,"a"
.balign 4
.long 0x2c000001
.short 9,3
.long 0,0,name,nids,slots,0,0,0,0
.section .note.GNU-stack,"",@progbits
