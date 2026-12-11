.section .rodata
.global cursor_bmp
cursor_bmp:
    .incbin "src/cursor.bmp"

.section .note.GNU-stack, "", @progbits
