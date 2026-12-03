#ifndef UHC_TOSTRING_DEFINED
#define UHC_TOSTRING_DEFINED
template<typename T> inline const char* uhc_tostring(const T&) { return "[object]"; }
#endif
#line 1 "src/clock.uhh"
#pragma once

namespace Clock {

    #define PIT_HZ 1193182

    void init();
    unsigned long long ms();
    
    unsigned long long __rdtsc();
    unsigned long long __calibrate(unsigned int ms);
};
