# UnholyC OS SDK

Build C, C++ and UnholyC programs for UnholyC OS on any machine.

## Requirements

- `clang` (any host, it cross-compiles) **or** a GCC that targets x86-64 ELF
  (`x86_64-elf-gcc`, or the system `gcc` on x86-64 Linux)
- `ld.lld` **or** GNU `ld` for x86-64 ELF
- `unholyc` in `PATH`, only for `.uhc` programs

## Usage

```sh
unholy-sdk/bin/unholy-cc -o hello.elf hello.c
unholy-sdk/bin/unholy-cc -o app.elf main.cpp util.cpp
unholy-sdk/bin/unholy-cc -o tool.elf main.uhc other.uhc
CC=x86_64-elf-gcc LD=x86_64-elf-ld unholy-sdk/bin/unholy-cc -o hello.elf hello.c
unholy-sdk/bin/unholy-cc -c lib.c -o lib.o                 # compile only
unholy-sdk/bin/unholy-cc -o app.elf main.c lib.o           # link objects in
```

Copy the result to `/bin/<name>.elf` on the OS data disk (FAT32, name at most
8 characters) and type `<name>` in the shell. With mtools:

```sh
mcopy -o -i data.img hello.elf ::/bin/hello.elf
```

## Writing programs

```c
#include <unholy.h>

int main(int argc, char** argv) {
    print("Hello!");
    return 0;           // shown by the shell if not 0
}
```

- `main` must be exactly `int main(int argc, char** argv)` (`I32 main(I32 argc, I8** argv)`
  in UnholyC): it has C linkage so the startup code can find it.
- Kernel functions: `print`, `malloc`, `free`, `sleep(ms)`, `yield()`, `uptime()`
  (see `include/unholy.h`), `exit(code)`.
- Windows (API v3/v4): `createWindow`, `windowBuffer`, `swapWindow`, `destroyWindow`,
  `pollEvent` (mouse in window coordinates, keys when focused, `EVENT_CLOSE`).
  Key / mouse codes are in `include/unholy_keys.h`. Example: `programs/evtest`.
- Terminal API (v5): `consoleOpen` / `consoleRead` (what the program and its
  children print), `spawn` / `processStatus` (own children only), `kill`,
  `isDir`, `drawText` / `textSize`. Example: `programs/term` (UnholyC).
  A program's children are stopped when it ends.
- Directories (v6): `readDir` (entry by entry), `setCwd` / `getCwd`. A program
  starts in the current directory of the one that started it, and every path
  may be relative to it. Example: `programs/ls`.
- Tasks (v7): `schedulerAt` copies the state of the index-th task into a
  `TaskInfo`. `kill` stops any program, but not kernel tasks.
  Examples: `programs/ps`, `programs/kill`.
- Files (v9): `fileSize`, `readFile` (any part of a file), `writeFile` (replaces
  the whole file), `removeFile`. Example: `ports/doom`.
- Network (v10): `netResolve` (DNS), `netConnect` / `netSend` / `netRecv` /
  `netClose` (TCP, outgoing connections only; no TLS). Addresses are in host
  order. `netRecv` with a timeout of 0 never waits. Needs an e1000 network
  card (`make run` adds one). Example: `programs/browser`.
- Text (v12): `drawText` draws UTF-8 with the kernel's TrueType font (Open
  Sans), anti-aliased and not fixed-width. `textWidth(text, length, scale)`
  gives the pixels a piece of text takes: use it to place cursors and wrap
  lines (`textSize` still gives the line height). Example: `programs/browser`.
- Images (v11): `imageDecode` turns a PNG, JPEG, GIF, BMP... file in memory
  into pixels (the kernel's stb_image). Example: `programs/browser`.
- Date (v13): `date` gives the seconds since 1970 from the computer's CMOS
  clock, taken as UTC. Example: `ports/tls`.
- TLS: not in the kernel. `ports/tls` opens connections that check who the
  server is (`programs/tlsget` shows how), with BearSSL from `ports/bearssl`.
  The browser has its own `tls.c`, which does not check certificates.
- Programs run as tasks, preempted every 10 ms: a busy loop does not freeze the
  OS. Start one in the background with `prog args &`; `ps` lists tasks, `kill <id>`
  or Ctrl+C (foreground) stops one.
- C/C++: there is no libc beyond `<unholy.h>`, `<string.h>` (mem*) and the
  freestanding headers (`<stdint.h>`, `<stddef.h>`, `<new>`, `<cstdint>`...).
- UnholyC: the same std as the kernel (`String`, `List`, `Vector`, `forEach`,
  `itoa`...) from `uhc/std`. A std panic prints a message and exits with -1.
- Programs run in ring 0, with safety nets against accidents only:
  - a CPU exception (null pointer, divide by zero...) kills the program and
    prints the faulting program address (look it up with `llvm-objdump -d`);
  - Ctrl+C kills a running program;
  - memory still allocated when a program ends is freed by the kernel.

  Nothing stops a program that disables interrupts (`cli`), overflows the
  stack or writes over kernel memory: that still takes the OS down.

## Layout

```
bin/unholy-cc        the build script
include/             unholy.h (kernel API), string.h
include/c, cxx/      freestanding C / C++ headers (licenses/)
lib/crt0.o           startup: constructors, main, destructors, exit
lib/string.o         memcpy, memset, memmove, memcmp
lib/cxxrt.o          operator new/delete, __cxa_pure_virtual
uhc/std/             UnholyC std, shared with the kernel
uhc/runtime.uhc      program side of the std hooks (print, Panic)
```

The SDK must not be newer than the kernel it runs on: a program built for
`UNHOLY_API_VERSION` N needs a kernel with version N or later.
