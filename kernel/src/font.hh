#ifndef UHC_TOSTRING_DEFINED
#define UHC_TOSTRING_DEFINED
template<typename T> inline const char* uhc_tostring(const T&) { return "[object]"; }
#endif
#line 1 "src/font.uhh"
#pragma once
#include <memory.hh>

namespace Font {
    void getChar(const unsigned char c, unsigned char buff[]);
};
