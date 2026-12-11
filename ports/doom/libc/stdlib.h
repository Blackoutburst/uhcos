#ifndef DOOM_LIBC_STDLIB_H
#define DOOM_LIBC_STDLIB_H

#include <stddef.h>

void* malloc(size_t size);
void* calloc(size_t count, size_t size);
void* realloc(void* ptr, size_t size);
void  free(void* ptr);
__attribute__((noreturn)) void exit(int code);

int    abs(int x);
int    atoi(const char* s);
double atof(const char* s);
char*  getenv(const char* name);        // always NULL
int    system(const char* command);     // always -1

#endif
