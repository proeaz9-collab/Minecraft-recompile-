/* Linux/QEMU test adapter only, never translated or linked into the CELL ELF.
 * GNU ld's Linux PT_TLS initializer is copied to two independent TP banks.
 * QEMU executes the exact same PPC64 ELFv1 guest object. */
.abiversion 1
.section .opd,"aw"
.balign 8
.globl ref_start
ref_start:
.quad .ref_start,.TOC.@tocbase,0
.size ref_start,24

.text
.ref_start:
    lis 26,bank@ha
    addi 26,26,bank@l
    lis 29,out@ha
    addi 29,29,out@l
    li 28,0
again:
    addi 13,26,0x7000
#if !ZERO_ONLY
    lis 27,ref_template@ha
    addi 27,27,ref_template@l
    lwz 25,0(27)
    stw 25,0(26)
#endif
    bl _initialize
    nop
    stdx 3,29,28
    addi 26,26,128
    addi 28,28,8
    cmpdi 28,16
    bne again
    li 0,4
    li 3,1
    mr 4,29
    li 5,16
    sc
    li 0,1
    cmpdi 3,16
    li 3,1
    bne done
    li 3,0
done:
    sc
.bss
.balign 64
bank: .space 256
.balign 8
out: .space 16
.section .note.GNU-stack,"",@progbits
