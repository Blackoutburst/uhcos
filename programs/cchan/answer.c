#include <string.h>
#include "answer.h"

#define LINE_MAX 256

// ---- little helpers -----------------------------------------------------------

static unsigned long textLength(const char* s) {
    unsigned long n = 0;
    while (s[n]) n++;
    return n;
}

// Take `word` off the front of *at.
static int skip(const char** at, const char* end, const char* word) {
    unsigned long n = textLength(word);
    if ((unsigned long)(end - *at) < n || memcmp(*at, word, n) != 0) return 0;
    *at += n;
    return 1;
}

// Digits only, and few enough that they cannot overflow.
static int number(const char** at, const char* end, unsigned long* out) {
    unsigned long v = 0;
    int digits = 0;
    while (*at < end && **at >= '0' && **at <= '9') {
        if (++digits > 18) return 0;
        v = v * 10 + (unsigned long)(**at - '0');
        (*at)++;
    }
    *out = v;
    return digits > 0;
}

// The end of the line at `at` (its \n), 0 if it has none or is too long.
static const char* lineEnd(const char* at, const char* end) {
    for (int i = 0; i < LINE_MAX && at < end; i++, at++) if (*at == '\n') return at;
    return 0;
}

// ---- HTTP ------------------------------------------------------------------------

static char lower(char c) {
    return c >= 'A' && c <= 'Z' ? (char)(c + 32) : c;
}

// A header's value if it is called `name` (in lower case), else 0.
static const char* header(const char* line, const char* end, const char* name) {
    for (; *name; name++, line++) if (line == end || lower(*line) != *name) return 0;
    if (line == end || *line != ':') return 0;
    line++;
    while (line < end && (*line == ' ' || *line == '\t')) line++;
    return line;
}

int answerHead(const char* data, unsigned long size, AnswerHead* head) {
    unsigned long length = 0;
    unsigned long limit = size < HEAD_MAX ? size : HEAD_MAX;
    while (length + 4 <= limit && memcmp(data + length, "\r\n\r\n", 4) != 0) length++;
    if (length + 4 > limit) return size < HEAD_MAX ? 0 : -1;

    const char* end = data + length;
    const char* at = data;
    unsigned long v = 0;
    memset(head, 0, sizeof(AnswerHead));
    head->start = length + 4;

    if (!skip(&at, end, "HTTP/1.1 ") && !skip(&at, end, "HTTP/1.0 ")) return -1;
    const char* digits = at;
    if (!number(&at, end, &v) || at - digits != 3 || v < 100) return -1;
    if (at < end && *at != ' ' && *at != '\r') return -1;
    head->status = (int)v;

    while (at < end) {
        while (at < end && *at != '\n') at++;
        if (at < end) at++;
        const char* stop = at;
        while (stop < end && *stop != '\r' && *stop != '\n') stop++;

        const char* value = header(at, stop, "content-length");
        if (value) {
            if (!number(&value, stop, &v) || value != stop) return -1;
            if (head->hasLength && head->length != v) return -1;
            head->hasLength = 1;
            head->length = v;
        }
        value = header(at, stop, "retry-after");
        if (value && number(&value, stop, &v) && value == stop) head->retryAfter = v;
        // Its length would not be Content-Length.
        if (header(at, stop, "transfer-encoding") && head->status == 200) return -1;
        at = stop;
    }
    return 1;
}

int answerError(const char* body, unsigned long size, const char* code) {
    const char* at = body;
    const char* end = body + size;
    if (!skip(&at, end, "error ") || !skip(&at, end, code)) return 0;
    return at == end || *at == '\n' || *at == '\r' || *at == ' ';
}

// ---- the chat API ------------------------------------------------------------------

int answerSent(const char* body, unsigned long size, unsigned long* id) {
    const char* at = body;
    const char* end = body + size;
    if (!skip(&at, end, "ok\n")) return 0;
    if (!skip(&at, end, "duplicate 0\n") && !skip(&at, end, "duplicate 1\n")) return 0;
    if (!skip(&at, end, "id ") || !number(&at, end, id)) return 0;
    return at == end || *at == '\n';
}

