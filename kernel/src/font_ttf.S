.section .rodata
.global font_ttf
.global font_ttf_end
font_ttf:
    .incbin "src/fonts/OpenSans-Regular.ttf"
font_ttf_end:

.section .note.GNU-stack, "", @progbits
