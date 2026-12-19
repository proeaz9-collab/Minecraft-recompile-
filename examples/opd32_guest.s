# Original freestanding PowerPC homebrew: the entry and indirect target use
# distinct compact descriptors and TOCs; no static system libraries.
.section .text
.balign 4
.globl demo_start_code
.type demo_start_code,@function
demo_start_code:
    mflr 9
    lwz 7,0(2)                 # 12 from caller TOC
    lwz 6,4(2)                 # descriptor pointer from caller TOC
    lwz 12,0(6)
    lwz 2,4(6)                 # callee TOC, not the first TOC
    mtctr 12
    bctrl
    add 3,3,7
    mtlr 9
    blr
.type demo_step,@function
demo_step:
    lwz 3,0(2)
    blr
# This descriptor is inside an RX segment by design: no looking at the
# segment's X flag to decide whether an explicitly declared symbol is code.
.balign 4
.globl entry_opd
entry_opd: .long demo_start_code,caller_toc
.section .rodata
.balign 4
.globl step_opd
step_opd: .long demo_step,callee_toc
caller_toc: .long 12,step_opd
callee_toc: .long 30
.section .note.GNU-stack,"",@progbits
