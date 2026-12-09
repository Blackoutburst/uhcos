#ifndef UNHOLY_STRING_H
#define UNHOLY_STRING_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

// Defined in sdk/string.c, linked into every program.
void* memcpy(void* dest, const void* src, size_t n);
void* memset(void* s, int c, size_t n);
void* memmove(void* dest, const void* src, size_t n);
int   memcmp(const void* s1, const void* s2, size_t n);

#ifdef __cplusplus
}
#endif

#endif
