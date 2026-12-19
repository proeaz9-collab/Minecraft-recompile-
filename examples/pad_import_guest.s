# Original compact-descriptor guest. No sc; the six imports are resolved from
# two separate records. r31 is this fixture's lookup table, not host state.
.text
.globl pad_main
pad_main:
    stdu 1,-320(1)
    mflr 29
    mr 31,2
    li 3,1
    lwz 12,12(31)
    bl via_slot           # PadInit
    cmpwi 3,0
    bne failed
    li 3,0
    addi 4,1,160
    lwz 12,16(31)
    bl via_slot           # PadGetData
    cmpwi 3,0
    bne failed
    lwz 6,160(1)
    cmpwi 6,8
    bne failed
    lhz 27,170(1)         # digital2
    lhz 26,176(1)         # left stick X
    lhz 25,178(1)         # left stick Y
    li 3,0
    addi 4,1,160
    lwz 12,16(31)
    bl via_slot
    cmpwi 3,0
    bne failed
    lwz 6,160(1)
    cmpwi 6,0
    bne failed
    lhz 6,176(1)
    cmpw 6,26
    bne failed
    lwz 12,20(31)
    bl via_slot           # PadEnd
    cmpwi 3,0
    bne failed
    lwz 3,24(31)
    li 4,0
    addi 5,1,80
    li 6,0
    li 7,0
    lwz 12,0(31)
    bl via_slot           # Open
    cmpwi 3,0
    bne failed
    lwz 3,80(1)
    addi 4,1,96
    li 5,1
    addi 6,1,104
    lwz 12,4(31)
    bl via_slot           # Read
    cmpwi 3,0
    bne failed
    ld 6,104(1)
    cmpwi 6,1
    bne failed
    lwz 3,80(1)
    lwz 12,8(31)
    bl via_slot           # Close
    cmpwi 3,0
    bne failed
    lbz 3,96(1)           # result depends on both modules
    li 6,24
    slw 3,3,6
    li 6,16
    slw 27,27,6
    li 6,8
    slw 26,26,6
    or 3,3,27
    or 3,3,26
    or 3,3,25
    b done
failed:
    li 3,-1
done:
    mr 2,31
    mtlr 29
    addi 1,1,320
    blr
via_slot:
    lwz 12,0(12)
    lwz 0,0(12)
    lwz 2,4(12)
    mtctr 0
    bctr

.section .rodata
.balign 4
.globl pad_entry
pad_entry: .long pad_main,lookup
lookup: .long fs_slots+4,fs_slots,fs_slots+8,pad_slots+8,pad_slots,pad_slots+4,path
path: .asciz "/app_home/byte"
pad_name: .asciz "sys_io"
fs_name: .asciz "sys_fs"
.balign 4
pad_ids: .long 0x8b72cda1,0x4d9b75d5,0x1cf98800
fs_ids: .long 0x4d5ff8e2,0x718bf5f8,0x2cb51f0d
.section .data.sceFStub,"aw"
.balign 4
pad_slots: .space 12
fs_slots: .space 12
.section .lib.stub,"a"
.balign 4
.long 0x2c000001
.short 9,3
.long 0,0,pad_name,pad_ids,pad_slots,0,0,0,0
.long 0x2c000001
.short 9,3
.long 0,0,fs_name,fs_ids,fs_slots,0,0,0,0
.section .note.GNU-stack,"",@progbits
