// programs/cchan/answer.c against what a server should never send, for
// test/answer.py. Runs on the host, where the compiler's sanitizers see any
// access outside the data: every case is in a block of exactly its size.
//
//   answer <seconds of random answers>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <answer.h>

static int failures;

static char* copy(const char* data, unsigned long size) {
    char* p = malloc(size ? size : 1);
    memcpy(p, data, size);
    return p;
}

static void check(const char* what, long got, long expected) {
    if (got == expected) return;
    printf("%s: %ld instead of %ld\n", what, got, expected);
    failures++;
}

// Everything the program does with an answer. Returns the messages read, -1 if
// it is refused.
static long readAll(const char* data, unsigned long size) {
    AnswerHead head;
    ChatPage page;
    ChatMessage m;
    unsigned long id;
    long count = 0;
    if (answerHead(data, size, &head) != 1) return -1;
    if (!head.hasLength || head.length > size - head.start) return -1;
    char* body = copy(data + head.start, head.length);
    answerSent(body, head.length, &id);
    answerError(body, head.length, "BUSY");
    if (!pageOpen(&page, body, head.length)) count = -1;
    while (count >= 0 && pageNext(&page, &m)) {
        char* clean = malloc(4 * m.length + 1);
        unsigned long n = cleanText(m.text, m.length, clean);
        if (n > 4 * m.length || clean[n] || strlen(clean) != n) check("cleanText", n, -1);
        free(clean);
        count++;
    }
    free(body);
    return count;
}

static void head(const char* data, int expected) {
    AnswerHead h;
    char* p = copy(data, strlen(data));
    check(data, answerHead(p, strlen(data), &h), expected);
    free(p);
}

static void page(const char* body, int expected) {
    ChatPage g;
    char* p = copy(body, strlen(body));
    check(body, pageOpen(&g, p, strlen(body)), expected);
    free(p);
}

static void clean(const char* text, const char* expected) {
    char* p = copy(text, strlen(text));
    char* out = malloc(4 * strlen(text) + 1);
    cleanText(p, strlen(text), out);
    if (strcmp(out, expected)) {
        printf("cleanText(%s): %s instead of %s\n", text, out, expected);
        failures++;
    }
    free(p);
    free(out);
}

#define BAD "\xEF\xBF\xBD"
#define FRONT "ok\ncursor 3b-2\nmore 0\n"

static void cases(void) {
    head("HTTP/1.1 200 OK\r\nContent-Length: 5\r\n\r\nhello", 1);
    head("HTTP/1.1 200 OK\r\nContent-Length: 5\r\n", 0);
    head("", 0);
    head("SSH-2.0-OpenSSH\r\n\r\n", -1);
    head("HTTP/1.1 20\r\n\r\n", -1);
    head("HTTP/1.1 2000 OK\r\n\r\n", -1);
    head("HTTP/1.1 200 OK\r\nContent-Length: -1\r\n\r\n", -1);
    head("HTTP/1.1 200 OK\r\nContent-Length: 99999999999999999999999\r\n\r\n", -1);
    head("HTTP/1.1 200 OK\r\nContent-Length: 5\r\nContent-Length: 6\r\n\r\n", -1);
    head("HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n", -1);
    char big[HEAD_MAX + 1];
    memset(big, 'a', HEAD_MAX);
    big[HEAD_MAX] = 0;
    head(big, -1);

    page(FRONT "count 0\n", 1);
    page(FRONT "count 1\nmsg 1 you 1700000000 2 0\nhi\n", 1);
    page(FRONT "count 1\nmsg 1 you 1700000000 0 0\n\n", 1);
    page(FRONT "count 1\nmsg 1 you 1700000000 3 0\nhi\n", 0);          // wrong byte counts
    page(FRONT "count 1\nmsg 1 you 1700000000 1 0\nhi\n", 0);
    page(FRONT "count 1\nmsg 1 you 1700000000 999999999999999999 0\nhi\n", 0);
    page(FRONT "count 1\nmsg 1 you 1700000000 18446744073709551615 0\nhi\n", 0);
    page(FRONT "count 1\nmsg 1 you 1700000000 -1 0\nhi\n", 0);
    page(FRONT "count 1\nmsg 1 you 1700000000 2 0\nhi", 0);            // truncated
    page(FRONT "count 1\nmsg 1 you 17", 0);
    page(FRONT "count 1\n", 0);
    page(FRONT, 0);
    page("ok\ncursor ", 0);
    page("", 0);
    page(FRONT "count 999999999999999999\n", 0);                       // a huge count
    page(FRONT "count 2\nmsg 1 you 1700000000 2 0\nhi\n", 0);
    page(FRONT "count 0\nmsg 1 you 1700000000 2 0\nhi\n", 0);          // too small a one
    page(FRONT "count 1\nmsg 1 root 1700000000 2 0\nhi\n", 0);
    page("ok\ncursor a b\nmore 0\ncount 0\n", 0);
    page("ok\ncursor a\r\nX: y\nmore 0\ncount 0\n", 0);                // would add a header
    page("ok\ncursor \nmore 0\ncount 0\n", 0);
    page("ok\ncursor 1\nmore 2\ncount 0\n", 0);
    strcpy(big, "ok\ncursor ");
    memset(big + 10, 'c', CURSOR_MAX + 1);
    strcpy(big + 10 + CURSOR_MAX + 1, "\nmore 0\ncount 0\n");
    page(big, 0);

    unsigned long id = 0;
    check("sent", answerSent("ok\nduplicate 0\nid 12\n", 21, &id), 1);
    check("sent id", (long)id, 12);
    check("sent, cut", answerSent("ok\nduplicate 0\nid ", 18, &id), 0);
    check("BUSY", answerError("error BUSY\n", 11, "BUSY"), 1);
    check("not BUSY", answerError("error BUSYBODY\n", 15, "BUSY"), 0);

    clean("\xC3\xA9t\xC3\xA9 \xC5\x93uf \xE2\x82\xAC", "\xC3\xA9t\xC3\xA9 \xC5\x93uf \xE2\x82\xAC");
    clean("a\r\nb\tc\x01\x7F", "a\nb    c" BAD BAD);
    clean("\xFF\xC3", BAD BAD);                             // not UTF-8, cut
    clean("\xC0\xAF", BAD BAD);                             // too long a form
    clean("\xED\xA0\x80", BAD BAD BAD);                     // half a UTF-16 pair
    clean("\xF4\x90\x80\x80", BAD BAD BAD BAD);             // past the last character
    clean("\xE4\xBD\xA0", BAD);                             // not in the font
    clean("\xF0\x9F\x98\x8A \xE2\x9D\xA4\xEF\xB8\x8F", ":) <3");
    clean("c[255000000;x", "c\xE2\x80\x8B[255000000;x");    // a color code

    char token[TOKEN_LENGTH + 2] = "cc_chat_ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmno-_";
    check("token", tokenValid(token, TOKEN_LENGTH), 1);
    check("short token", tokenValid(token, TOKEN_LENGTH - 1), 0);
    token[20] = '\n';
    check("token with a line end", tokenValid(token, TOKEN_LENGTH), 0);
}

