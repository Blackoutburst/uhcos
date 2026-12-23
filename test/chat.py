#!/usr/bin/env python3
"""programs/cchan, against a chat server that runs here, with a made-up token.

Never talks to the real server. Needs the openssl command.
  chat.py [--no-build] [part...]    parts: see PARTS
"""
import concurrent.futures
import http.server
import os as host
import re
import secrets
import shutil
import ssl
import subprocess
import sys
import threading
import time

import tls
import uhcos

DIR = host.path.join(uhcos.OUT, "chat")
NAME = "blackoutburst.com"
API = "/personal-agent-preview/api/chat/"
TOKEN = "cc_chat_" + "TEST-ONLY_" + secrets.token_hex(17)[:33]
SOURCES = ["programs/cchan/" + name for name in ("main.uhc", "network.uhc", "answer.c")]
WINDOW = (380, 90, 480, 580)        # programs/cchan: x, y, width, height
PAGE, HERS, MINE = (255, 229, 208), (255, 248, 241), (247, 174, 142)
WAITING, FAILED, NOTICE = (251, 205, 182), (233, 183, 176), (255, 201, 163)
LINK = (168, 74, 42)


# ---- the server --------------------------------------------------------------------

class Chat:
    """What the server knows, and how it misbehaves."""

    def __init__(self):
        self.lock = threading.Lock()
        self.messages = []          # (who, bytes, cut); the id is the place in it, from 1
        self.conversation = 1       # its number, see replace()
        self.keys = {}              # Idempotency-Key -> (text, id)
        self.requests = []          # (time, method, after without the conversation, "last=..." or key)
        self.limited = 0            # requests over the limit, answered 429
        self.old = None             # a server without "last": "refuses" or "ignores" it
        self.held = ()              # reads (1 = the first) that wait for the gate
        self.refused = ()           # texts that are answered 409
        self.cut = ()               # reads (1 = the first) that lose half of their answer
        self.problems = []          # requests that break the API's rules
        self.sent = None            # one-time or lasting trouble: see Handler
        self.read = None
        self.lasting = False
        self.gate = threading.Event()       # for "slow"

    def say(self, text, who="companion", cut=0):
        with self.lock:
            self.messages.append((who, text.encode() if isinstance(text, str) else text, cut))

    def replace(self, *messages):
        """The main chat is deleted: a new one begins, its ids again at 1."""
        with self.lock:
            self.conversation += 1
            self.messages = [(who, text.encode(), 0) for who, text in messages]
            self.keys = {}

    def mine(self):
        with self.lock:
            return [text.decode() for who, text, _ in self.messages if who == "you"]

    def reads(self):
        with self.lock:
            return sum(1 for r in self.requests if r[1] == "GET")

    def posts(self):
        with self.lock:
            return [r[2] for r in self.requests if r[1] == "POST"]


LIMIT = 120         # requests per minute
PER_PAGE = 20       # messages, and bytes of text, in one answer
PAGE_BYTES = 32768


def page(messages, first, cursor, more=0):
    body = b"ok\ncursor %s\nmore %d\ncount %d\n" % (cursor.encode(), more, len(messages))
    for i, (who, text, cut) in enumerate(messages):
        body += b"msg %d %s %d %d %d\n%s\n" % (first + i, who.encode(), 1700000000 + i, len(text), cut, text)
    return body


