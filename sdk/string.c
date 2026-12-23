#include <stddef.h>
#include <stdint.h>

// GCC and Clang reserve the right to generate calls to the following 4
// functions even if they are not directly called. They must be implemented as
// the C specification mandates. DO NOT remove or rename these functions, or
// stuff will eventually break.

void *memcpy(void *restrict dest, const void *restrict src, size_t n) {
    // 8 bytes at a time, then what is left.
    void *d = dest;
    const void *s = src;
    size_t words = n >> 3;
    size_t rest = n & 7;
    __asm__ volatile ("rep movsq" : "+D"(d), "+S"(s), "+c"(words) : : "memory");
    __asm__ volatile ("rep movsb" : "+D"(d), "+S"(s), "+c"(rest) : : "memory");
    return dest;
}

void *memset(void *s, int c, size_t n) {
    void *d = s;
    uint64_t pattern = (uint64_t)(uint8_t)c * 0x0101010101010101ull;
    size_t words = n >> 3;
    size_t rest = n & 7;
    __asm__ volatile ("rep stosq" : "+D"(d), "+c"(words) : "a"(pattern) : "memory");
    __asm__ volatile ("rep stosb" : "+D"(d), "+c"(rest) : "a"(pattern) : "memory");
    return s;
}

void *memmove(void *dest, const void *src, size_t n) {
    uint8_t *pdest = dest;
    const uint8_t *psrc = src;

    if ((uintptr_t)src > (uintptr_t)dest) {
        for (size_t i = 0; i < n; i++) {
            pdest[i] = psrc[i];
        }
    } else if ((uintptr_t)src < (uintptr_t)dest) {
        for (size_t i = n; i-- > 0; ) {
            pdest[i] = psrc[i];
        }
    }

    return dest;
}

int memcmp(const void *s1, const void *s2, size_t n) {
    const uint8_t *p1 = s1;
    const uint8_t *p2 = s2;

    for (size_t i = 0; i < n; i++) {
        if (p1[i] != p2[i]) {
            return p1[i] < p2[i] ? -1 : 1;
        }
    }

    return 0;
}
