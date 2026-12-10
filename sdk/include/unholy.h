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

#define UNHOLY_API_VERSION 5

#include "unholy_keys.h"   // KEY_*, MOD_*, MOUSE_*

// Window events (pollEvent). Mouse positions are relative to the window's
// content: (0, 0) is its top-left pixel, also when the mouse is outside it
// (a button held since a click in the window keeps sending it events).
#define EVENT_KEY_DOWN    1   // key, symbol, modifiers, repeat
#define EVENT_KEY_UP      2   // key, modifiers
#define EVENT_MOUSE_MOVE  3   // x, y, buttons
#define EVENT_MOUSE_DOWN  4   // x, y, buttons, button (the one pressed)
#define EVENT_MOUSE_UP    5   // x, y, buttons, button (the one released)
#define EVENT_WHEEL       6   // x, y, wheel (+ = down)
#define EVENT_FOCUS_IN    7   // the window now gets the keyboard
#define EVENT_FOCUS_OUT   8
#define EVENT_CLOSE       9   // close box clicked: the program decides

typedef struct WindowEvent {
    unsigned int type;        // EVENT_*
    int x, y;                 // mouse, window content coordinates
    unsigned int buttons;     // MOUSE_* held now
    unsigned int button;      // MOUSE_* that went down / up
    int wheel;
    unsigned int key;         // KEY_*
    unsigned int symbol;      // character typed ('a', 'A', '1'...), 0 if none
    unsigned int modifiers;   // MOD_*
    unsigned int repeat;      // 1 = held key repeating
} WindowEvent;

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

    // v3: windows. A window is an id (0 = failed); it is destroyed with the
    // program if not before. Pixels are 0xRRGGBB, width * height of them.
    unsigned long (*createWindow)(const char* title, int x, int y, int width, int height);
    void          (*destroyWindow)(unsigned long id);
    unsigned int* (*windowBuffer)(unsigned long id);  // draw the next frame here
    unsigned int* (*swapWindow)(unsigned long id);    // show it; returns the next buffer

    // v4: input
    int (*pollEvent)(unsigned long id, WindowEvent* out);   // 1 = got one, 0 = none left

    // v5: consoles, processes, text (what a terminal needs)
    void (*consoleOpen)(void);                  // own console: what this program and the
                                                // programs it starts print lands in it
    unsigned long (*consoleRead)(char* buf, unsigned long max);  // bytes printed since last read
    long (*spawn)(const char* path, int argc, char** argv);      // child id, < 0 = error
    int  (*processStatus)(long id, long* exitCode, char* why, unsigned long whyMax);
                                                // 0 running, 1 ended (reaped), -1 not a child
    void (*kill)(long id);                      // own children only
    int  (*isDir)(const char* path);
    void (*drawText)(unsigned int* buf, int width, int height, int x, int y,
                     const char* text, unsigned int color, float scale);
                                                // text may hold c[RRRGGGBBB; color codes
    void (*textSize)(float scale, int* charWidth, int* charHeight);  // monospace
} KernelApi;

// spawn errors
#define UNHOLY_ERR_NOT_FOUND  -12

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
static inline unsigned long createWindow(const char* title, int x, int y, int width, int height) {
    return __kapi->createWindow(title, x, y, width, height);
}
static inline void destroyWindow(unsigned long id)         { __kapi->destroyWindow(id); }
static inline unsigned int* windowBuffer(unsigned long id) { return __kapi->windowBuffer(id); }
static inline unsigned int* swapWindow(unsigned long id)   { return __kapi->swapWindow(id); }
static inline int pollEvent(unsigned long id, WindowEvent* out) { return __kapi->pollEvent(id, out); }
static inline void consoleOpen(void)                            { __kapi->consoleOpen(); }
static inline unsigned long consoleRead(char* buf, unsigned long max) { return __kapi->consoleRead(buf, max); }
static inline long spawn(const char* path, int argc, char** argv) { return __kapi->spawn(path, argc, argv); }
static inline int processStatus(long id, long* exitCode, char* why, unsigned long whyMax) {
    return __kapi->processStatus(id, exitCode, why, whyMax);
}
static inline void kill(long id)                                { __kapi->kill(id); }
static inline int isDir(const char* path)                       { return __kapi->isDir(path); }
static inline void drawText(unsigned int* buf, int width, int height, int x, int y,
                            const char* text, unsigned int color, float scale) {
    __kapi->drawText(buf, width, height, x, y, text, color, scale);
}
static inline void textSize(float scale, int* charWidth, int* charHeight) { __kapi->textSize(scale, charWidth, charHeight); }
#endif

#ifdef __cplusplus
}
#endif

#endif
