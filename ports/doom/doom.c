// Doom for UnholyC OS: the platform side of doomgeneric.
//
//   doom [-iwad file.wad] [-warp 1 3] [-skill 4] ...
//
// Without -iwad, the WAD is looked for in the current directory, then in
// /doom. Savegames go next to it. There is no sound: the kernel has none.
//
// Arrows: move. Ctrl: fire. Space: use / open. Shift: run. Alt: strafe.
// , and . : step left / right. 1-7: weapons. Tab: map. Escape: menu.

// Both headers define KEY_ESCAPE, KEY_ENTER... with other values: keep
// Doom's under other names.
#include "doomkeys.h"
enum {
    DOOM_LEFT = KEY_LEFTARROW, DOOM_RIGHT = KEY_RIGHTARROW,
    DOOM_UP = KEY_UPARROW, DOOM_DOWN = KEY_DOWNARROW,
    DOOM_STEP_LEFT = KEY_STRAFE_L, DOOM_STEP_RIGHT = KEY_STRAFE_R,
    DOOM_USE = KEY_USE, DOOM_FIRE = KEY_FIRE, DOOM_SHIFT = KEY_RSHIFT, DOOM_ALT = KEY_RALT,
    DOOM_ESCAPE = KEY_ESCAPE, DOOM_ENTER = KEY_ENTER, DOOM_TAB = KEY_TAB,
    DOOM_BACKSPACE = KEY_BACKSPACE, DOOM_PAUSE = KEY_PAUSE,
    DOOM_F1 = KEY_F1, DOOM_F11 = KEY_F11, DOOM_F12 = KEY_F12,
};
#undef KEY_ESCAPE
#undef KEY_ENTER
#undef KEY_TAB
#undef KEY_BACKSPACE
#undef KEY_PAUSE
#undef KEY_RSHIFT
#undef KEY_RALT
#undef KEY_LALT
#undef KEY_CAPSLOCK
#undef KEY_NUMLOCK
#undef KEY_HOME
#undef KEY_END
#undef KEY_F1
#undef KEY_F2
#undef KEY_F3
#undef KEY_F4
#undef KEY_F5
#undef KEY_F6
#undef KEY_F7
#undef KEY_F8
#undef KEY_F9
#undef KEY_F10
#undef KEY_F11
#undef KEY_F12

// The types and codes of the kernel API, without its malloc()...: the ones of
// libc/ are used here.
#define __UNHOLY_KERNEL__
#include <unholy.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "doomgeneric.h"
#include "i_system.h"

#define W DOOMGENERIC_RESX
#define H DOOMGENERIC_RESY

extern const KernelApi* __kapi;         // crt0
extern int vanilla_savegame_limit;      // g_game.c

static unsigned long window;

// ---- keyboard ---------------------------------------------------------------

static unsigned char held[256];         // by KEY_*: the Doom key sent when it went down

static unsigned char toDoom(const WindowEvent* e) {
    switch (e->key) {
    case KEY_LEFT:      return DOOM_LEFT;
    case KEY_RIGHT:     return DOOM_RIGHT;
    case KEY_UP:        return DOOM_UP;
    case KEY_DOWN:      return DOOM_DOWN;
    case KEY_LCONTROL:
    case KEY_RCONTROL:  return DOOM_FIRE;
    case KEY_SPACE:     return DOOM_USE;
    case KEY_LSHIFT:
    case KEY_RSHIFT:    return DOOM_SHIFT;
    case KEY_LALT:
    case KEY_RALT:      return DOOM_ALT;
    case KEY_COMMA:     return DOOM_STEP_LEFT;
    case KEY_PERIOD:    return DOOM_STEP_RIGHT;
    case KEY_ESCAPE:    return DOOM_ESCAPE;
    case KEY_ENTER:
    case KEY_KEYPAD_ENTER: return DOOM_ENTER;
    case KEY_TAB:       return DOOM_TAB;
    case KEY_BACKSPACE: return DOOM_BACKSPACE;
    case KEY_PAUSE:     return DOOM_PAUSE;
    case KEY_F11:       return DOOM_F11;
    case KEY_F12:       return DOOM_F12;
    // Doom applies shift itself: 1 must stay 1 while running.
    case KEY_0:         return '0';
    case KEY_DASH:      return '-';
    case KEY_EQUAL:     return '=';
    }
    if (e->key >= KEY_1 && e->key <= KEY_9) return '1' + (e->key - KEY_1);
    if (e->key >= KEY_F1 && e->key <= KEY_F10) return DOOM_F1 + (e->key - KEY_F1);
    if (e->symbol >= 'A' && e->symbol <= 'Z') return e->symbol + 32;
    return e->symbol < 128 ? e->symbol : 0;
}

// Next key that went down or up. 0 = none left.
int DG_GetKey(int* pressed, unsigned char* key) {
    static int releasing = 0;           // the window lost the keyboard: release what is held
    WindowEvent e;

    for (;;) {
        while (releasing > 0) {
            unsigned char k = held[--releasing];
            held[releasing] = 0;
            if (k) {
                *pressed = 0;
                *key = k;
                return 1;
            }
        }
        if (!__kapi->pollEvent(window, &e)) return 0;

        switch (e.type) {
        case EVENT_CLOSE:
            exit(0);
        case EVENT_FOCUS_OUT:
            releasing = 256;
            break;
        case EVENT_KEY_DOWN:
            if (e.repeat || e.key >= 256) break;
            held[e.key] = toDoom(&e);
            if (!held[e.key]) break;
            *pressed = 1;
            *key = held[e.key];
            return 1;
        case EVENT_KEY_UP:
            if (e.key >= 256 || !held[e.key]) break;
            *pressed = 0;
            *key = held[e.key];
            held[e.key] = 0;
            return 1;
        }
    }
}

// ---- screen and time ----------------------------------------------------

static void quit(void) { exit(0); }

void DG_Init(void) {
    window = __kapi->createWindow("Doom", 160, 100, W, H);
    if (!window) I_Error("doom: cannot create a window");
    // I_Quit only runs the exit functions, last registered first: this one,
    // the first, ends the program.
    I_AtExit(quit, false);
}

void DG_DrawFrame(void) {
    unsigned int* out = __kapi->windowBuffer(window);
    if (!out) return;
    memcpy(out, DG_ScreenBuffer, W * H * sizeof(*out));
    __kapi->swapWindow(window);
}

void DG_SleepMs(uint32_t ms) { __kapi->sleep(ms); }
uint32_t DG_GetTicksMs(void) { return (uint32_t)__kapi->uptime(); }
void DG_SetWindowTitle(const char* title) { (void)title; }

// ---- start ------------------------------------------------------------------

int main(int argc, char** argv) {
    if (__kapi->version < 9) {
        __kapi->print("doom: needs a kernel with API v9 (files)");
        return 1;
    }

    int iwad = 0;
    for (int i = 1; i < argc; i++) if (strcmp(argv[i], "-iwad") == 0) iwad = 1;
    if (!iwad && __kapi->fileSize("doom1.wad") < 0) __kapi->setCwd("/doom");

    vanilla_savegame_limit = 0;         // it ends the game when a save is over 180 KB
    doomgeneric_Create(argc, argv);
    for (;;) doomgeneric_Tick();
}
