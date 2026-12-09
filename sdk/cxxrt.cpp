// C++ runtime support: functions the compiler calls on its own for C++ code.
// (.cpp and not .cc: the repo's .gitignore ignores *.cc, as unholyc output.)

#include <stddef.h>
#include <unholy.h>

void* operator new(size_t size) { return __kapi->malloc(size); }
void* operator new[](size_t size) { return __kapi->malloc(size); }
void operator delete(void* ptr) noexcept { __kapi->free(ptr); }
void operator delete[](void* ptr) noexcept { __kapi->free(ptr); }
void operator delete(void* ptr, size_t) noexcept { __kapi->free(ptr); }
void operator delete[](void* ptr, size_t) noexcept { __kapi->free(ptr); }

extern "C" {

// Called through the vtable slot of a pure virtual function, which only
// happens from a constructor or destructor of an abstract class. There is
// no safe way back: report it and stop (ring 0, so this hangs the OS).
void __cxa_pure_virtual() {
    __kapi->print("fatal: pure virtual function called");
    for (;;) __asm__ volatile ("cli; hlt");
}

}