// msg <id> <you|companion> <unix seconds> <bytes> <cut>\n<text>\n
static int readMessage(ChatPage* page, ChatMessage* m) {
    const char* at = page->at;
    const char* stop = lineEnd(at, page->end);
    unsigned long time = 0;
    unsigned long cut = 0;
    if (!stop) return 0;
    if (!skip(&at, stop, "msg ") || !number(&at, stop, &m->id)) return 0;
    if (skip(&at, stop, " you ")) m->mine = 1;
    else if (skip(&at, stop, " companion ")) m->mine = 0;
    else return 0;
    if (!number(&at, stop, &time) || !skip(&at, stop, " ")) return 0;
    if (!number(&at, stop, &m->length) || !skip(&at, stop, " ")) return 0;
    if (!number(&at, stop, &cut) || at != stop) return 0;

    m->time = (long)time;
    m->cut = cut != 0;
    m->text = stop + 1;
    // The text, and the \n after it.
    if (m->length >= (unsigned long)(page->end - m->text)) return 0;
    if (m->text[m->length] != '\n') return 0;
    page->at = m->text + m->length + 1;
    return 1;
}

int pageOpen(ChatPage* page, const char* body, unsigned long size) {
    const char* at = body;
    page->end = body + size;
    page->left = 0;
    if (!skip(&at, page->end, "ok\n") || !skip(&at, page->end, "cursor ")) return 0;

    const char* stop = lineEnd(at, page->end);
    if (!stop || stop == at || stop - at > CURSOR_MAX) return 0;
    unsigned long n = (unsigned long)(stop - at);
    for (unsigned long i = 0; i < n; i++) if (at[i] <= ' ' || at[i] > '~') return 0;
    memcpy(page->cursor, at, n);
    page->cursor[n] = 0;
    at = stop + 1;

    if (skip(&at, page->end, "more 1\n")) page->more = 1;
    else if (skip(&at, page->end, "more 0\n")) page->more = 0;
    else return 0;

    unsigned long count = 0;
    if (!skip(&at, page->end, "count ") || !number(&at, page->end, &count) || !skip(&at, page->end, "\n")) return 0;

    // A wrong count ends here too: there is no message where there should be.
    ChatMessage m;
    page->at = at;
    for (unsigned long i = 0; i < count; i++) if (!readMessage(page, &m)) return 0;
    if (page->at != page->end) return 0;
    page->at = at;
    page->left = count;
    return 1;
}

int pageNext(ChatPage* page, ChatMessage* message) {
    if (page->left == 0 || !readMessage(page, message)) return 0;
    page->left--;
    return 1;
}

int tokenValid(const char* token, unsigned long size) {
    if (size != TOKEN_LENGTH || memcmp(token, "cc_chat_", 8) != 0) return 0;
    for (unsigned long i = 8; i < size; i++) {
        char c = token[i];
        if (!(c >= 'A' && c <= 'Z') && !(c >= 'a' && c <= 'z') && !(c >= '0' && c <= '9') && c != '_' && c != '-') return 0;
    }
    return 1;
}

// ---- text ---------------------------------------------------------------------------

#define UNKNOWN 0xFFFD          // the question mark in a diamond

