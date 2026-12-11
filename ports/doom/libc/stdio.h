#ifndef DOOM_LIBC_STDIO_H
#define DOOM_LIBC_STDIO_H

#include <stddef.h>
#include <stdarg.h>

typedef struct FILE FILE;
extern FILE* stdout;
extern FILE* stderr;

#define EOF (-1)
#define SEEK_SET 0
#define SEEK_CUR 1
#define SEEK_END 2

FILE*  fopen(const char* path, const char* mode);
int    fclose(FILE* f);
int    fflush(FILE* f);
size_t fread(void* buf, size_t size, size_t count, FILE* f);
size_t fwrite(const void* buf, size_t size, size_t count, FILE* f);
int    fseek(FILE* f, long offset, int whence);
long   ftell(FILE* f);
int    remove(const char* path);
int    rename(const char* from, const char* to);

int printf(const char* format, ...);
int fprintf(FILE* f, const char* format, ...);
int vfprintf(FILE* f, const char* format, va_list args);
// The UnholyC std, linked into every program, already exports an snprintf.
#define snprintf doom_snprintf
int snprintf(char* buf, size_t size, const char* format, ...);
int vsnprintf(char* buf, size_t size, const char* format, va_list args);
int sscanf(const char* str, const char* format, ...);
int puts(const char* str);
int putchar(int c);

#endif
