#ifndef UHC_TOSTRING_DEFINED
#define UHC_TOSTRING_DEFINED
template<typename T> inline const char* uhc_tostring(const T&) { return "[object]"; }
#endif
#line 1 "src/clock.uhc"
#include <clock.hh>
#include <ioport.hh>

namespace Clock {
    unsigned long long tsc_per_ms = 0;

    void init() {
        unsigned long long best = ~(unsigned long long)0;
        for (int i = 0; i < 3; i++) {
            unsigned long long r = __calibrate(50);
            if (r < best) best = r;
        };
        tsc_per_ms = best;
    };

    unsigned long long ms() {
        return __rdtsc() / tsc_per_ms;
    };

    unsigned long long __rdtsc() {
        unsigned int lo, hi;
        asm volatile ("rdtsc" : "=a"(lo), "=d"(hi));
        return ((unsigned long long)hi << 32) | lo;
    };

    unsigned long long __calibrate(unsigned int ms) {
        unsigned short count = (unsigned short)(PIT_HZ * ms / 1000);

        unsigned char ctrl = IOPort::in(0x61);
        IOPort::out(0x61, (ctrl & ~0x02) | 0x01);

        IOPort::out(0x43, 0xB0);
        IOPort::out(0x42, count & 0xFF);
        IOPort::out(0x42, count >> 8);

        unsigned long long start = __rdtsc();
        while ((IOPort::in(0x61) & 0x20) == 0) {};
        unsigned long long end = __rdtsc();

        return (end - start) / ms;
    };

};
