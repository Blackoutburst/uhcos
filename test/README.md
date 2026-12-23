# Headless test

Builds the OS and runs it in QEMU with no screen, no KVM and no root.

```sh
make headless                       # build everything, boot, load a page in the browser
python3 test/browser.py --no-build  # the same, with what is already built
```

Screenshots and logs go to `headless/`. Your `data.img` is never opened: the
programs are put on `headless/data.img`, and each run uses a copy of it.

Exit code of the scripts (`make` itself turns any failure into 2):
0 passed, 1 other error, 2 build failure, 3 kernel panic or reset, 4 timeout.
A failed run saves `headless/<name>-failure.png`.

## Requirements

Python 3.7+, `make`, `git`, `curl`, `gcc`, `g++`, `lld`, `xorriso`, `mtools` and
`qemu-system-x86` (Debian/Ubuntu names). The first build downloads what
`make all` and `make programs` do. `unholyc` is taken from `PATH`, else a pinned
commit is built in `headless/`. On Linux the compilers are `gcc` and `g++`;
for others: `make headless CC=clang CXX=clang++`.

## Another test

```python
#!/usr/bin/env python3
import uhcos

def test():
    with uhcos.Machine("chat") as os:           # names the screenshots
        os.wait_desktop()
        os.start("chat 10.0.2.2")               # types it in a terminal
        os.wait_color("chat window", (30, 30, 30), box=(130, 100, 600, 300))
        os.type("Hello!\n")                     # US QWERTY
        os.keys("ctrl", "l")                    # QEMU's key names
        os.wait("message", lambda: received, timeout=10)
        os.screenshot("sent")                   # headless/chat-sent.png

uhcos.main(test)
```

- Every program in `programs/` is built and in `/bin`.
- Waits stop at once if the kernel panics. `wait` takes any condition,
  `wait_color` wants `share` (half by default) of a box of the screen
  (x, y, width, height; it is 1280 x 800) to be exactly one color.
- The guest reaches a server on this machine's 127.0.0.1 at 10.0.2.2, and the
  internet as usual.
- `os.qmp(...)` runs any QEMU monitor command.

## Limits

- It boots with BIOS, like `make run-bios`, not UEFI like `make run`.
- The CPU has no local APIC (`-apic`): QEMU 6.2 without KVM drops every PIC
  interrupt once the kernel has turned the local APIC off.
