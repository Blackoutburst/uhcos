.section .text
.code64

.extern interrupt_dispatch

// Exception without CPU error code: push a fake 0 so every frame looks the same
.macro ISR_NOERR n
.global isr\n
isr\n:
    pushq $0
    pushq $\n
    jmp isr_common
.endm

// Exception where the CPU already pushed an error code
.macro ISR_ERR n
.global isr\n
isr\n:
    pushq $\n
    jmp isr_common
.endm

ISR_NOERR 0     // #DE divide error
ISR_NOERR 1     // #DB debug
ISR_NOERR 2     // NMI
ISR_NOERR 3     // #BP breakpoint
ISR_NOERR 4     // #OF overflow
ISR_NOERR 5     // #BR bound range
ISR_NOERR 6     // #UD invalid opcode
ISR_NOERR 7     // #NM device not available
ISR_ERR   8     // #DF double fault
ISR_NOERR 9     // coprocessor segment overrun
ISR_ERR   10    // #TS invalid TSS
ISR_ERR   11    // #NP segment not present
ISR_ERR   12    // #SS stack segment fault
ISR_ERR   13    // #GP general protection
ISR_ERR   14    // #PF page fault
ISR_NOERR 15
ISR_NOERR 16    // #MF x87 FPU error
ISR_ERR   17    // #AC alignment check
ISR_NOERR 18    // #MC machine check
ISR_NOERR 19    // #XM SIMD error
ISR_NOERR 20    // #VE virtualization
ISR_ERR   21    // #CP control protection
ISR_NOERR 22
ISR_NOERR 23
ISR_NOERR 24
ISR_NOERR 25
ISR_NOERR 26
ISR_NOERR 27
ISR_NOERR 28    // hypervisor injection
ISR_ERR   29    // #VC VMM communication
ISR_ERR   30    // #SX security
ISR_NOERR 31

ISR_NOERR 129   // Scheduler.yield (int $0x81)

// Hardware interrupts, PIC remapped to 32..47 (see Interrupts.__initPic)
.irp n, 32,33,34,35,36,37,38,39,40,41,42,43,44,45,46,47
ISR_NOERR \n
.endr

isr_common:
    pushq %rax
    pushq %rbx
    pushq %rcx
    pushq %rdx
    pushq %rsi
    pushq %rdi
    pushq %rbp
    pushq %r8
    pushq %r9
    pushq %r10
    pushq %r11
    pushq %r12
    pushq %r13
    pushq %r14
    pushq %r15

    movq %rsp, %rdi         // arg 1 = pointer to the saved frame
    cld                     // the C ABI requires the direction flag cleared
    call interrupt_dispatch
    movq %rax, %rsp         // frame to resume: another task's = context switch

    popq %r15
    popq %r14
    popq %r13
    popq %r12
    popq %r11
    popq %r10
    popq %r9
    popq %r8
    popq %rbp
    popq %rdi
    popq %rsi
    popq %rdx
    popq %rcx
    popq %rbx
    popq %rax

    addq $16, %rsp          // drop vector + error code
    iretq

.section .rodata
.global isr_stub_table
isr_stub_table:
.irp n, 0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,29,30,31,32,33,34,35,36,37,38,39,40,41,42,43,44,45,46,47
    .quad isr\n
.endr
