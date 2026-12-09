// ticker [count] [name]: prints a line every 300 ms (uses sleep/uptime, API v2)
#include <unholy.h>

static int toInt(const char* s) {
    int n = 0;
    while (*s >= '0' && *s <= '9') n = n * 10 + (*s++ - '0');
    return n;
}

static void line(const char* name, int i, unsigned long ms) {
    char buf[64];
    char* p = buf;
    for (const char* s = name; *s; s++) *p++ = *s;
    *p++ = ' ';
    char num[24];
    int n = 0;
    do { num[n++] = '0' + i % 10; i /= 10; } while (i);
    while (n) *p++ = num[--n];
    for (const char* s = " at "; *s; s++) *p++ = *s;
    do { num[n++] = '0' + ms % 10; ms /= 10; } while (ms);
    while (n) *p++ = num[--n];
    *p++ = 'm'; *p++ = 's'; *p = 0;
    print(buf);
}

int main(int argc, char** argv) {
    int count = argc > 1 ? toInt(argv[1]) : 5;
    const char* name = argc > 2 ? argv[2] : "tick";
    for (int i = 1; i <= count; i++) {
        line(name, i, uptime());
        sleep(300);
    }
    return 0;
}
