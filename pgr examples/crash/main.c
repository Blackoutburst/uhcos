// Accident simulator: crash <null|div|loop|ploop|leak>
#include <unholy.h>

static int same(const char* a, const char* b) {
    while (*a && *a == *b) { a++; b++; }
    return *a == *b;
}

int main(int argc, char** argv) {
    if (argc < 2) { print("usage: crash null|div|loop|ploop|leak"); return 1; }
    const char* m = argv[1];

    if (same(m, "null")) {                 // page fault
        volatile int* p = (volatile int*)0x10;
        return *p;
    }
    if (same(m, "div")) {                  // divide error
        volatile int zero = 0;
        return 10 / zero;
    }
    if (same(m, "loop")) {                 // Ctrl+C in program code
        for (;;) {}
    }
    if (same(m, "ploop")) {                // Ctrl+C mostly inside print (kernel API)
        for (;;) print("spam");
    }
    if (same(m, "leak")) {                 // 3 allocations never freed
        malloc(1000); malloc(2000); malloc(3000);
        print("leaking 6000 bytes");
        return 0;
    }
    print("unknown mode");
    return 1;
}
