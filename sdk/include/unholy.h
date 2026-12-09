// UnholyC OS program ABI.
//
// Shared by the kernel (which fills a KernelApi and calls the program) and
// by programs (which receive it in _start). Programs run in ring 0 and call
// the kernel through these function pointers: there are no syscalls.
//
// Compatibility rule: only ever APPEND fields to KernelApi, never reorder or
// remove them, and bump UNHOLY_API_VERSION. Old programs keep working.

#ifndef UNHOLY_H
#define UNHOLY_H

#ifdef __cplusplus
extern "C" {
#endif

#define UNHOLY_API_VERSION 1

typedef struct KernelApi {
    unsigned int version;   // UNHOLY_API_VERSION the kernel was built with
    unsigned int size;      // sizeof(KernelApi) in the kernel

    // v1
    void  (*print)(const char* str);     // one line (or several split on '\n') to the shell
    void* (*malloc)(unsigned long size);
    void  (*free)(void* ptr);
} KernelApi;

// Signature of a program's entry point (_start, provided by crt0).
typedef int (*UnholyEntry)(const KernelApi* api, int argc, char** argv);

#ifndef __UNHOLY_KERNEL__
// Set by crt0 before main() runs.
extern const KernelApi* __kapi;

static inline void print(const char* str) { __kapi->print(str); }
#endif

#ifdef __cplusplus
}
#endif

#endif
