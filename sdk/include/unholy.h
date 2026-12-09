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

#define UNHOLY_API_VERSION 2

typedef struct KernelApi {
    unsigned int version;   // UNHOLY_API_VERSION the kernel was built with
    unsigned int size;      // sizeof(KernelApi) in the kernel

    // v1
    void  (*print)(const char* str);     // one line (or several split on '\n') to the shell
    void* (*malloc)(unsigned long size);
    void  (*free)(void* ptr);

    // v2: programs run as tasks, in parallel with the rest of the OS
    void  (*sleep)(unsigned long ms);    // let other tasks run for at least ms
    void  (*yield)(void);                // let other tasks run now
    unsigned long (*uptime)(void);       // ms since the scheduler started
} KernelApi;

// Signature of a program's entry point (_start, provided by crt0).
typedef int (*UnholyEntry)(const KernelApi* api, int argc, char** argv);

#ifndef __UNHOLY_KERNEL__
// Set by crt0 before main() runs.
extern const KernelApi* __kapi;

// Called by crt0. Declared here with C linkage because in freestanding mode
// the compiler does not treat main specially: a C++ main would otherwise be
// name-mangled and crt0 could not find it. C++ programs must therefore use
// exactly this signature: int main(int argc, char** argv).
int main(int argc, char** argv);

// End the program now with `code`, from anywhere (crt0: unwinds back to
// _start, runs global destructors, returns to the kernel).
__attribute__((noreturn)) void exit(int code);

// Shortcuts for the kernel functions.
static inline void  print(const char* str)   { __kapi->print(str); }
static inline void* malloc(unsigned long size) { return __kapi->malloc(size); }
static inline void  free(void* ptr)           { __kapi->free(ptr); }
static inline void  sleep(unsigned long ms)   { __kapi->sleep(ms); }
static inline void  yield(void)               { __kapi->yield(); }
static inline unsigned long uptime(void)      { return __kapi->uptime(); }
#endif

#ifdef __cplusplus
}
#endif

#endif
