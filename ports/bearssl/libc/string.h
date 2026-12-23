// BearSSL also wants strlen, which the SDK's <string.h> does not have.
#ifndef BEARSSL_PORT_STRING_H
#define BEARSSL_PORT_STRING_H

#include_next <string.h>

static inline size_t strlen(const char* s) {
    size_t n = 0;
    while (s[n]) n++;
    return n;
}

#endif
