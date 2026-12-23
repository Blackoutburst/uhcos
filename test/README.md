# Headless test

Builds the OS and runs it in QEMU with no screen, no KVM and no root.

```sh
make headless                       # build everything, boot, load a page in the browser
python3 test/browser.py --no-build  # the same, with what is already built
python3 test/tls.py --no-build      # ports/tls: which servers it accepts and refuses
python3 test/chat.py --no-build     # programs/cchan with a server that runs here
python3 test/chat.py --no-build many flood  # only these parts: time to open, requests
python3 test/answer.py              # its reading of hostile answers, without QEMU
python3 test/programs.py --no-build # Machine.finish, the wait for a program's end
```

Screenshots and logs go to `headless/`. Your `data.img` is never opened: the
programs are put on `headless/data.img`, and each run uses a copy of it.

Exit code of the scripts (`make` itself turns any failure into 2):
0 passed, 1 other error, 2 build failure, 3 kernel panic or reset, 4 timeout,
5 a program crashed.
A failed run saves `headless/<name>-failure.png`.

## Requirements

Python 3.7+, `make`, `git`, `curl`, `gcc`, `g++`, `lld`, `xorriso`, `mtools` and
`qemu-system-x86` (Debian/Ubuntu names). The first build downloads what
`make all` and `make programs` do. `unholyc` is taken from `PATH`, else a pinned
commit is built in `headless/`. `test/tls.py` and `test/chat.py` also need
`openssl`, and `test/tls.py` the internet unless given `--offline`. On Linux the
compilers are `gcc` and `g++`; for others: `make headless CC=clang CXX=clang++`.

## Another test

```python
#!/usr/bin/env python3
import uhcos

def test():
    with uhcos.Machine("chat") as os:           # names the screenshots
        os.wait_desktop()
        chat = os.start("chat 10.0.2.2")        # types it in a terminal
        os.wait_color("chat window", (30, 30, 30), box=(130, 100, 600, 300))
        os.type("Hello!\n")                     # US QWERTY
        os.keys("ctrl", "l")                    # QEMU's key names
        os.wait("message", lambda: received, timeout=10)
        os.screenshot("sent")                   # headless/chat-sent.png
        os.keys("esc")
        code = os.finish(chat)                  # its exit code, once it ended

uhcos.main(test)
```

- Every program in `programs/` is built and in `/bin`.
- `finish` fails with `ProgramCrash` if the kernel stopped the program (crash,
  Ctrl+C) or could not start it. For that, `start` types `run <n> <command>`:
  `test/guest/run.c`, only on the test's disk, starts the program and writes how
  it ended to a file there.
- `Machine(name, disk, rdrand=False, date="2009-01-01T00:00:00")`: a CPU without
  random numbers, another date in the CMOS clock. `add_program` builds a program
  that is not in `programs/` onto a disk.
- Waits stop at once if the kernel panics. `wait` takes any condition,
  `wait_color` wants `share` (half by default) of a box of the screen
  (x, y, width, height; it is 1280 x 800) to be exactly one color.
- The guest reaches a server on this machine's 127.0.0.1 at 10.0.2.2, and the
  internet as usual.
- `wait_guest` and `sleep_guest` count by the kernel's clock (`uptime`), which is
  slower than ours on a busy host: use them for what a program does after a time.
- `click(x, y)` and `wheel(steps)` use the mouse. After `finish`, `os.reason` is
  "reclaimed <n> leaked bytes" if the program did not free everything, else "".
- `os.qmp(...)` runs any QEMU monitor command.

## Limits

- It boots with BIOS, like `make run-bios`, not UEFI like `make run`.
- The CPU has no local APIC (`-apic`): QEMU 6.2 without KVM drops every PIC
  interrupt once the kernel has turned the local APIC off.
