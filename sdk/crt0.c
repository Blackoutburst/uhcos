#include <unholy.h>

const KernelApi* __kapi;

int main(int argc, char** argv);

int _start(const KernelApi* api, int argc, char** argv) {
    __kapi = api;
    int r = main(argc, argv);
    return r;
}
