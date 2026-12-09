// Exercises the C++ runtime pieces of the SDK.
#include <new>
#include <unholy.h>

struct Noisy {
    const char* name;
    Noisy(const char* n) : name(n) { print(name); }
    ~Noisy() { print("global destructor ran"); }
};

// Needs crt0's .init_array loop (constructor) and __cxa_atexit (destructor).
Noisy global("global constructor ran");

struct Shape {
    virtual const char* kind() const = 0;
    virtual ~Shape() {}
};

struct Square : Shape {
    const char* kind() const override { return "virtual call: square"; }
};

static int counter() {
    static Noisy once("static local constructed once");   // -fno-threadsafe-statics
    static int n = 0;
    return ++n;
}

int main(int argc, char** argv) {
    (void)argc; (void)argv;
    Shape* s = new Square();          // operator new -> __kapi->malloc
    print(s->kind());
    delete s;                         // virtual destructor + sized operator delete

    int* arr = new int[4]{1, 2, 3, 4};
    print(arr[3] == 4 ? "new[] ok" : "new[] BROKEN");
    delete[] arr;

    alignas(Square) unsigned char buf[sizeof(Square)];
    Shape* p = new (buf) Square();    // placement new from <new>
    print(p->kind());
    p->~Shape();

    counter();
    print(counter() == 2 ? "static local ok" : "static local BROKEN");

    return 0;
}
