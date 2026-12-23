// Reading what the chat server sends. All of it is untrusted: nothing here
// allocates, and nothing is used before it was checked to be inside the data.
// No kernel calls either, so test/answer.py also runs this on the host.

#ifndef CCHAN_ANSWER_H
#define CCHAN_ANSWER_H

#ifdef __cplusplus
extern "C" {
#endif

#define HEAD_MAX     8192               // HTTP headers
#define PAGE_MAX     (64 * 1024)        // the body (the server says 41 KB at most)
#define CURSOR_MAX   128
#define TOKEN_LENGTH 51                 // cc_chat_ and 43 characters

typedef struct AnswerHead {
    int status;                 // 200, 401...
    unsigned long start;        // where the body starts
    int hasLength;
    unsigned long length;       // Content-Length
    unsigned long retryAfter;   // seconds, 0 = not said
} AnswerHead;

// 1 = read, 0 = not all there yet, -1 = not HTTP.
int answerHead(const char* data, unsigned long size, AnswerHead* head);

// Whether an error's body is "error <code>".
int answerError(const char* body, unsigned long size, const char* code);

// The answer to a message sent. 1 = ok, 0 = malformed.
int answerSent(const char* body, unsigned long size, unsigned long* id);

typedef struct ChatMessage {
    unsigned long id;
    int mine;                   // written by the user, not by C-chan
    long time;                  // unix seconds
    int cut;                    // the server left out the end
    const char* text;           // in the body: not NUL-terminated, any bytes
    unsigned long length;
} ChatMessage;

typedef struct ChatPage {
    char cursor[CURSOR_MAX + 1];    // for the next request
    int more;                       // there is more: ask again at once
    unsigned long left;             // messages not read yet
    const char* at;
    const char* end;
} ChatPage;

// Check a whole answer with messages. 1 = every message is good, 0 = malformed.
int pageOpen(ChatPage* page, const char* body, unsigned long size);

// The next message: 1 = got one, 0 = no more.
int pageNext(ChatPage* page, ChatMessage* message);

int tokenValid(const char* token, unsigned long size);

// Text as drawText can show it, NUL-terminated: valid UTF-8, no control
// characters but \n, a replacement for what the font does not have, and no
// color codes. `out` needs 4 * size + 1 bytes. Returns the length.
unsigned long cleanText(const char* text, unsigned long size, char* out);

#define LINK_START '\x01'                // cleanText lets neither of these through
#define LINK_END   '\x02'

// Markdown links in clean text, [text](http or https address), become
// LINK_START text LINK_END. Anything else that looks like one, or is in `code`,
// stays as it is. In place, never longer. Returns the new length.
unsigned long hideLinks(char* text, unsigned long size);

#ifdef __cplusplus
}
#endif

#endif
