// evtest: a window that prints its events and paints where it is clicked.
// Close it with its close box.
#include <unholy.h>

#define W 300
#define H 200

static char* putNum(char* p, int n) {
    char tmp[12];
    int i = 0;
    if (n < 0) { *p++ = '-'; n = -n; }
    do { tmp[i++] = '0' + n % 10; n /= 10; } while (n);
    while (i) *p++ = tmp[--i];
    return p;
}

static void say(const char* what, int a, int b) {
    char buf[64];
    char* p = buf;
    for (const char* s = "evtest: "; *s; s++) *p++ = *s;
    for (const char* s = what; *s; s++) *p++ = *s;
    *p++ = ' ';
    p = putNum(p, a);
    *p++ = ',';
    p = putNum(p, b);
    *p = 0;
    print(buf);
}

int main(int argc, char** argv) {
    unsigned long id = createWindow("evtest", 400, 150, W, H);
    unsigned int* canvas = malloc(W * H * sizeof(unsigned int));   // too big for the 64 KiB stack
    for (int i = 0; i < W * H; i++) canvas[i] = 0x202020;

    while (1) {
        WindowEvent e;
        while (pollEvent(id, &e)) {
            switch (e.type) {
            case EVENT_MOUSE_DOWN:
                say("down at", e.x, e.y);
                for (int y = e.y - 5; y < e.y + 5; y++)
                    for (int x = e.x - 5; x < e.x + 5; x++)
                        if (x >= 0 && y >= 0 && x < W && y < H) canvas[y * W + x] = 0xFFFF00;
                break;
            case EVENT_MOUSE_UP:   say("up at", e.x, e.y); break;
            case EVENT_KEY_DOWN:   say("key / symbol", e.key, e.symbol); break;
            case EVENT_FOCUS_IN:   say("focus in", 0, 0); break;
            case EVENT_FOCUS_OUT:  say("focus out", 0, 0); break;
            case EVENT_CLOSE:
                say("close", 0, 0);
                destroyWindow(id);
                free(canvas);
                return 0;
            }
        }
        unsigned int* px = windowBuffer(id);
        for (int i = 0; i < W * H; i++) px[i] = canvas[i];
        swapWindow(id);
        sleep(16);
    }
}