// What Open Sans (kernel/src/fonts) has, without what is of no use here.
static const unsigned short FONT[][2] = {
    { 0x20, 0x7E }, { 0xA0, 0x17F }, { 0x192, 0x192 }, { 0x218, 0x21B }, { 0x2C6, 0x2C7 }, { 0x2D8, 0x2DD },
    { 0x300, 0x304 }, { 0x306, 0x30C }, { 0x384, 0x38A }, { 0x38C, 0x38C }, { 0x38E, 0x3A1 }, { 0x3A3, 0x3CE },
    { 0x400, 0x486 }, { 0x488, 0x513 }, { 0x1E80, 0x1E85 }, { 0x1EA0, 0x1EF9 }, { 0x2000, 0x200A },
    { 0x2013, 0x2015 }, { 0x2017, 0x201E }, { 0x2020, 0x2022 }, { 0x2026, 0x2026 }, { 0x2030, 0x2030 },
    { 0x2032, 0x2033 }, { 0x2039, 0x203A }, { 0x203C, 0x203C }, { 0x2044, 0x2044 }, { 0x2070, 0x2070 },
    { 0x2074, 0x207A }, { 0x207C, 0x208A }, { 0x20AA, 0x20AC }, { 0x2116, 0x2116 }, { 0x2122, 0x2122 },
    { 0x2202, 0x2202 }, { 0x2211, 0x2212 }, { 0x2215, 0x2215 }, { 0x221A, 0x221A }, { 0x221E, 0x221E },
    { 0x222B, 0x222B }, { 0x2248, 0x2248 }, { 0x2260, 0x2260 }, { 0x2264, 0x2265 }, { 0x25CA, 0x25CA },
    { 0xFB00, 0xFB04 }, { 0xFFFD, 0xFFFD }
};

// What it does not have but people write: first and last character, and what to
// show instead (at most 4 bytes; "" for what is not seen).
static const struct { unsigned int first, last; const char* text; } INSTEAD[] = {
    { 0xAD, 0xAD, "" }, { 0x200B, 0x200F, "" }, { 0x2028, 0x2029, "\n" }, { 0x202A, 0x202E, "" },
    { 0x202F, 0x202F, "\xC2\xA0" },     // French, before ! ? ; :
    { 0x2060, 0x206F, "" }, { 0xFE00, 0xFE0F, "" }, { 0xFEFF, 0xFEFF, "" }, { 0x1F3FB, 0x1F3FF, "" },
    { 0x2010, 0x2011, "-" }, { 0x25CF, 0x25CF, "\xE2\x80\xA2" },
    { 0x2190, 0x2190, "<-" }, { 0x2192, 0x2192, "->" }, { 0x2194, 0x2194, "<->" }, { 0x21D2, 0x21D2, "=>" },
    { 0x2705, 0x2705, "[ok]" }, { 0x2713, 0x2714, "[ok]" }, { 0x274C, 0x274C, "[x]" }, { 0x2728, 0x2728, "*" },
    { 0x2764, 0x2764, "<3" }, { 0x2665, 0x2665, "<3" }, { 0x1F493, 0x1F49C, "<3" }, { 0x1F970, 0x1F970, "<3" },
    { 0x1F609, 0x1F609, ";)" }, { 0x1F600, 0x1F606, ":D" }, { 0x1F923, 0x1F923, ":D" },
    { 0x1F60A, 0x1F60D, ":)" }, { 0x1F642, 0x1F642, ":)" }, { 0x1F614, 0x1F614, ":(" },
    { 0x1F622, 0x1F622, ":(" }, { 0x1F62D, 0x1F62D, ":'(" }, { 0x1F61B, 0x1F61D, ":P" }, { 0x1F44D, 0x1F44D, "+1" }
};

#define COUNT(array) (sizeof(array) / sizeof((array)[0]))

// The character at text[*at], *at moved past it. A byte that is not UTF-8 (cut,
// too long a form, half of a UTF-16 pair...) is one UNKNOWN.
static unsigned int character(const unsigned char* text, unsigned long size, unsigned long* at) {
    unsigned long i = *at;
    unsigned int c = text[i];
    unsigned int more = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : 1;
    unsigned int least = more == 3 ? 0x10000 : more == 2 ? 0x800 : 0x80;
    *at = i + 1;
    if (c < 0x80) return c;
    if (c < 0xC2 || c > 0xF4 || more >= size - i) return UNKNOWN;
    unsigned int code = c & (0x3F >> more);
    for (unsigned int k = 1; k <= more; k++) {
        if ((text[i + k] & 0xC0) != 0x80) return UNKNOWN;
        code = (code << 6) | (text[i + k] & 0x3F);
    }
    if (code < least || code > 0x10FFFF || (code >= 0xD800 && code <= 0xDFFF)) return UNKNOWN;
    *at = i + 1 + more;
    return code;
}

