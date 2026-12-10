#include <unholy.h>

int main(int argc, char** argv) {
    unsigned int windowWidth = 600;
    unsigned int windowHeight = 400;
    unsigned long id = createWindow("C Window 2", 500, 300, windowWidth, windowHeight);
    unsigned int* buffer = windowBuffer(id);

    while (1) {
        unsigned int* framebuffer = windowBuffer(id);
        for (unsigned int i = 0; i < windowWidth * windowHeight; i++) {
            unsigned int x = i % windowWidth;
            unsigned int y = i / windowWidth;
            framebuffer[i] = ((x * 255 / (windowWidth - 1)) << 16)
                        | ((y * 255 / (windowHeight - 1)) << 8)
                        |  0;
        }
        
        swapWindow(id);
        sleep(16);
    }

    return 0;
}