class Handler(http.server.BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"
    timeout = 60

    def log_message(self, *args):
        pass

    def finish(self):
        super().finish()
        try:
            self.connection.unwrap()
        except (OSError, ValueError):
            pass

    def raw(self, data):
        self.close_connection = True
        self.wfile.write(data)

    def reply(self, status, body, *headers, length=None):
        self.raw(("HTTP/1.1 %d X\r\nContent-Type: text/plain\r\n%sContent-Length: %d\r\n\r\n" % (
            status, "".join(h + "\r\n" for h in headers), len(body) if length is None else length)).encode() + body)

    def begin(self, method, detail, trouble):
        """Checks every request; False if it was answered here."""
        chat = self.server.chat
        with chat.lock:
            chat.requests.append((time.monotonic(), method, detail))
            for wrong, what in ((self.headers["Host"] != NAME, "Host"), (self.headers["Origin"], "Origin"),
                                (self.headers["Connection"] != "close", "Connection"),
                                (self.headers["Authorization"] != "Bearer " + TOKEN, "token")):
                if wrong:
                    chat.problems.append("%s %s: %s" % (method, detail, what))
            recent = [r[0] for r in chat.requests if r[0] > time.monotonic() - 60]
            over = len(recent) > LIMIT
            chat.limited += over
            what = (429, b"error RATE_LIMITED\n", "Retry-After: %d" % (recent[0] + 61 - time.monotonic())) if over \
                else getattr(chat, trouble)
            if not chat.lasting and not over:
                setattr(chat, trouble, None)
        self.trouble = what
        if isinstance(what, tuple):
            self.reply(*what)
        elif isinstance(what, bytes):
            self.raw(what)
        return not isinstance(what, (tuple, bytes))

    def do_GET(self):
        chat = self.server.chat
        after = self.path.split("?")[-1].replace("after=", "")
        cursor = re.fullmatch(r"c%2B(\d{6})-(\d+)", after)
        if cursor:
            after = "c%2B" + cursor[2]
        last = re.fullmatch(r"last=([1-9][0-9]?|100)", after)
        if self.path.split("?")[0] != API + "messages" or not cursor and after not in ("last=100", "last=1"):
            chat.problems.append("GET " + self.path)
        if not self.begin("GET", after, "read"):
            return
        if self.trouble == "slow" or chat.reads() in chat.held:
            chat.gate.wait(20)
        if last and chat.old == "refuses":
            self.reply(400, b"error BAD_REQUEST\n")
            return
        with chat.lock:
            # A cursor of an old conversation reads the new one from its beginning.
            seen = int(cursor[2]) if cursor and int(cursor[1]) == chat.conversation else 0
            if last and not chat.old:
                seen = max(0, len(chat.messages) - int(last[1]))
            new = chat.messages[seen:seen + PER_PAGE]
            while len(new) > 1 and sum(len(text) for _, text, _ in new) > PAGE_BYTES:
                new.pop()
            # The + means something in an address.
            body = page(new, seen + 1, "c+%06d-%d" % (chat.conversation, seen + len(new)), int(seen + len(new) < len(chat.messages)))
            cut = sum(1 for r in chat.requests if r[1] == "GET") in chat.cut
        if cut:
            self.reply(200, body[:len(body) // 2], length=len(body))
            return
        self.reply(200, body)

    def do_POST(self):
        chat = self.server.chat
        text = self.rfile.read(int(self.headers["Content-Length"]))
        key = self.headers["Idempotency-Key"]
        if self.path != API + "send" or not re.fullmatch(r"[A-Za-z0-9._-]{1,64}", key or "") \
                or self.headers["Content-Type"] != "text/plain; charset=utf-8":
            chat.problems.append("POST %s %r" % (self.path, key))
        if not self.begin("POST", key, "sent"):
            return
        if text.decode() in chat.refused:
            self.reply(409, b"error CONFLICT\n")
            return
        with chat.lock:
            duplicate = key in chat.keys
            if not duplicate:
                chat.messages.append(("you", text, 0))
                chat.keys[key] = (text, len(chat.messages))
            elif chat.keys[key][0] != text:
                chat.problems.append("key used for another message")
            number = chat.keys[key][1]
        if self.trouble == "lose the answer":
            self.close_connection = True
            return
        self.reply(200, b"ok\nduplicate %d\nid %d\n" % (duplicate, number))


class Server(tls.Server):
    def __init__(self, certificate, chat, port=0):
        self.chat = chat
        self.context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
        path = host.path.join(DIR, certificate)
        self.context.load_cert_chain(path + ".crt", path + ".key")
        http.server.ThreadingHTTPServer.__init__(self, ("127.0.0.1", port), Handler)
        threading.Thread(target=self.serve_forever, args=(0.05,), daemon=True).start()

    def stop(self):
        self.shutdown()
        self.server_close()


# ---- the machine -------------------------------------------------------------------

def disk(name, token=TOKEN):
    """A disk with the chat that trusts this run's authority, and a token."""
    path = host.path.join(DIR, name + ".img")
    shutil.copyfile(host.path.join(DIR, "base.img"), path)
    if token is not None:
        source = host.path.join(DIR, name + ".txt")
        with open(source, "w") as f:
            f.write(token)
        subprocess.run(["mmd", "-i", path, "::/cchan"], check=True)
        subprocess.run(["mcopy", "-i", path, source, "::/cchan/token.txt"], check=True)
    return path


class Window:
    def __init__(self, os, program="chattest"):
        self.os = os
        self.program = program

    def open(self, port, address="10.0.2.2"):
        self.job = self.os.start("%s %d %s" % (self.program, port, address))
        self.began, self.began_guest = time.monotonic(), self.os.uptime()
        self.os.wait("chat window", lambda: self.color(PAGE) > 0.3)

    def color(self, color, box=WINDOW):
        return self.os.screen().share(color, box)

    def notice(self, what, timeout=30):
        x, y, w, h = WINDOW
        self.os.wait_guest(what, lambda: self.color(NOTICE, (x, y + h - 76, 10, 24)) > 0.9, timeout)
        time.sleep(0.1)

    def no_notice(self, what, timeout=60):
        x, y, w, h = WINDOW
        self.os.wait_guest(what, lambda: self.color(PAGE, (x, y + h - 76, 10, 24)) > 0.9, timeout)

    def history(self, bottom=0):
        """The rows of pixels of the history: no scroll bar, no input, and not
        the last `bottom` ones."""
        x, y, w, h = WINDOW
        screen = self.os.screen()
        return [screen.data[(r * screen.width + x) * 3:(r * screen.width + x + w - 8) * 3]
                for r in range(y, y + h - 46 - bottom)]

    def ends_with(self, color):
        """The last bubble has this color, and nowhere is more empty than between
        two bubbles."""
        x, y, w, h = WINDOW
        empty = [row == bytes(PAGE) * (w - 8) for row in self.history()]
        gap = max(len(run) for run in "".join(" x"[e] for e in empty).split(" "))
        return gap < 16 and self.color(color, (x, y + h - 46 - 30, w - 8, 14)) > 0.1

    def bubbles(self):
        """The bubbles shown whole or in part, from the top: h(ers), m(ine),
        w(aiting) or f(ailed)."""
        kinds = {bytes(HERS): "h", bytes(MINE): "m", bytes(WAITING): "w", bytes(FAILED): "f"}
        found = ""
        for row in self.history():
            # Left of the text of hers, right of the text of mine.
            found += kinds.get(row[18 * 3:19 * 3]) or kinds.get(row[-18 * 3:-17 * 3]) or " "
        return re.sub(r"(.)\1*", r"\1", found).replace(" ", "")

    def shows(self, what, end, timeout=20):
        """The last bubbles are these, and stay."""
        try:
            self.os.wait_guest(what, lambda: self.bubbles().endswith(end), timeout)
            self.os.sleep_guest(5)          # one more poll
        finally:
            uhcos.log("%s: %s, expected at the end: %s" % (what, self.bubbles(), end))
        expect(what, self.bubbles().endswith(end))

    def settled(self, bottom=0):
        """history(), once it does not change any more."""
        now = self.history(bottom)
        while True:
            self.os.sleep_guest(0.3)
            now, last = self.history(bottom), now
            if now == last:
                return now

    def everything(self):
        """The whole history, one screen after the other from the end."""
        self.os.click(WINDOW[0] + 60, WINDOW[1] + WINDOW[3] - 20)      # the mouse out of the picture
        for _ in range(20):
            self.os.keys("pgdn")
        self.os.sleep_guest(1)
        screens = [self.settled()]
        tries = 0
        while tries < 2:        # no change twice: the top, not a lost key
            self.os.keys("pgup")
            screen = self.settled()
            tries = tries + 1 if screen == screens[-1] else 0
            if not tries:
                screens.append(screen)
        return screens

    def close(self):
        """Click the close box; nothing may be left behind."""
        self.os.click(WINDOW[0] + WINDOW[2] - 15, WINDOW[1] - 20)
        code = self.os.finish(self.job)
        if code or self.os.reason:
            raise uhcos.Failure("closing: exit code %d, %r" % (code, self.os.reason))
        uhcos.log("closed: exit code 0, no leaked memory")


def expect(what, good):
    if not good:
        raise uhcos.Failure(what)
    uhcos.log("ok: " + what)


# ---- parts -------------------------------------------------------------------------

def talk():
    """Send, replies, accents, scrolling, closing and opening again."""
    chat = Chat()
    for i in range(35):         # more than one answer holds
        chat.say("Old message %d" % (i + 1), "you" if i % 3 == 0 else "companion")
    server = Server("good", chat)
    with uhcos.Machine("chat", disk("talk")) as os:
        os.wait_desktop()
        window = Window(os)
        window.open(server.server_port)
        window.no_notice("history")
        os.wait("all of the history", lambda: chat.requests[-1][2] == "c%2B35")
        os.screenshot("history")

        os.type("Hello C-chan! Does this look right on UnholyC OS?\n")
        os.wait("message at the server", lambda: len(chat.keys) == 1)
        chat.say("Yes!\n\nIt really does :)\n\nI even get a window of my own.")
        reads = chat.reads()
        os.wait_guest("two more reads", lambda: chat.reads() >= reads + 2)
        os.screenshot("reply")
        expect("sent once", chat.mine()[-1] == "Hello C-chan! Does this look right on UnholyC OS?" and len(chat.posts()) == 1)

        chat.say("D\u00e9j\u00e0 vu\u202f: \u00ab\u00a0l'\u0153uf co\u00fbte 3\u202f\u20ac\u00a0\u00bb, \u00e7a va? \u00c9t\u00e9, No\u00ebl, o\u00f9\u2026\n\n"
                 "e\u0301 as two characters, \u201cquotes\u201d \u2013 dashes, \u2192 arrows\n\n"
                 "\U0001F60A \u2764\uFE0F \U0001F44D and what the font has not: \u4f60\u597d \U0001F995")
        chat.say(b"Not UTF-8: \xff\xfe \xc3( \xed\xa0\x80 end, controls \x01\x1b[31m, color c[255000000;code")
        reads = chat.reads()
        os.wait_guest("two more reads", lambda: chat.reads() >= reads + 2)
        os.screenshot("utf8")

        chat.say("A long one. " + "Words that wrap at the edge of the bubble, " * 12
                 + "\nand-one-word-longer-than-a-line-" + "x" * 90, cut=1)
        reads = chat.reads()
        os.wait_guest("two more reads", lambda: chat.reads() >= reads + 2)
        os.screenshot("wrap")

        # Scrolled up, the view stays where it is when something arrives.
        for _ in range(3):
            os.keys("pgup")
        time.sleep(0.5)
        above = os.screen().data
        os.wheel(-2)
        os.wait("scrolling with the wheel", lambda: os.screen().data != above)
        chat.say("Did you see this?")
        reads = chat.reads()
        os.wait_guest("two more reads", lambda: chat.reads() >= reads + 2)
        os.screenshot("scrolled")
        os.keys("pgdn"), os.keys("pgdn"), os.keys("pgdn"), os.keys("pgdn")

        # A slow server: the window answers meanwhile.
        chat.lasting, chat.read = True, "slow"
        time.sleep(4.5)             # until a read hangs
        before = os.screen().data
        os.type("typing while the server hangs")
        os.wait("typing while a read hangs", lambda: os.screen().data != before, timeout=2)
        chat.lasting, chat.read = False, None
        chat.gate.set()
        os.type("\n")
        os.wait("message at the server", lambda: len(chat.keys) == 2)
        expect("sent whole", chat.mine()[-1] == "typing while the server hangs")

        times = [t for t, method, _ in chat.requests if method == "GET"]
        idle = [b - a for a, b in zip(times[3:], times[4:])]
        expect("reads at least 3 s apart (%.1f)" % min(idle), min(idle) > 3)

        window.close()
        window.open(server.server_port)
        window.no_notice("history again")
        os.wait("all of the history", lambda: chat.requests[-1][2] == "c%%2B%d" % len(chat.messages))
        time.sleep(0.5)
        os.screenshot("reopened")
        # Written, then closed at once: it still goes out.
        os.type("Last words\n")
        window.close()
        expect("a message sent just before closing", chat.mine()[-1] == "Last words" and chat.mine().count("Last words") == 1)
        expect("three keys, all different", len(set(chat.keys)) == 3)
    expect("no broken rules %r" % chat.problems, not chat.problems)


def links():
    """Links show only their text; what is no link, and our own, all of it."""
    url = "https://board.example/?project=0123456789abcdef&ticket=fedcba9876543210&view=board"
    chat = Chat()
    chat.say("[#133](%s) and [#134](%s) are done." % (url, url))
    server = Server("good", chat)
    with uhcos.Machine("chat-links", disk("links")) as os:
        os.wait_desktop()
        window = Window(os)

        def heights():
            """Of the bubbles shown, from the top, in pixels."""
            rows = "".join("b" if row[18 * 3:19 * 3] == bytes(HERS) or row[-18 * 3:-17 * 3] == bytes(MINE) else " "
                           for row in window.settled())
            return [len(run) for run in rows.split()]

        def said(text, who="companion"):
            chat.say(text, who)
            reads = chat.reads()
            os.wait_guest("two more reads", lambda: chat.reads() >= reads + 2)

        window.open(server.server_port)
        os.wait_guest("the message", lambda: window.color(HERS) > 0.01)
        one = heights()
        expect("the color of links", window.color(LINK) > 0)
        said("One line.")
        expect("two links fit in one line %r" % heights(), heights() == one * 2)
        window.close()

        chat.replace(("you", "Mine: [#133](%s)" % url))
        window.open(server.server_port)
        os.wait_guest("the message", lambda: window.color(MINE) > 0.01)
        expect("our own is shown as typed", heights()[0] > one[0] and window.color(LINK) == 0)
        said("Not links: a[i](x), [text](ftp://x), [open](https://x and `[code](https://x)`")
        expect("no link in it", window.color(LINK) == 0)
        said("A link that wraps: [Show markdown links as text instead of the raw address, in the chat](%s), then text." % url)
        said("[#1 [urgent] nested](%s), [long](https://x/%s), [wiki](https://x/A_(b))" % (url, "y" * 3000))
        os.screenshot("shown")

        # As many pieces, and as many lines, as an answer may hold.
        said("[a](http://b)" * 2500)
        said("[a](http://b)\n" * 2300)
        said("[" * 15000 + "[a](http://b" * 1400)
        said("The end, [really](%s)." % url)
        os.wait_guest("the end", lambda: window.ends_with(HERS))
        os.screenshot("many")
        window.close()
    expect("no broken rules %r" % chat.problems, not chat.problems)


def full(name, count):
    """A long history: only its end is loaded, in as many requests for any
    length. That is more bubbles than the window keeps (MAX_BUBBLES, 400)."""
    chat = Chat()
    for i in range(1, count):
        chat.say("Old message %d\n\nIt has\n\nfive\n\nbubbles\n\nin all" % i)
    chat.say("The newest of %d" % count, "you")     # the only one of this color
    server = Server("good", chat)
    with uhcos.Machine("chat-" + name, disk(name)) as os:
        os.wait_desktop()
        window = Window(os)
        window.open(server.server_port)
        os.wait_guest("the newest at the end, no blank area", lambda: window.ends_with(MINE), timeout=60)
        uhcos.log("%d messages: the newest is there %.1f s after Enter, %.1f s by the kernel's clock"
                  % (count, time.monotonic() - window.began, os.uptime() - window.began_guest))
        os.wait_guest("a poll", lambda: chat.requests[-1][2] == "c%%2B%d" % count)
        asked = [r[2] for r in chat.requests]
        expect("5 requests for the newest 100 of %d, then polls" % count, asked[:6] ==
               ["last=100"] + ["c%%2B%d" % (count - 100 + i) for i in (20, 40, 60, 80, 100)])
        os.screenshot("opened")

        # Nothing is typed: it has to appear by itself.
        chat.say("A reply at the limit.\n\nIn three bubbles.\n\nAll of them new.")
        os.wait_guest("the reply at the end", lambda: window.ends_with(HERS), timeout=15)
        os.screenshot("reply")

        os.type("Sent at the limit\n")
        os.wait("message at the server", lambda: chat.mine()[-1] == "Sent at the limit")
        reads = chat.reads()
        os.wait_guest("two more reads", lambda: chat.reads() >= reads + 2)
        expect("the message sent is at the end", window.ends_with(MINE))

        # Scrolled up, the oldest go away above: what is shown stays.
        for _ in range(3):
            os.keys("pgup")
        shown = window.settled(40)          # below: "New messages below"
        chat.say("Arrived while scrolled up")
        reads = chat.reads()
        os.wait_guest("two more reads", lambda: chat.reads() >= reads + 2)
        expect("the view stayed", window.settled(40) == shown)
        os.screenshot("scrolled")
        for _ in range(4):
            os.keys("pgdn")
        os.wait_guest("the newest at the end again", lambda: window.ends_with(HERS), timeout=5)
        window.close()
    expect("no broken rules %r" % chat.problems, not chat.problems)


def many():
    full("many", 500)


def flood():
    full("flood", 10000)


def lost():
    """Connections lost while the history loads and after: no message is missing
    or there twice. A window opened later, without trouble, shows the same."""
    chat = Chat()
    for i in range(1, 51):
        chat.say("Message %d" % i, "you" if i % 7 == 0 else "companion")
    chat.cut = (1, 3)
    server = Server("good", chat)
    port = server.server_port
    with uhcos.Machine("chat-lost", disk("lost")) as os:
        os.wait_desktop()
        window = Window(os)
        window.open(port)
        os.wait_guest("the first answer", lambda: chat.reads() >= 3)
        for i in range(51, 56):
            chat.say("Message %d, while it loads" % i)
        os.wait_guest("all of the history", lambda: chat.requests[-1][2] == "c%2B55", timeout=60)
        expect("continued where it was", [r[2] for r in chat.requests][:6] ==
               ["last=100", "last=100", "c%2B20", "c%2B20", "c%2B40", "c%2B55"])

        server.stop()
        window.notice("notice: no connection")
        for i in range(56, 81):         # more than one answer holds
            chat.say("Message %d, while offline" % i)
        os.type("mine, while offline\n")
        server = Server("good", chat, port)
        window.no_notice("connected again")
        os.wait_guest("the message at the server", lambda: chat.mine()[-1] == "mine, while offline")
        chat.say("Message 82, after it")
        os.wait_guest("all of it", lambda: chat.requests[-1][2] == "c%2B82")
        expect("asked for the last messages only at the start", [r[2] for r in chat.requests].count("last=100") == 2)
        after = window.everything()
        os.screenshot("after")
        window.close()

        window.open(port)
        os.wait_guest("all of the history", lambda: chat.requests[-1][2] == "c%2B82")
        fresh = window.everything()
        os.screenshot("fresh")
        expect("in order, the same %d screens as without trouble" % len(fresh), after == fresh)
        window.close()
    expect("no broken rules %r" % chat.problems, not chat.problems)


def new_conversation(name, count):
    """The main chat is deleted while the window is open on `count` messages."""
    chat = Chat()
    for i in range(1, count + 1):
        chat.say("Old conversation %d" % i, "you" if i == 1 else "companion")
    server = Server("good", chat)
    with uhcos.Machine("chat-" + name, disk(name)) as os:
        os.wait_desktop()
        window = Window(os)
        window.open(server.server_port)
        os.wait_guest("a poll", lambda: chat.requests and chat.requests[-1][2] == "c%%2B%d" % count)
        chat.replace(("you", "New conversation 1"), ("companion", "New conversation 2"))
        window.shows("the new conversation below the old one", "hhhmh")
        os.screenshot("new")
        os.type("Number 3\n")
        os.wait("message at the server", lambda: len(chat.keys) == 1)
        chat.say("Number 4")
        window.shows("it goes on", "hhhmhmh")

        # Again, and a message is sent before the window can know. Its id, 1, is
        # also the one of a message shown.
        os.type("First in the third")
        reads = chat.reads()
        os.wait_guest("a read", lambda: chat.reads() > reads)
        os.sleep_guest(0.5)
        chat.replace()
        asked = len(chat.requests)
        os.type("\n")
        os.wait("message at the server", lambda: len(chat.keys) == 1)
        expect("sent before the next read", chat.requests[asked][1] == "POST")
        window.shows("sent into a conversation not read yet", "hhhmhmhm")
        chat.say("Reply to it")
        window.shows("its reply", "hhhmhmhmh")

        # And with an empty one, whose first message comes from elsewhere.
        chat.replace()
        reads = chat.reads()
        os.wait_guest("two more reads", lambda: chat.reads() >= reads + 2)
        chat.say("From the phone", "you")
        chat.say("And another", "you")
        window.shows("after an empty one", "hhhmhmhmhmm")
        os.screenshot("last")
        window.close()
    expect("no broken rules %r" % chat.problems, not chat.problems)


def renewed():
    new_conversation("renewed", 200)        # its first ids are not shown any more


def reused():
    new_conversation("reused", 30)          # they are


def early():
    """Messages sent while older pages load, one of them refused."""
    chat = Chat()
    for i in range(1, 131):
        chat.say("Message %d" % i)
    chat.held = (2,)
    chat.refused = ("refused",)
    server = Server("good", chat)
    with uhcos.Machine("chat-early", disk("early")) as os:
        os.wait_desktop()
        window = Window(os)
        window.open(server.server_port)
        os.wait_guest("the second read", lambda: chat.reads() == 2)
        os.type("accepted\nrefused\naccepted too\n")
        os.wait("three waiting", lambda: window.bubbles().endswith("hwww"))
        chat.gate.set()
        window.shows("in order, below the older ones", "hhhmfm")
        asked = [r[2] if r[1] == "GET" else "POST" for r in chat.requests]
        expect("two were sent while it loaded", asked[:asked.index("c%2B110")].count("POST") >= 2)
        chat.say("Message 133")
        window.shows("a new one below all of them", "hhhmfmh")
        os.screenshot("order")
        window.close()
    expect("no broken rules %r" % chat.problems, not chat.problems)


def burst():
    """The connection is lost after the first page, and 300 messages arrive
    before it is back: all of them are read, with no notice of an old server."""
    chat = Chat()
    for i in range(1, 141):
        chat.say("Message %d" % i)
    chat.cut = (2,)
    server = Server("good", chat)
    with uhcos.Machine("chat-burst", disk("burst")) as os:
        os.wait_desktop()
        window = Window(os)
        window.open(server.server_port)
        os.wait_guest("the lost read", lambda: chat.reads() == 2)
        for i in range(141, 440):
            chat.say("Message %d, meanwhile" % i)
        chat.say("The newest", "you")
        window.notice("notice: no connection")
        window.no_notice("connected again")
        window.shows("the newest at the end", "hhhm")
        os.screenshot("newest")
        asked = [r[2] for r in chat.requests]
        expect("one look at whether the server knows \"last\"", asked.count("last=1") == 1)
        asked.remove("last=1")
        expect("every page once, none left out", asked[:22] ==
               ["last=100", "c%2B60"] + ["c%%2B%d" % i for i in range(60, 441, 20)])
        window.close()
    expect("no broken rules %r" % chat.problems, not chat.problems)


def again():
    """Opened and closed five times: far from the limit of requests."""
    chat = Chat()
    for i in range(1, 10000):
        chat.say("Old message %d" % i)
    chat.say("The newest", "you")
    server = Server("good", chat)
    with uhcos.Machine("chat-again", disk("again")) as os:
        os.wait_desktop()
        window = Window(os)
        began = os.uptime()
        for i in range(5):
            window.open(server.server_port)
            os.wait_guest("the newest at the end", lambda: window.ends_with(MINE), timeout=60)
            window.close()
        uhcos.log("opened and closed 5 times in %.0f s of the kernel's clock, %.0f s of ours: %d requests"
                  % (os.uptime() - began, chat.requests[-1][0] - chat.requests[0][0], len(chat.requests)))
    # All of them, so in any one minute too.
    expect("less than half of the limit, no 429", len(chat.requests) < LIMIT / 2 and not chat.limited)
    expect("no broken rules %r" % chat.problems, not chat.problems)


def old():
    """A server that does not know "last" yet: a notice, not the whole history."""
    for how, most in (("refuses", 1), ("ignores", 8)):
        chat = Chat()
        for i in range(1, 10001):
            chat.say("Old message %d" % i)
        chat.old = how
        server = Server("good", chat)
        with uhcos.Machine("chat-old-" + how, disk("old-" + how)) as os:
            os.wait_desktop()
            window = Window(os)
            window.open(server.server_port)
            os.wait_guest("the last read", lambda: chat.reads() == most)
            window.notice("notice: too old")
            os.type("for later\n")
            os.sleep_guest(10)
            os.screenshot("notice")
            expect("%s it: %d reads, no more" % (how, most), chat.reads() == most)
            expect("the message waits", not chat.posts() and window.color(WAITING) > 0.005)
            if how == "refuses":
                # It is updated while the window is open.
                chat.old = None
                window.no_notice("it works after an update")
                os.wait_guest("the message at the server", lambda: chat.mine() == ["for later"])
                os.wait_guest("all of it", lambda: chat.requests[-1][2] == "c%2B10001")
                os.wait_guest("it is at the end", lambda: window.ends_with(MINE), timeout=10)
                os.screenshot("updated")
            window.close()
        expect("no broken rules %r" % chat.problems, not chat.problems)


def trouble():
    """Lost answers, a server that goes away, and answers that are wrong."""
    chat = Chat()
    chat.say("Hi!")
    server = Server("good", chat)
    port = server.server_port
    with uhcos.Machine("chat-trouble", disk("trouble")) as os:
        os.wait_desktop()
        window = Window(os)
        window.open(port)
        window.no_notice("connected")

        chat.sent = "lose the answer"
        os.type("only once please\n")
        os.wait("a second try", lambda: len(chat.posts()) == 2)
        posts = chat.posts()
        expect("the same key again", posts[0] == posts[1])
        window.no_notice("connected again")
        os.wait("no message waiting", lambda: window.color(WAITING) < 0.001)
        expect("counted once", chat.mine() == ["only once please"])

        # The server is gone, a message is written, the server is back.
        server.stop()
        window.notice("notice: no connection")
        os.type("written while offline\n")
        os.wait("waiting bubble", lambda: window.color(WAITING) > 0.005)
        os.screenshot("offline")
        server = Server("good", chat, port)
        window.no_notice("connected again")
        os.wait("no message waiting", lambda: window.color(WAITING) < 0.001)
        expect("arrived once", chat.mine() == ["only once please", "written while offline"])

        for name, sent in (("busy", (409, b"error BUSY\n")), ("slow down", (429, b"error RATE\n", "Retry-After: 6")),
                           ("restarting", (503, b'{"error":"later"}'))):
            count = len(chat.mine())
            chat.sent = sent
            began = time.monotonic()
            os.type(name + "\n")
            os.wait("%s: sent in the end" % name, lambda: len(chat.mine()) > count)
            if name == "slow down":
                expect("waited as asked", time.monotonic() - began > 6)
        chat.sent = (409, b"error CONFLICT\n")
        os.type("refused for good\n")
        os.wait("bubble: not sent", lambda: window.color(FAILED) > 0.005)
        expect("not sent, and not tried again", "refused for good" not in chat.mine())
        os.screenshot("notsent")

        # The network side dies: the window starts another one.
        expect("network side killed", os.finish(os.start("killnet")) == 0)
        window.notice("notice: stopped")
        window.no_notice("another one runs")
        chat.say("Still here :)")
        reads = chat.reads()
        os.wait_guest("two more reads", lambda: chat.reads() >= reads + 2)
        os.screenshot("restarted")
        window.close()
    expect("no broken rules %r" % chat.problems, not chat.problems)


def wrong_answers(name, answers):
    """Wrong answers to a read. Nothing of them is shown, and it goes on after."""
    chat = Chat()
    chat.say("Hi!")
    server = Server("good", chat)
    with uhcos.Machine("chat-" + name, disk(name)) as os:
        os.wait_desktop()
        window = Window(os)
        window.open(server.server_port)
        window.no_notice("connected")
        for what, answer in answers:
            reads = chat.reads()
            chat.read = answer
            os.wait(what + ": read", lambda: chat.reads() > reads)
            window.notice(what + ": notice", timeout=10)
            window.no_notice(what + ": fine again")
        chat.say("Still here :)")
        reads = chat.reads()
        os.wait_guest("two more reads", lambda: chat.reads() >= reads + 2)
        os.screenshot("after")
        expect("nothing of it is shown", window.color(HERS) < 0.05)     # two small bubbles

        # As much as an answer may hold, in one word and in empty lines.
        chat.say("y" * 20000 + "\n\nz" * 7000)
        reads = chat.reads()
        os.wait_guest("two more reads", lambda: chat.reads() >= reads + 2)
        os.type("ok\n")
        os.wait("a message after the big one", lambda: chat.mine() == ["ok"])
        os.screenshot("big")
        window.close()
    expect("no broken rules %r" % chat.problems, not chat.problems)


GOOD = page([("companion", b"EVIL " * 100, 0)], 90, "x")


OK = b"HTTP/1.1 200 OK\r\nContent-Length: "


def bytes_():
    wrong_answers("bytes", (
        ("wrong byte count", (200, GOOD.replace(b" 500 0\n", b" 501 0\n"))),
        ("byte count past the end", (200, GOOD.replace(b" 500 0\n", b" 4000000000 0\n"))),
        ("byte count of 2^64 - 1", (200, GOOD.replace(b" 500 0\n", b" 18446744073709551615 0\n")))))


def lines():
    wrong_answers("lines", (
        ("huge count", (200, GOOD.replace(b"count 1", b"count 999999999999999999"))),
        ("cursor with a header in it", (200, GOOD.replace(b"cursor x", b"cursor x\r\nEvil: 1"))),
        ("not HTTP", b"\x00\xff" * 3000 + b"\r\n\r\n")))


def length():
    wrong_answers("length", (
        ("no Content-Length", b"HTTP/1.1 200 OK\r\n\r\n" + GOOD),
        ("huge Content-Length", OK + b"4000000000\r\n\r\n" + GOOD),
        ("cut off", OK + b"%d\r\n\r\n" % (len(GOOD) + 10) + GOOD)))


def head():
    wrong_answers("head", (
        ("chunked", b"HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n5\r\nhello\r\n0\r\n\r\n"),
        ("endless headers", b"HTTP/1.1 200 OK\r\n" + b"X: y\r\n" * 5000),
        ("too long", OK + b"70000\r\n\r\n" + b"A" * 70000),
        ("JSON 403", (403, b'{"error":"no"}'))))


def refused():
    """A token and certificates that are refused."""
    chat = Chat()
    chat.say("Hi!")
    good = Server("good", chat)
    others = {name: Server(name, Chat()) for name in ("selfsigned", "wrongname", "expired")}
    with uhcos.Machine("chat-refused", disk("refused")) as os:
        os.wait_desktop()
        window = Window(os)
        chat.lasting, chat.read = True, (401, b"error TOKEN\n")
        window.open(good.server_port)
        os.wait("a read", lambda: chat.reads() > 0)
        window.notice("notice: token refused")
        os.screenshot("401")
        chat.lasting, chat.read = False, None
        window.no_notice("the token works later")
        window.close()

        for name, server in others.items():
            window.open(server.server_port)
            os.sleep_guest(2)
            window.notice("notice: " + name)
            os.type("secret\n")
            os.sleep_guest(3)
            os.screenshot(name)
            expect("%s: nothing was sent to it" % name, not server.chat.requests)
            window.close()

        # The real program does not know the authority of this test.
        window = Window(os, "cchan")
        window.open(good.server_port)
        before = len(chat.requests)
        os.sleep_guest(3)
        window.notice("notice: unknown authority")
        os.screenshot("authority")
        expect("the real program refuses this server", len(chat.requests) == before)
        window.close()


def token():
    """No token, a broken one, and a computer without random numbers."""
    server = Server("good", Chat())

    def one(name, text, **options):
        with uhcos.Machine("chat-" + name, disk(name, text), **options) as os:
            os.wait_desktop()
            window = Window(os)
            window.open(server.server_port)
            time.sleep(2)
            window.notice("notice: " + name)
            os.screenshot("notice")
            expect("%s: nothing was sent" % name, not server.chat.requests)
            window.close()

    one("notoken", None)
    one("badtoken", "cc_chat_too-short\n")
    one("longtoken", TOKEN + "x" * 5000)
    one("norandom", TOKEN + "\r\n", rdrand=False)


PARTS = {f.__name__.strip("_"): f for f in (refused, talk, links, many, flood, lost, renewed, reused, early, burst, again, old, trouble, token, bytes_, lines, length, head)}


def certificates():
    tls.DIR, tls.NAME = DIR, NAME
    tls.certificates()


def test():
    names = [a for a in sys.argv[1:] if not a.startswith("--")] or list(PARTS)
    if not shutil.which("openssl"):
        raise uhcos.BuildFailure("missing: openssl")
    certificates()
    base = host.path.join(DIR, "base.img")
    shutil.copyfile(uhcos.DISK, base)
    uhcos.add_program(base, "killnet", ["test/guest/killnet.c"])
    uhcos.add_program(base, "chattest", SOURCES + tls.flags("cchan"))
    with concurrent.futures.ThreadPoolExecutor(max(1, min(len(names), (host.cpu_count() or 2) // 2))) as pool:
        for done in [pool.submit(PARTS[name]) for name in names]:
            done.result()


if __name__ == "__main__":
    uhcos.main(test)
