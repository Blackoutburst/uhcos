.section .rodata
.global exe_bmp
exe_bmp:
    .incbin "src/exe.bmp"

.section .note.GNU-stack, "", @progbits
