#include <unholy.h>

const KernelApi* __kapi;

// Global constructors / destructors. The linker collects pointers to them in
// .init_array / .fini_array and defines these bounds. Nothing calls them
// unless the program's startup code does: that is this file's job.
extern void (*__init_array_start[])(void) __attribute__((weak));
extern void (*__init_array_end[])(void) __attribute__((weak));
extern void (*__fini_array_start[])(void) __attribute__((weak));
extern void (*__fini_array_end[])(void) __attribute__((weak));

// C++ registers the destructor of each global object here, as its constructor
// finishes. They run in reverse order after main returns, so objects holding
// kernel heap memory (String, List...) give it back.
#define ATEXIT_MAX 128
static struct { void (*fn)(void*); void* arg; } atexitFns[ATEXIT_MAX];
static int atexitCount;

void* __dso_handle = &__dso_handle;

int __cxa_atexit(void (*fn)(void*), void* arg, void* dso) {
    (void)dso;
    if (atexitCount == ATEXIT_MAX) return -1;
    atexitFns[atexitCount].fn = fn;
    atexitFns[atexitCount].arg = arg;
    atexitCount++;
    return 0;
}

// exit(): jump straight back into _start. __builtin_setjmp/longjmp are
// compiler builtins (they save rbp/rsp/the resume address), no libc needed.
static void* exitJump[5];
static int exitCode;

void exit(int code) {
    exitCode = code;
    __builtin_longjmp(exitJump, 1);
}

int _start(const KernelApi* api, int argc, char** argv) {
    __kapi = api;
    atexitCount = 0;

    if (__builtin_setjmp(exitJump) == 0) {
        for (void (**f)(void) = __init_array_start; f < __init_array_end; f++) (*f)();
        exitCode = main(argc, argv);
    }

    while (atexitCount > 0) {
        atexitCount--;
        atexitFns[atexitCount].fn(atexitFns[atexitCount].arg);
    }
    for (void (**f)(void) = __fini_array_end; f > __fini_array_start; ) (*--f)();

    return exitCode;
}
