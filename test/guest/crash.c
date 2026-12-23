// A program with a bug, for test/programs.py.
int main(int argc, char** argv) {
    (void)argc;
    (void)argv;
    *(volatile int*)0x10 = 1;
    return 0;
}