// Good answers with a few bytes changed, added or cut off.
static long random_(long seconds, long* accepted) {
    static const char* PIECES[] = {
        "ok\n", "cursor 1-2\n", "more 1\n", "count 2\n", "count 999999999999999999\n", "msg 5 you 1 5 0\n",
        "msg 6 companion 2 4000000000 1\n", "\n", "\xC3\xA9", "\xF0\x9F", "c[255", "99999999999999999", " ", "-", "\r\n\r\n"
    };
    long runs = 0;
    time_t end = time(0) + seconds;
    while (time(0) < end) {
        for (int i = 0; i < 1000; i++, runs++) {
            char body[2048];
            char data[4096];
            int n = sprintf(body, "ok\ncursor %d-%d\nmore %d\ncount 2\n", rand(), rand(), rand() % 2);
            for (int k = 0; k < 2; k++) {
                int length = rand() % 200;
                n += sprintf(body + n, "msg %d %s %d %d %d\n", rand(), rand() % 2 ? "you" : "companion", rand(), length, rand() % 2);
                for (int j = 0; j < length; j++) body[n++] = (char)(rand() % 3 ? 'a' + rand() % 26 : rand());
                body[n++] = '\n';
            }
            int size = sprintf(data, "HTTP/1.1 200 OK\r\nContent-Length: %d\r\n\r\n", n);
            memcpy(data + size, body, n);
            size += n;
            for (int k = rand() % 4; k > 0 && size > 0; k--) {
                int at = rand() % size;
                const char* piece = PIECES[rand() % (sizeof(PIECES) / sizeof(PIECES[0]))];
                int length = (int)strlen(piece);
                if (rand() % 3 == 0) data[at] = (char)rand();
                else if (rand() % 3 == 0) size = at;
                else if (at + length <= size) memcpy(data + at, piece, length);
            }
            char* exact = copy(data, size);
            if (readAll(exact, size) >= 0) (*accepted)++;
            free(exact);
        }
    }
    return runs;
}

int main(int argc, char** argv) {
    long accepted = 0;
    cases();
    srand(1);
    long runs = random_(argc > 1 ? atol(argv[1]) : 5, &accepted);
    printf("%ld random answers, %ld of them accepted\n", runs, accepted);
    if (accepted == 0 || accepted == runs) failures++;      // then it tested little
    printf("%d failures\n", failures);
    return failures != 0;
}
