.section .text
.global _start
_start:
    movq %cr0, %rax
    andq $~(1 << 2), %rax     // clear EM: no x87 emulation
    orq  $(1 << 1), %rax      // set MP: monitor coprocessor
    movq %rax, %cr0

    movq %cr4, %rax
    orq  $(3 << 9), %rax      // set OSFXSR (bit 9) + OSXMMEXCPT (bit 10)
    movq %rax, %cr4

    fninit
    ldmxcsr mxcsr_default

    andq $~0xF, %rsp          // force 16-byte stack alignment
    call kmain                // call pushes 8 bytes: kmain sees the normal ABI alignment
1:  cli
    hlt
    jmp 1b

.section .rodata
mxcsr_default: .long 0x1F80   // all SIMD exceptions masked, round to nearest
