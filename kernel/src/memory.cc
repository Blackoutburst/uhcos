#ifndef UHC_TOSTRING_DEFINED
#define UHC_TOSTRING_DEFINED
template<typename T> inline const char* uhc_tostring(const T&) { return "[object]"; }
#endif
#line 1 "src/memory.uhc"
#include <cstddef>
#include <cstdint>
#include <memory.hh>

// GCC and Clang reserve the right to generate calls to the following 4
// C-linkage functions even if they are not directly called. They must be
// implemented as the C specification mandates. DO NOT remove or rename these
// functions, or stuff will eventually break.

extern "C" {

#ifdef memcpy
#   undef memcpy
#endif
void* memcpy(void* __restrict dest, const void* __restrict src, size_t n) {
    unsigned char* pdest = (unsigned char*)dest;
    const unsigned char* psrc = (const unsigned char*)src;

    for (size_t i = 0; i < n; i++) {
        pdest[i] = psrc[i];
    };

    return dest;
};

#ifdef memset
#   undef memset
#endif
void* memset(void* s, int c, size_t n) {
    unsigned char* p = (unsigned char*)s;

    for (size_t i = 0; i < n; i++) {
        p[i] = (unsigned char)c;
    };

    return s;
};

#ifdef memmove
#   undef memmove
#endif
void* memmove(void* dest, const void* src, size_t n) {
    unsigned char* pdest = (unsigned char*)dest;
    const unsigned char* psrc = (const unsigned char*)src;

    if ((uintptr_t)src > (uintptr_t)dest) {
        for (size_t i = 0; i < n; i++) {
            pdest[i] = psrc[i];
        };
    } else if ((uintptr_t)src < (uintptr_t)dest) {
        for (size_t i = n; i-- > 0; ) {
            pdest[i] = psrc[i];
        };
    };

    return dest;
};

#ifdef memcmp
#   undef memcmp
#endif
int memcmp(const void* s1, const void* s2, size_t n) {
    const unsigned char* p1 = (const unsigned char*)s1;
    const unsigned char* p2 = (const unsigned char*)s2;

    for (size_t i = 0; i < n; i++) {
        if (p1[i] != p2[i]) {
            return p1[i] < p2[i] ? -1 : 1;
        };
    };

    return 0;
};

};
