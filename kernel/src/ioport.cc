#ifndef UHC_TOSTRING_DEFINED
#define UHC_TOSTRING_DEFINED
template<typename T> inline const char* uhc_tostring(const T&) { return "[object]"; }
#endif
#line 1 "src/ioport.uhc"
#include <ioport.hh>

namespace IOPort {
    unsigned char in(unsigned short port) {
        unsigned char v;
        asm volatile ("inb %1, %0" : "=a"(v) : "Nd"(port));
        return v;
    };
    
    void out(unsigned short port, unsigned char val) {
        asm volatile ("outb %0, %1" : : "a"(val), "Nd"(port));
    };
};
