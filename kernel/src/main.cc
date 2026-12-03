#ifndef UHC_TOSTRING_DEFINED
#define UHC_TOSTRING_DEFINED
template<typename T> inline const char* uhc_tostring(const T&) { return "[object]"; }
#endif
#line 1 "src/main.uhc"
#include <cstddef>
#include <cstdint>
#include <limine.h>
#include <font.hh>
#include <keyboard.hh>
#include <clock.hh>

namespace {

    __attribute__((used, section(".limine_requests")))
    volatile unsigned long long limine_base_revision[] = LIMINE_BASE_REVISION(6);

};

namespace {

    __attribute__((used, section(".limine_requests")))
    volatile limine_framebuffer_request framebuffer_request = {
        .id = LIMINE_FRAMEBUFFER_REQUEST_ID,
        .revision = 0,
        .response = nullptr
    };

};

namespace {

    __attribute__((used, section(".limine_requests_start")))
    volatile unsigned long long limine_requests_start_marker[] = LIMINE_REQUESTS_START_MARKER;

    __attribute__((used, section(".limine_requests_end")))
    volatile unsigned long long limine_requests_end_marker[] = LIMINE_REQUESTS_END_MARKER;

};

namespace {
    [[noreturn]] void hcf() {
        for (;;) {
            #if defined(__x86_64__)
                asm volatile ("hlt" ::: "memory");
            #elif defined(__aarch64__) || defined(__riscv)
                asm volatile ("wfi" ::: "memory");
            #elif defined(__loongarch64)
                asm volatile ("idle 0" ::: "memory");
            #endif
        };
    };

};

extern "C" {

int __cxa_atexit(void(*)(void*), void*, void*) {
    return 0;
};

void __cxa_pure_virtual() {
    hcf();
};

void __cxa_deleted_virtual() {
    hcf();
};

void* __dso_handle;

int __cxa_guard_acquire(unsigned long long* guard) {
    return *(unsigned char*)(guard) == 0;
};

void __cxa_guard_release(unsigned long long* guard) {
    *(unsigned char*)(guard) = 1;
};

};

extern void (*__init_array_start[])();
extern void (*__init_array_end[])();

extern void (*__ctors_start[])();
extern void (*__ctors_end[])();

namespace {

    int fb_channel(unsigned char value, unsigned char mask_size, unsigned char mask_shift) {
        unsigned long long max = ((unsigned long long)1 << mask_size) - 1;
        return (unsigned int)((value * max / 255) << mask_shift);
    };

    unsigned int fb_pixel(limine_framebuffer* fb, unsigned char red, unsigned char green, unsigned char blue) {
        return fb_channel(red, fb->red_mask_size, fb->red_mask_shift)
            | fb_channel(green, fb->green_mask_size, fb->green_mask_shift)
            | fb_channel(blue, fb->blue_mask_size, fb->blue_mask_shift);
    };

    void quad(limine_framebuffer* fb, int x, int y, int w, int h, unsigned char r, unsigned char g, unsigned char b) {
        volatile unsigned int* fb_ptr = (volatile unsigned int*)(fb->address);
        
        for (int oy = y; oy < y + h && oy < (int)fb->height; oy++) {
            for (int ox = x; ox < x + w && ox < (int)fb->width; ox++) {
                fb_ptr[oy * (fb->pitch / 4) + ox] = fb_pixel(fb, r, g, b);
            };
        };
    };

    void drawChar(limine_framebuffer* fb, unsigned char buff[], int x, int y, int scale) {
        for (int i = 0; i < 25; i++) {
            int xo = (i % 5 * scale);
            int yo = (i / 5 * scale);
            buff[i] ? quad(fb, x + xo, y + yo, scale, scale, 255, 255, 255) : quad(fb, x + xo, y + yo, scale, scale, 0, 0, 0);
        };
    };

};

extern "C" void kmain() {
    if (LIMINE_BASE_REVISION_SUPPORTED(limine_base_revision) == false) {
        hcf();
    };

    for (void (**ctor)() = __init_array_start; ctor < __init_array_end; ) {
        (*ctor++)();
    };
    for (void (**ctor)() = __ctors_end; ctor > __ctors_start; ) {
        (*--ctor)();
    };

    if (framebuffer_request.response == nullptr|| framebuffer_request.response->framebuffer_count < 1) {
        hcf();
    };

    for (size_t i = 0; i < framebuffer_request.response->framebuffer_count; i++) {
        limine_framebuffer *framebuffer = framebuffer_request.response->framebuffers[i];

        if (framebuffer->memory_model != LIMINE_FRAMEBUFFER_RGB || framebuffer->bpp != 32) {
            hcf();
        };

        Clock::init();
        unsigned long long now = Clock::ms();
        unsigned char visible = 1;

        for(;;) {
            unsigned char key = Keyboard::poll();
            unsigned char letter = Keyboard::getChar(key);
            if (letter) {
                int scale = 10;
                unsigned char buff[25] = { 0 };
                Font::getChar(letter, buff);
                drawChar(framebuffer, buff, 10, 10, scale);
            };

            if (Clock::ms() - now >= 500) {
                now = Clock::ms();
                visible = !visible;

                quad(framebuffer, 100, 100, 100, 100, 255 * visible, 255 * visible, 255 * visible);
            };
            
            
            
        };
        
    };
    hcf();
};
