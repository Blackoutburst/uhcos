.section .rodata
.global logo_bmp
logo_bmp:
    .incbin "src/logo.bmp"

.section .note.GNU-stack, "", @progbits
