// OOM panic image, embedded as-is (too big for an xxd array in a .uhc).
// The path is relative to the kernel directory, where make runs the assembler.
.section .rodata
.global oom_bmp
oom_bmp:
    .incbin "src/oom.bmp"

.section .note.GNU-stack, "", @progbits
