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

#define UNHOLY_API_VERSION 9

#include "unholy_keys.h"   // KEY_*, MOD_*, MOUSE_*
#include "unholy_task.h"   // TASK_*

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

// Directory entry (readDir).
typedef struct DirEntry {
    char name[64];            // NUL-terminated (8.3 today, room for long names)
    unsigned int isDir;       // 1 = directory
    unsigned int size;        // bytes, 0 for directories
} DirEntry;

// Copy of a task's state (schedulerAt).
typedef struct TaskInfo {
    unsigned int id;
    unsigned int state;       // TASK_*
    unsigned int isProgram;   // 0 = kernel task
    char name[32];            // NUL-terminated (cut to 15 characters today)
    unsigned long cpuMs;      // CPU time used
} TaskInfo;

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
    int  (*kill)(long id);                      // any program (before v7: own children only, no result)
                                                // 0 = ok, < 0 = error
    int  (*isDir)(const char* path);
    void (*drawText)(unsigned int* buf, int width, int height, int x, int y,
                     const char* text, unsigned int color, float scale);
                                                // text may hold c[RRRGGGBBB; color codes
    void (*textSize)(float scale, int* charWidth, int* charHeight);  // monospace

    // v6: directories. Each program has a current directory, inherited from
    // the one that started it: every path given to the API may be relative to it.
    int (*readDir)(const char* path, unsigned int index, DirEntry* out);
                                                // 1 = got entry number `index`, 0 = no more, < 0 = error
    int (*setCwd)(const char* path);            // 0 = ok, < 0 = error
    unsigned long (*getCwd)(char* buf, unsigned long max);
                                                // absolute path; returns its full length (cut if >= max)

    // v7: tasks
    int (*schedulerAt)(unsigned int index, TaskInfo* out);
                                                // 1 = got task number `index`, 0 = no more. Tasks may start
                                                // or end between two calls, which shifts the numbers
    int  (*skill)(long id);

    // v9: files. Results < 0 are errors.
    long (*fileSize)(const char* path);         // bytes
    long (*readFile)(const char* path, unsigned long offset, void* buf, unsigned long max);
                                                // bytes read, 0 = end of file
    long (*writeFile)(const char* path, const void* buf, unsigned long size);
                                                // replaces the whole file (created if needed)
    int  (*removeFile)(const char* path);       // file or empty directory, 0 = ok
} KernelApi;

// Errors (spawn, readDir, setCwd, kill, files)
#define UNHOLY_ERR_NOT_FOUND  -12
#define UNHOLY_ERR_NOT_DIR    -13
#define UNHOLY_ERR_IS_DIR     -14
#define UNHOLY_ERR_KERNEL_TASK -40   // kill: not a program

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
static inline int kill(long id)                                 { return __kapi->kill(id); }
static inline int isDir(const char* path)                       { return __kapi->isDir(path); }
static inline void drawText(unsigned int* buf, int width, int height, int x, int y,
                            const char* text, unsigned int color, float scale) {
    __kapi->drawText(buf, width, height, x, y, text, color, scale);
}
static inline void textSize(float scale, int* charWidth, int* charHeight) { __kapi->textSize(scale, charWidth, charHeight); }
static inline int readDir(const char* path, unsigned int index, DirEntry* out) { return __kapi->readDir(path, index, out); }
static inline int setCwd(const char* path)                      { return __kapi->setCwd(path); }
static inline unsigned long getCwd(char* buf, unsigned long max) { return __kapi->getCwd(buf, max); }
static inline int schedulerAt(unsigned int index, TaskInfo* out) { return __kapi->schedulerAt(index, out); }
static inline int skill(long id)                                 { return __kapi->skill(id); }
static inline long fileSize(const char* path)                   { return __kapi->fileSize(path); }
static inline long readFile(const char* path, unsigned long offset, void* buf, unsigned long max) {
    return __kapi->readFile(path, offset, buf, max);
}
static inline long writeFile(const char* path, const void* buf, unsigned long size) {
    return __kapi->writeFile(path, buf, size);
}
static inline int removeFile(const char* path)                  { return __kapi->removeFile(path); }
#endif

#ifdef __cplusplus
}
#endif

#endif
