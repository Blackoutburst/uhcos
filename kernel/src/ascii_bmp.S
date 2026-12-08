.section .rodata
.global ascii_bmp
ascii_bmp:
    .incbin "src/ascii.bmp"

.section .note.GNU-stack, "", @progbits
