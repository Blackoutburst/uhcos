// Runs a program for test/uhcos.py (Machine.start) and writes how it ended to
// /run<n>.txt, for Machine.finish: its exit code, then why the kernel stopped
// it (empty if it ended by itself), one per line.
//
//   run <n> <program> [arguments]

#include <unholy.h>

static char text[256];
static unsigned long length;

static void add(const char* str) {
    while (*str && length + 1 < sizeof(text)) text[length++] = *str++;
    text[length] = 0;
}

static void addNumber(long n) {
    char digits[24];
    int i = sizeof(digits) - 1;
    unsigned long v = n < 0 ? -(unsigned long)n : (unsigned long)n;
    digits[i] = 0;
    do { digits[--i] = '0' + v % 10; v /= 10; } while (v);
    if (n < 0) digits[--i] = '-';
    add(digits + i);
}

int main(int argc, char** argv) {
    char why[128] = "";
    long code = 0;
    if (argc < 3) return 1;

    add("/bin/");
    add(argv[2]);
    add(".elf");
    long id = spawn(text, argc - 2, argv + 2);
    if (id < 0) {
        code = id;
        length = 0;
        add("cannot start ");
        add(argv[2]);
        for (int i = 0; i < 127 && text[i]; i++) why[i] = text[i];
    } else {
        while (processStatus(id, &code, why, sizeof(why)) == 0) sleep(10);
    }
    if (why[0]) print(why);

    char report[256];
    length = 0;
    addNumber(code);
    add("\n");
    add(why);
    add("\n");
    unsigned long size = length;
    for (unsigned long i = 0; i <= size; i++) report[i] = text[i];

    length = 0;
    add("/run");
    add(argv[1]);
    add(".txt");
    writeFile(text, report, size);
    return (int)code;
}
