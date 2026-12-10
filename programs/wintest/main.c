#include <unholy.h>

int main(int argc, char** argv) {
    unsigned int windowWidth = 800;
    unsigned int windowHeight = 600;
    unsigned long id = createWindow("C Window", 100, 50, windowWidth, windowHeight);
    unsigned int* buffer = windowBuffer(id);

    while (1) {
        unsigned int* framebuffer = windowBuffer(id);
        for (unsigned int i = 0; i < windowWidth * windowHeight; i++) {
            unsigned int x = i % windowWidth;
            unsigned int y = i / windowWidth;
            framebuffer[i] = (0 << 16)
                        | ((x * 255 / (windowWidth - 1)) << 8)
                        |  (y * 255 / (windowHeight - 1));
        }
        
        swapWindow(id);
        sleep(16);
    }

    return 0;
}
