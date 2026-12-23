# cchan

A window to chat with C-chan. Type `cchan` in a terminal.

## Token

The program reads your token from `/cchan/token.txt` on the data disk: one line,
`cc_chat_` and 43 more characters. Put it there from your computer, with the OS
stopped (it does not see changes made to the disk from outside while it runs):

```sh
# write the token in token.txt with an editor (git ignores that name), then:
mmd -i data.img ::/cchan
mcopy -o -i data.img token.txt ::/cchan/token.txt
rm token.txt
```

Without it, or if the server refuses it, the window says so. The token is only
ever sent to a server that proved to be blackoutburst.com, and is never shown.
It is not encrypted on the disk: do not share `data.img`.

## Use

Enter sends. Up, Down, Page Up, Page Down or the wheel scroll. A light bubble has
not been sent yet; it goes out by itself once the connection is back, and only
once. Messages not sent when the window is closed are lost, except when the
connection works: they then go out first.

The window opens on the last 100 messages and keeps the last 400 bubbles. A
server that does not know `GET .../messages?last=<n>` is too old: the window says
so, and does not load the whole history instead. If the main chat is deleted
while the window is open, the new one goes on below the old one. Characters the
font does not have become a few letters (`:)`, `->`) or a question mark in a
diamond. A link in C-chan's messages, `[text](https://...)`, shows only its text,
in another color; it cannot be opened.

## Files

- `main.uhc`: the window.
- `network.uhc`: the connection. It waits a lot, so it is a second program that
  the window starts (`ps` shows `cchan.elf` twice). They share one struct, `Link`.
- `answer.c`: checks what the server sends. `test/answer.py` tries to break it.

TLS comes from `ports/tls`: it needs RDRAND (`-cpu qemu64,+rdrand`, which the
GNUmakefile gives QEMU) and a right clock.
