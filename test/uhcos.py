"""Build UnholyC OS and drive it in QEMU: no screen, no KVM, no root.

See test/README.md. Python's own library only.
"""
import contextlib
import json
import os
import re
import shutil
import signal
import socket
import struct
import subprocess
import sys
import tempfile
import time
import zlib

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, "headless")            # all this writes, but the usual build output
ISO = os.path.join(ROOT, "template-x86_64.iso")
KERNEL = os.path.join(ROOT, "kernel", "bin-x86_64", "kernel")
DISK = os.path.join(OUT, "data.img")            # as built; each Machine runs on a copy

UNHOLYC_REPO = "https://github.com/Blackoutburst/unholyc"
UNHOLYC_COMMIT = "34e2fabd5b7a56c8ba0c98b160a232b273d5f597"

# Program -> Debian/Ubuntu package.
TOOLS = {
    "make": "make", "git": "git", "curl": "curl", "cc": "gcc", "c++": "g++",
    "ld.lld": "lld", "xorriso": "xorriso", "mformat": "mtools", "mcopy": "mtools", "mtype": "mtools",
    "qemu-system-x86_64": "qemu-system-x86",
}

DESKTOP = (19, 20, 22)      # kernel/src/desktop.uhc
FOCUSED = (200, 200, 200)   # frame of the window with the focus, windowserver.uhc
TERM = (100, 100, 720, 400) # programs/term: x, y, width, height


class Failure(Exception):
    code = 1

class BuildFailure(Failure):
    code = 2

class KernelPanic(Failure):
    code = 3

class Timeout(Failure):
    code = 4

class ProgramCrash(Failure):
    code = 5


def log(text):
    print("[headless] " + text, flush=True)


# ---- build -----------------------------------------------------------------

def _start(name, command, env):
    path = os.path.join(OUT, name + ".log")
    with open(path, "w") as out:
        process = subprocess.Popen(command, cwd=ROOT, env=env, stdin=subprocess.DEVNULL,
                                   stdout=out, stderr=subprocess.STDOUT, start_new_session=True)
    return name, path, process


def _stop(process):
    # The whole group: make's children too.
    with contextlib.suppress(ProcessLookupError):
        os.killpg(process.pid, signal.SIGKILL)
    process.wait()


def _finish(jobs, deadline):
    try:
        for name, path, process in jobs:
            try:
                code = process.wait(max(0, deadline - time.monotonic()))
            except subprocess.TimeoutExpired:
                raise Timeout("build step '%s' took too long, see %s" % (name, path))
            if code:
                with open(path, errors="replace") as f:
                    print("".join(f.readlines()[-25:]), file=sys.stderr)
                raise BuildFailure("build step '%s' failed (exit code %d), see %s" % (name, code, path))
    finally:
        for _, _, process in jobs:
            _stop(process)


def _unholyc(env, deadline):
    if shutil.which("unholyc"):
        found = subprocess.run(["unholyc", "--version"], capture_output=True, text=True).stdout.strip()
        log("%s from PATH" % found)
        if found.split()[-1:] != [UNHOLYC_COMMIT[:7]]:
            log("warning: this was tested with unholyc " + UNHOLYC_COMMIT[:7])
        return
    source = os.path.join(OUT, "unholyc-" + UNHOLYC_COMMIT[:7])
    binary = os.path.join(source, "dist", "bin", "unholyc")
    if not os.path.exists(binary):
        log("unholyc is not in PATH: building " + UNHOLYC_COMMIT[:7])
        shutil.rmtree(source, ignore_errors=True)
        _finish([_start("unholyc", ["sh", "-ec",
            'git clone -q "$1" "$2"; git -C "$2" checkout -q "$3"; bash "$2/build-transpiler.sh"',
            "sh", UNHOLYC_REPO, source, UNHOLYC_COMMIT], env)], deadline)
    env["PATH"] = os.path.dirname(binary) + os.pathsep + env["PATH"]


