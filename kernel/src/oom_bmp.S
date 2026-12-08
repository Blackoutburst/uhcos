.section .rodata
.global oom_bmp
oom_bmp:
    .incbin "src/oom.bmp"

.section .note.GNU-stack, "", @progbits
