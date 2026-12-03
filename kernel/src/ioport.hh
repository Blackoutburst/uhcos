#ifndef UHC_TOSTRING_DEFINED
#define UHC_TOSTRING_DEFINED
template<typename T> inline const char* uhc_tostring(const T&) { return "[object]"; }
#endif
#line 1 "src/ioport.uhh"
#pragma once

namespace IOPort {
    unsigned char in(unsigned short port);
    void out(unsigned short port, unsigned char val);
};