unsigned long cleanText(const char* text, unsigned long size, char* out) {
    const unsigned char* in = (const unsigned char*)text;
    unsigned long at = 0;
    unsigned long n = 0;
    while (at < size) {
        unsigned long start = at;
        unsigned int c = character(in, size, &at);
        const char* instead = 0;
        int known = c == '\n';
        if (c == '\r') instead = "";
        if (c == '\t') instead = "    ";
        for (unsigned long i = 0; i < COUNT(INSTEAD) && !instead; i++) {
            if (c >= INSTEAD[i].first && c <= INSTEAD[i].last) instead = INSTEAD[i].text;
        }
        for (unsigned long i = 0; i < COUNT(FONT) && !known; i++) known = c >= FONT[i][0] && c <= FONT[i][1];

        if (!instead && (!known || c == UNKNOWN)) instead = "\xEF\xBF\xBD";
        if (instead) {
            for (; *instead; instead++) out[n++] = *instead;
            continue;
        }
        // drawText takes c[RRRGGGBBB; for a color: a space of no width between
        // the two keeps it as text.
        if (c == '[' && n > 0 && out[n - 1] == 'c') {
            memcpy(out + n, "\xE2\x80\x8B", 3);
            n += 3;
        }
        while (start < at) out[n++] = text[start++];
    }
    out[n] = 0;
    return n;
}

// So that many links which never end do not take long.
#define LINK_TEXT_MAX    1024
#define LINK_ADDRESS_MAX 4096

// The bracket that closes the one at `at`, on the same line and at most `max`
// bytes later, 0 if there is none.
static const char* closing(const char* at, const char* end, char close, unsigned long max) {
    char open = *at;
    int depth = 0;
    if ((unsigned long)(end - at) > max) end = at + max;
    for (; at < end && *at != '\n'; at++) {
        if (*at == open) depth++;
        if (*at == close && --depth == 0) return at;
    }
    return 0;
}

// The end of the link at `at` (after its last bracket), 0 if that is not one.
// Its text ends at *textEnd.
static const char* linkEnd(const char* at, const char* end, const char** textEnd) {
    const char* stop = closing(at, end, ']', LINK_TEXT_MAX);
    if (!stop || end - stop < 2 || stop[1] != '(') return 0;
    int seen = 0;
    for (const char* c = at + 1; c < stop; c++) {
        if (*c != ' ') seen = 1;
        if (*c == ']' && c[1] == '(') return 0;         // a link in a link: the inner one counts
    }
    if (!seen) return 0;

    const char* address = stop + 2;
    const char* last = closing(stop + 1, end, ')', LINK_ADDRESS_MAX);
    if (!last || (!skip(&address, last, "https://") && !skip(&address, last, "http://")) || address == last) return 0;
    for (; address < last; address++) if (*address == ' ') return 0;
    *textEnd = stop;
    return last + 1;
}

// The end of the code at `at`: after as many ` as it starts with, or only after
// the first ones if it is never closed.
static const char* codeEnd(const char* at, const char* end) {
    const char* start = at;
    while (at < end && *at == '`') at++;
    const char* inside = at;
    while (at < end) {
        const char* ticks = at;
        while (at < end && *at == '`') at++;
        if (at - ticks == inside - start) return at;
        if (at == ticks) at++;
    }
    return inside;
}

unsigned long hideLinks(char* text, unsigned long size) {
    const char* at = text;
    const char* end = text + size;
    unsigned long n = 0;
    while (at < end) {
        const char* textEnd = 0;
        const char* next = *at == '[' ? linkEnd(at, end, &textEnd) : 0;
        if (next) {
            text[n++] = LINK_START;
            for (at++; at < textEnd; at++) text[n++] = *at;
            text[n++] = LINK_END;
            at = next;
            continue;
        }
        next = *at == '`' ? codeEnd(at, end) : at + 1;
        while (at < next) text[n++] = *at++;
    }
    return n;
}
