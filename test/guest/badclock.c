// Stops the CMOS clock at a date that does not exist (month 0xFF), as a broken
// one may do, for test/tls.py. QEMU cannot do that from outside.

static void cmos(unsigned char index, unsigned char value) {
    __asm__ volatile ("outb %0, $0x70" : : "a"(index));
    __asm__ volatile ("outb %0, $0x71" : : "a"(value));
}

int main(int argc, char** argv) {
    (void)argc;
    (void)argv;
    cmos(0x0B, 0x82);
    cmos(8, 0xFF);
    return 0;
}