def build(timeout=900):
    """Kernel ISO, SDK, BearSSL and programs, the programs on a new disk image."""
    began = time.monotonic()
    deadline = began + timeout
    env = dict(os.environ)
    # The makefile's own choice, clang, has to be newer than many servers have.
    cc = env.get("CC") or ("gcc" if sys.platform == "linux" else "clang")
    cxx = env.get("CXX") or ("g++" if sys.platform == "linux" else "clang++")
    missing = ["%s (package %s)" % (t, p) for t, p in TOOLS.items() if not shutil.which(t)]
    missing += [t for t in (cc, cxx) if not shutil.which(t)]
    if missing:
        raise BuildFailure("missing: " + ", ".join(missing))

    os.makedirs(OUT, exist_ok=True)
    _unholyc(env, deadline)
    with contextlib.suppress(FileNotFoundError):
        os.remove(DISK)

    make = ["make", "CC=" + cc, "CXX=" + cxx]
    log("building with %s / %s" % (cc, cxx))
    # First what both of the others need, so that they can run side by side.
    _finish([_start("deps", make + ["kernel/.deps-obtained"], env)], deadline)
    _finish([_start("kernel", make + ["all"], env),
             _start("programs", make + ["programs", "DATA_IMG=" + DISK], env)], deadline)
    add_program(DISK, "run", ["test/guest/run.c"], timeout=max(1, deadline - time.monotonic()))
    log("built in %.0f s" % (time.monotonic() - began))


def add_program(disk, name, arguments, timeout=120):
    """Build a program that is not in programs/ and put it in /bin of `disk`.
    `arguments` are those of unholy-cc: sources, and flags like a `flags` file."""
    env = dict(os.environ)
    env.setdefault("CC", "gcc" if sys.platform == "linux" else "clang")
    elf = os.path.join(OUT, name + ".elf")
    script = 'elf=$1 disk=$2 name=$3; shift 3; "$@"; mcopy -o -i "$disk" "$elf" "::/bin/$name.elf"'
    _finish([_start(name, ["sh", "-ec", script, "sh", elf, disk, name,
                           os.path.join(ROOT, "dist", "unholy-sdk", "bin", "unholy-cc"), "-o", elf] + arguments, env)],
            time.monotonic() + timeout)


# ---- screen ----------------------------------------------------------------

class Screen:
    """One picture of the display."""

    def __init__(self, ppm):
        header = re.match(rb"P6\s+(\d+)\s+(\d+)\s+255\s", ppm)
        if not header:
            raise Failure("QEMU gave a screenshot that is not a PPM file")
        self.width, self.height = int(header[1]), int(header[2])
        self.data = ppm[header.end():]
        if len(self.data) != self.width * self.height * 3:
            raise Failure("QEMU gave a truncated screenshot")

    def share(self, color, box=None):
        """How much of `box` (x, y, width, height) is exactly `color`, 0 to 1."""
        x, y, w, h = box or (0, 0, self.width, self.height)
        x1, y1 = min(x + w, self.width), min(y + h, self.height)
        if x1 <= x or y1 <= y:
            return 0.0
        rows = b"".join(self.data[(r * self.width + x) * 3:(r * self.width + x1) * 3] for r in range(y, y1))
        match = -1
        for channel, value in enumerate(color):
            table = bytes(i == value for i in range(256))
            match &= int.from_bytes(rows[channel::3].translate(table), "big")
        return bin(match).count("1") / (w * h)

    def save(self, path):
        def chunk(kind, data):
            return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))
        line = self.width * 3
        raw = b"".join(b"\0" + self.data[i:i + line] for i in range(0, len(self.data), line))
        with open(path, "wb") as f:
            f.write(b"\x89PNG\r\n\x1a\n"
                    + chunk(b"IHDR", struct.pack(">IIBBBBB", self.width, self.height, 8, 2, 0, 0, 0))
                    + chunk(b"IDAT", zlib.compress(raw)) + chunk(b"IEND", b""))


# ---- keyboard: US QWERTY -----------------------------------------------------

KEYS = {c: (c,) for c in "abcdefghijklmnopqrstuvwxyz0123456789"}
KEYS.update({c.upper(): ("shift", c) for c in "abcdefghijklmnopqrstuvwxyz"})
KEYS.update({s: ("shift", d) for s, d in zip(")!@#$%^&*(", "0123456789")})
for _name, _plain, _shifted in (
        ("minus", "-", "_"), ("equal", "=", "+"), ("bracket_left", "[", "{"), ("bracket_right", "]", "}"),
        ("semicolon", ";", ":"), ("apostrophe", "'", '"'), ("grave_accent", "`", "~"),
        ("backslash", "\\", "|"), ("comma", ",", "<"), ("dot", ".", ">"), ("slash", "/", "?")):
    KEYS[_plain], KEYS[_shifted] = (_name,), ("shift", _name)
KEYS.update({" ": ("spc",), "\n": ("ret",), "\t": ("tab",)})


# ---- machine -----------------------------------------------------------------

class Machine:
    """The OS running in QEMU. Use it in a `with`: that starts and stops it."""

    def __init__(self, name="run", disk=DISK, rdrand=True, date=None):
        """rdrand: whether the CPU has random numbers. date: what the CMOS clock
        says at the start ("2026-12-31T12:00:00"), None for the real UTC time."""
        self.name = name
        self.disk = disk
        self.cpu = "qemu64,-apic" + (",+rdrand" if rdrand else ",-rdrand")
        self.date = date or "utc"
        self.programs = 0
        self.ticks = None           # address of the kernel's clock, see uptime()
        self.reason = ""
        self.process = None
        self.connection = None

    def __enter__(self):
        os.makedirs(OUT, exist_ok=True)
        self.dir = tempfile.mkdtemp(prefix="uhcos-")    # short: socket paths have a limit
        try:
            self._boot()
        except BaseException:
            self._close()
            raise
        return self

    def __exit__(self, kind, error, trace):
        try:
            if kind:
                with contextlib.suppress(Exception):
                    self.screenshot("failure")
        finally:
            self._close()

    def _boot(self):
        disk = os.path.join(self.dir, "data.img")
        shutil.copyfile(self.disk, disk)
        monitor = os.path.join(self.dir, "qmp")
        # The machine of `make run-bios` (QEMUFLAGS in GNUmakefile), and a
        # display the 960 pixels wide browser fits in.
        # -apic: the kernel turns the local APIC off to get the PIC's
        # interrupts directly, but QEMU 6.2 without KVM then drops them all (no
        # timer, no keyboard). A CPU made without one gets them.
        command = ["qemu-system-x86_64", "-M", "q35", "-accel", "tcg", "-cpu", self.cpu, "-m", "2G",
                   "-rtc", "base=" + self.date,
                   "-cdrom", ISO, "-boot", "d",
                   "-device", "piix3-ide,id=ide",
                   # cache=unsafe: the kernel flushes after each write and gives up
                   # after about a second (ATA.TIMEOUT), which a busy host's fsync
                   # can take: the write then fails. This disk is thrown away.
                   "-drive", "id=data,file=%s,format=raw,if=none,cache=unsafe" % disk,
                   "-device", "ide-hd,drive=data,bus=ide.0",
                   "-netdev", "user,id=net0", "-device", "e1000,netdev=net0",
                   "-vga", "none", "-device", "VGA,edid=on,xres=1280,yres=800",
                   "-display", "none", "-no-reboot",
                   "-qmp", "unix:%s,server=on,wait=off" % monitor]
        self.log_path = os.path.join(OUT, self.name + "-qemu.log")
        with open(self.log_path, "w") as out:
            self.process = subprocess.Popen(command, stdin=subprocess.DEVNULL, stdout=out, stderr=out)
        self.started = time.monotonic()
        self.connection = socket.socket(socket.AF_UNIX)
        self.connection.settimeout(10)
        while True:
            try:
                self.connection.connect(monitor)
                break
            except OSError:
                self._alive()
                if time.monotonic() - self.started > 10:
                    raise Timeout("QEMU did not open its monitor")
                time.sleep(0.05)
        self.replies = self.connection.makefile("r")
        self._read()                    # greeting
        self.qmp("qmp_capabilities")

    def _close(self):
        if self.connection:
            self.connection.close()
        if self.process:
            self.process.kill()
            self.process.wait()
        shutil.rmtree(self.dir, ignore_errors=True)

    def _alive(self):
        # -no-reboot: a triple fault ends QEMU.
        if self.process.poll() is not None:
            raise KernelPanic("QEMU stopped (exit code %d): the machine reset, or see %s"
                              % (self.process.returncode, self.log_path))

    def _read(self):
        try:
            line = self.replies.readline()
        except socket.timeout:
            raise Timeout("QEMU's monitor does not answer")
        except OSError:
            line = ""
        if not line:
            with contextlib.suppress(subprocess.TimeoutExpired):
                self.process.wait(2)
            self._alive()
            raise Failure("QEMU closed its monitor")
        return json.loads(line)

    def qmp(self, command, **arguments):
        """Run a QEMU monitor (QMP) command."""
        with contextlib.suppress(OSError):      # QEMU is gone: _read tells
            self.connection.sendall(json.dumps({"execute": command, "arguments": arguments}).encode() + b"\n")
        while True:
            reply = self._read()
            if "error" in reply:
                raise Failure("QEMU: %s: %s" % (command, reply["error"]["desc"]))
            if "return" in reply:
                return reply["return"]          # anything else is an event

    # -- look

    def _halted(self):
        # Panic (and hcf) stop with interrupts off, which nothing gets out of.
        # An idle kernel halts too, but with them on (RFLAGS bit 9).
        state = self.qmp("human-monitor-command", **{"command-line": "info registers"})
        rip = re.search(r"RIP=([0-9a-f]+)", state)
        flags = re.search(r"RFL=([0-9a-f]+)", state)
        return bool(rip and flags and "HLT=1" in state
                    and int(rip[1], 16) >> 31 == 0x1FFFFFFFF and not int(flags[1], 16) & 0x200)

    def check(self):
        """Raise KernelPanic if the kernel stopped."""
        self._alive()
        if self._halted():
            raise KernelPanic("the kernel stopped, see the screenshot")

    def screen(self):
        path = os.path.join(self.dir, "screen.ppm")
        self.qmp("screendump", filename=path)
        with open(path, "rb") as f:
            return Screen(f.read())

    def screenshot(self, name):
        """Save the display as headless/<machine>-<name>.png."""
        path = os.path.join(OUT, "%s-%s.png" % (self.name, name))
        self.screen().save(path)
        log("%5.1f s  saved %s" % (time.monotonic() - self.started, os.path.relpath(path, ROOT)))
        return path

    # -- wait

    def uptime(self):
        """Seconds by the kernel's own clock. On a busy host it is slower than
        ours: QEMU then loses timer interrupts."""
        if self.ticks is None:
            names = subprocess.run(["nm", "-C", KERNEL], capture_output=True, text=True).stdout
            found = re.search(r"^([0-9a-f]+) \w Scheduler::ticks$", names, re.M)
            if not found:
                raise Failure("no Scheduler::ticks in " + KERNEL)
            self.ticks = found[1]
        reply = self.qmp("human-monitor-command", **{"command-line": "x /1gd 0x" + self.ticks})
        found = re.search(r":\s*(\d+)\s*$", reply)
        if not found:
            raise Failure("cannot read the kernel's clock: %r" % reply)
        return int(found[1]) / 1000

    def wait_guest(self, what, condition, timeout=30):
        """wait(), with a timeout by the kernel's clock: for what a program does
        after a time of its own. Ten times that by ours, in case it stops."""
        end = self.uptime() + timeout

        def ready():
            late = self.uptime() > end      # first: the condition gets a last look
            if condition():
                return True
            if late:
                raise Timeout("no %s after %g s of the kernel's clock" % (what, timeout))
            return False

        self.wait(what, ready, timeout * 10)

    def sleep_guest(self, seconds):
        end = self.uptime() + seconds
        self.wait("%g s of the kernel's clock" % seconds, lambda: self.uptime() >= end, seconds * 10)

    def wait(self, what, condition, timeout=30):
        """Until condition() is true. `what` is for the messages."""
        deadline = time.monotonic() + timeout
        while True:
            self.check()
            if condition():
                log("%5.1f s  %s" % (time.monotonic() - self.started, what))
                return
            if time.monotonic() > deadline:
                raise Timeout("no %s after %g s" % (what, timeout))
            time.sleep(0.1)

    def wait_color(self, what, color, box=None, share=0.5, timeout=30):
        """Until `share` of `box` (x, y, width, height) is exactly `color`."""
        self.wait(what, lambda: self.screen().share(color, box) >= share, timeout)

    def wait_desktop(self, timeout=90):
        self.wait_color("desktop", DESKTOP, share=0.9, timeout=timeout)

    # -- type

    def keys(self, *names):
        """Press keys together, by QEMU's names: keys("ctrl", "shift", "t")."""
        for down, order in ((True, names), (False, names[::-1])):
            for name in order:
                self.qmp("input-send-event", events=[{"type": "key", "data": {
                    "down": down, "key": {"type": "qcode", "data": name}}}])
            time.sleep(0.02)    # the kernel's and the windows' queues are short

    def type(self, text):
        for c in text:
            if c not in KEYS:
                raise ValueError("no key for %r" % c)
            self.keys(*KEYS[c])

    # -- mouse

    def _mouse(self, *events):
        self.qmp("input-send-event", events=list(events))
        time.sleep(0.02)

    def click(self, x, y):
        """Click the left button at (x, y) of the screen."""
        def move(dx, dy):       # one packet of the mouse holds little
            while dx or dy:
                step = [max(-100, min(100, d)) for d in (dx, dy)]
                self._mouse(*({"type": "rel", "data": {"axis": a, "value": v}} for a, v in zip("xy", step)))
                dx, dy = dx - step[0], dy - step[1]
        move(-1300, -900)       # it only knows distances: from the corner
        move(x, y)
        for down in (True, False):
            self._mouse({"type": "btn", "data": {"button": "left", "down": down}})

    def wheel(self, steps):
        """Turn the wheel where the mouse is, + = down."""
        for _ in range(abs(steps)):
            for down in (True, False):
                self._mouse({"type": "btn", "data": {"button": "wheel-down" if steps > 0 else "wheel-up", "down": down}})

    # -- programs

    def _terminal(self):
        """The terminal in front, with the focus: "" if there is none, "busy"
        while a program runs in it (no prompt), "new" if nothing was typed in
        it yet, else "ready"."""
        x, y, w, h = TERM
        screen = self.screen()
        if (screen.share(FOCUSED, (x - 5, y, 5, h)) < 0.9
                or screen.share((0, 0, 0), (x, y, w, h)) < 0.7):
            return ""
        if screen.share((255, 0, 0), (x, y + h - 30, 60, 30)) < 0.005:      # its red "UHC"
            return "busy"
        # Commands and what they print stay above the prompt.
        return "new" if screen.share((0, 0, 0), (x, y + h - 70, 300, 40)) == 1 else "ready"

    def start(self, command):
        """Type `command` in a terminal: the one in front, else a new one.
        Returns the program, for finish(). It runs under test/guest/run.c."""
        self.check()
        if self._terminal() not in ("new", "ready"):
            self.keys("ctrl", "shift", "t")
            # Not just any prompt: the old terminal's may come back meanwhile,
            # and get the first keys before the new window takes the focus.
            self.wait("terminal", lambda: self._terminal() == "new")
        log("%5.1f s  typing: %s" % (time.monotonic() - self.started, command))
        self.programs += 1
        self.type("run %d %s\n" % (self.programs, command))
        return self.programs

    def finish(self, program, timeout=30):
        """Wait for a program of start() to end and return its exit code. Raises
        ProgramCrash if the kernel had to stop it, or could not start it.
        `reason` is then what the kernel said: "" if no memory leaked either."""
        ended = []

        def report():
            # Not there, or half written: not yet.
            found = subprocess.run(["mtype", "-i", os.path.join(self.dir, "data.img"), "::/run%d.txt" % program],
                                   capture_output=True, text=True, errors="replace", stdin=subprocess.DEVNULL)
            ended[:] = found.stdout.split("\n")
            return found.returncode == 0 and len(ended) == 3

        self.wait("end of program %d" % program, report, timeout)
        # The file comes a moment before the prompt.
        self.wait("prompt", lambda: self._terminal() != "busy")
        self.reason = ended[1]
        if ended[1] and not ended[1].startswith("reclaimed "):      # leaked memory is no crash
            raise ProgramCrash("program %d: %s" % (program, ended[1]))
        return int(ended[0])


def _interrupted(number, frame):
    raise SystemExit(128 + number)      # so that `with` and `finally` clean up


def main(test):
    """Build (unless --no-build is given), run test(), exit with its result."""
    signal.signal(signal.SIGTERM, _interrupted)
    if signal.getsignal(signal.SIGHUP) != signal.SIG_IGN:       # nohup
        signal.signal(signal.SIGHUP, _interrupted)
    began = time.monotonic()
    try:
        if "--no-build" not in sys.argv[1:]:
            build()
        elif not (os.path.exists(ISO) and os.path.exists(DISK)):
            raise BuildFailure("nothing is built yet: run this once without --no-build")
        test()
    except Failure as error:
        log("FAILED: %s: %s" % (type(error).__name__, error))
        sys.exit(error.code)
    log("passed in %.0f s" % (time.monotonic() - began))
