// The part of the C library Doom needs, on top of the kernel API.

// Take the KernelApi type without the shortcuts (print(), malloc()...): this
// file defines its own malloc and free.
#define __UNHOLY_KERNEL__
#include <unholy.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <ctype.h>
#include <errno.h>
#include <math.h>
#include <stdint.h>
#include <unistd.h>
#include <sys/stat.h>

extern const KernelApi* __kapi;     // crt0

int errno;

// ---- memory ---------------------------------------------------------------
// Doom leaves everything allocated when it quits. The kernel would reclaim it
// (and say so): every block is in a list, freed when the program ends.

typedef struct Block {
    struct Block* prev;
    struct Block* next;
    size_t size;
    size_t pad;                     // keeps the data 16-byte aligned
} Block;

static Block* blocks;

void* malloc(size_t size) {
    if (size > SIZE_MAX - sizeof(Block)) return NULL;
    Block* b = __kapi->malloc(sizeof(Block) + size);
    if (!b) return NULL;
    b->size = size;
    b->prev = NULL;
    b->next = blocks;
    if (blocks) blocks->prev = b;
    blocks = b;
    return b + 1;
}

void free(void* ptr) {
    if (!ptr) return;
    Block* b = (Block*)ptr - 1;
    if (b->prev) b->prev->next = b->next;
    else blocks = b->next;
    if (b->next) b->next->prev = b->prev;
    __kapi->free(b);
}

void* calloc(size_t count, size_t size) {
    if (size && count > SIZE_MAX / size) return NULL;
    void* p = malloc(count * size);
    if (p) memset(p, 0, count * size);
    return p;
}

void* realloc(void* ptr, size_t size) {
    if (!ptr) return malloc(size);
    size_t old = ((Block*)ptr - 1)->size;
    void* p = malloc(size);
    if (!p) return NULL;
    memcpy(p, ptr, old < size ? old : size);
    free(ptr);
    return p;
}

__attribute__((destructor)) static void freeAll(void) {
    while (blocks) free(blocks + 1);
}

// ---- strings ----------------------------------------------------------------

int isdigit(int c) { return c >= '0' && c <= '9'; }
int isspace(int c) { return c == ' ' || (c >= '\t' && c <= '\r'); }
int isprint(int c) { return c >= 32 && c < 127; }
int isalpha(int c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }
int isalnum(int c) { return isalpha(c) || isdigit(c); }
int toupper(int c) { return c >= 'a' && c <= 'z' ? c - 32 : c; }
int tolower(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }

size_t strlen(const char* s) {
    size_t n = 0;
    while (s[n]) n++;
    return n;
}

int strncmp(const char* a, const char* b, size_t n) {
    for (; n; a++, b++, n--) {
        if (*a != *b) return (unsigned char)*a - (unsigned char)*b;
        if (!*a) break;
    }
    return 0;
}

int strncasecmp(const char* a, const char* b, size_t n) {
    for (; n; a++, b++, n--) {
        int ca = tolower((unsigned char)*a);
        int cb = tolower((unsigned char)*b);
        if (ca != cb) return ca - cb;
        if (!ca) break;
    }
    return 0;
}

int strcmp(const char* a, const char* b) { return strncmp(a, b, SIZE_MAX); }
int strcasecmp(const char* a, const char* b) { return strncasecmp(a, b, SIZE_MAX); }

char* strcpy(char* dest, const char* src) {
    memcpy(dest, src, strlen(src) + 1);
    return dest;
}

char* strncpy(char* dest, const char* src, size_t n) {
    size_t i = 0;
    for (; i < n && src[i]; i++) dest[i] = src[i];
    for (; i < n; i++) dest[i] = 0;
    return dest;
}

char* strcat(char* dest, const char* src) {
    strcpy(dest + strlen(dest), src);
    return dest;
}

char* strchr(const char* s, int c) {
    for (;; s++) {
        if (*s == (char)c) return (char*)s;
        if (!*s) return NULL;
    }
}

char* strrchr(const char* s, int c) {
    char* last = NULL;
    for (;; s++) {
        if (*s == (char)c) last = (char*)s;
        if (!*s) return last;
    }
}

char* strstr(const char* s, const char* needle) {
    size_t n = strlen(needle);
    for (;; s++) {
        if (strncmp(s, needle, n) == 0) return (char*)s;
        if (!*s) return NULL;
    }
}

char* strdup(const char* s) {
    char* p = malloc(strlen(s) + 1);
    return p ? strcpy(p, s) : NULL;
}

// ---- numbers and environment ------------------------------------------------

int abs(int x) { return x < 0 ? -x : x; }
double fabs(double x) { return x < 0 ? -x : x; }

int atoi(const char* s) {
    int n = 0;
    sscanf(s, "%d", &n);
    return n;
}

double atof(const char* s) {
    while (isspace(*s)) s++;
    double sign = *s == '-' ? -1 : 1;
    if (*s == '-' || *s == '+') s++;
    double v = 0;
    for (; isdigit(*s); s++) v = v * 10 + (*s - '0');
    if (*s == '.') {
        double unit = 0.1;
        for (s++; isdigit(*s); s++, unit /= 10) v += (*s - '0') * unit;
    }
    return sign * v;
}

char* getenv(const char* name) { (void)name; return NULL; }
int system(const char* command) { (void)command; return -1; }
int isatty(int fd) { (void)fd; return 1; }
int mkdir(const char* path, int mode) { (void)path; (void)mode; return -1; }

// ---- files --------------------------------------------------------------
// A file is whole in memory: read at the first fread (Doom opens files just
// to see if they exist), written by fclose.

struct FILE {
    char* path;
    unsigned char* data;
    size_t size;
    size_t capacity;
    size_t pos;
    int writing;
    int failed;
};

static FILE console;                // stdout and stderr: lines sent to print()
FILE* stdout = &console;
FILE* stderr = &console;

static char line[256];
static size_t lineLength;

static void flushLine(void) {
    if (!lineLength) return;
    line[lineLength] = 0;
    __kapi->print(line);
    lineLength = 0;
}

static void putConsole(char c) {
    if (c == '\n' || lineLength == sizeof(line) - 1) flushLine();
    if (c != '\n') line[lineLength++] = c;
}

FILE* fopen(const char* path, const char* mode) {
    int writing = mode[0] == 'w';
    long size = __kapi->fileSize(path);
    if (size == UNHOLY_ERR_IS_DIR || (size < 0 && !writing)) {
        errno = size == UNHOLY_ERR_IS_DIR ? EISDIR : ENOENT;
        return NULL;
    }
    if (writing && __kapi->writeFile(path, "", 0) < 0) {
        errno = EIO;
        return NULL;
    }
    FILE* f = calloc(1, sizeof(FILE));
    f->path = strdup(path);
    f->size = writing ? 0 : size;
    f->writing = writing;
    return f;
}

int fflush(FILE* f) {
    if (f == &console) flushLine();
    return 0;
}

int fclose(FILE* f) {
    int r = f->failed ? EOF : 0;
    if (f->writing && __kapi->writeFile(f->path, f->data, f->size) != (long)f->size) r = EOF;
    free(f->data);
    free(f->path);
    free(f);
    return r;
}

static int load(FILE* f) {
    if (f->data || f->failed) return !f->failed;
    f->data = malloc(f->size);
    f->failed = __kapi->readFile(f->path, 0, f->data, f->size) != (long)f->size;
    return !f->failed;
}

size_t fread(void* buf, size_t size, size_t count, FILE* f) {
    if (!size || f->writing || f->pos >= f->size || !load(f)) return 0;
    size_t left = (f->size - f->pos) / size;
    if (count > left) count = left;
    memcpy(buf, f->data + f->pos, size * count);
    f->pos += size * count;
    return count;
}

size_t fwrite(const void* buf, size_t size, size_t count, FILE* f) {
    size_t n = size * count;
    if (f == &console) {
        for (size_t i = 0; i < n; i++) putConsole(((const char*)buf)[i]);
        return count;
    }
    if (!f->writing) return 0;
    if (f->pos + n > f->capacity) {
        size_t capacity = (f->pos + n) * 2;
        unsigned char* data = realloc(f->data, capacity);
        if (!data) return 0;
        f->data = data;
        f->capacity = capacity;
    }
    if (f->pos > f->size) memset(f->data + f->size, 0, f->pos - f->size);   // seeked past the end
    memcpy(f->data + f->pos, buf, n);
    f->pos += n;
    if (f->pos > f->size) f->size = f->pos;
    return count;
}

int fseek(FILE* f, long offset, int whence) {
    if (whence == SEEK_CUR) offset += f->pos;
    if (whence == SEEK_END) offset += f->size;
    if (offset < 0) return -1;
    f->pos = offset;
    return 0;
}

long ftell(FILE* f) { return f->pos; }

int remove(const char* path) { return __kapi->removeFile(path) < 0 ? -1 : 0; }

// The kernel has no rename: copy, then remove.
int rename(const char* from, const char* to) {
    FILE* f = fopen(from, "rb");
    if (!f) return -1;
    int ok = load(f) && __kapi->writeFile(to, f->data, f->size) == (long)f->size;
    fclose(f);
    return ok ? remove(from) : -1;
}

// ---- printf -------------------------------------------------------------
// %d %i %u %x %X %o %c %s %p %% with flags, width, precision and l / z / h.
// No floating point.

typedef struct {
    FILE* file;         // output file, or
    char* buf;          // buffer of `size` bytes
    size_t size;
    size_t length;      // written so far, even if cut
} Output;

static void put(Output* o, char c) {
    if (o->file) fwrite(&c, 1, 1, o->file);
    else if (o->length + 1 < o->size) o->buf[o->length] = c;
    o->length++;
}

static void pad(Output* o, char c, int n) {
    while (n-- > 0) put(o, c);
}

static void format(Output* o, const char* f, va_list args) {
    for (; *f; f++) {
        if (*f != '%') { put(o, *f); continue; }
        f++;

        int left = 0, zero = 0, alt = 0;
        char sign = 0;
        for (;; f++) {
            if (*f == '-') left = 1;
            else if (*f == '0') zero = 1;
            else if (*f == '#') alt = 1;
            else if (*f == '+') sign = '+';
            else if (*f == ' ') sign = sign ? sign : ' ';
            else break;
        }

        int width = 0, precision = -1;
        if (*f == '*') {
            width = va_arg(args, int);
            if (width < 0) { left = 1; width = -width; }
            f++;
        } else {
            while (isdigit(*f)) width = width * 10 + (*f++ - '0');
        }
        if (*f == '.') {
            f++;
            precision = 0;
            if (*f == '*') { precision = va_arg(args, int); f++; }
            else while (isdigit(*f)) precision = precision * 10 + (*f++ - '0');
        }

        int wide = 0;
        for (; *f == 'l' || *f == 'z' || *f == 'h'; f++) if (*f != 'h') wide = 1;

        char tmp[32];
        const char* text = tmp;
        int length = 0;             // of text
        const char* prefix = "";    // sign or 0x, before the zeros
        char signText[2] = { 0, 0 };
        int zeros = 0;

        switch (*f) {
        case 0:
            return;
        case 'c':
            tmp[0] = (char)va_arg(args, int);
            length = 1;
            break;
        case 's':
            text = va_arg(args, const char*);
            if (!text) text = "(null)";
            while ((precision < 0 || length < precision) && text[length]) length++;
            break;
        case 'd': case 'i': case 'u': case 'x': case 'X': case 'o': case 'p': {
            unsigned long v;
            unsigned int base = *f == 'o' ? 8 : *f == 'x' || *f == 'X' || *f == 'p' ? 16 : 10;
            if (*f == 'p') {
                v = (unsigned long)va_arg(args, void*);
                prefix = "0x";
            } else if (*f == 'd' || *f == 'i') {
                long n = wide ? va_arg(args, long) : va_arg(args, int);
                v = n < 0 ? 0 - (unsigned long)n : (unsigned long)n;
                signText[0] = n < 0 ? '-' : sign;
                prefix = signText;
            } else {
                v = wide ? va_arg(args, unsigned long) : va_arg(args, unsigned int);
                if (alt && base == 16 && v) prefix = "0x";
            }
            const char* digits = *f == 'X' ? "0123456789ABCDEF" : "0123456789abcdef";
            char* p = tmp + sizeof(tmp);
            for (; v; v /= base) *--p = digits[v % base];
            if (p == tmp + sizeof(tmp) && precision != 0) *--p = '0';
            text = p;
            length = (int)(tmp + sizeof(tmp) - p);
            if (precision >= 0) zeros = precision - length;
            else if (zero && !left) zeros = width - length - (int)strlen(prefix);
            if (zeros < 0) zeros = 0;
            break;
        }
        default:                    // %% and what is not supported
            tmp[0] = *f;
            length = 1;
        }

        int blank = width - length - zeros - (int)strlen(prefix);
        if (!left) pad(o, ' ', blank);
        while (*prefix) put(o, *prefix++);
        pad(o, '0', zeros);
        for (int i = 0; i < length; i++) put(o, text[i]);
        if (left) pad(o, ' ', blank);
    }
}

int vsnprintf(char* buf, size_t size, const char* fmt, va_list args) {
    Output o = { NULL, buf, size, 0 };
    format(&o, fmt, args);
    if (size) buf[o.length < size ? o.length : size - 1] = 0;
    return (int)o.length;
}

int vfprintf(FILE* f, const char* fmt, va_list args) {
    Output o = { f, NULL, 0, 0 };
    format(&o, fmt, args);
    return (int)o.length;
}

int snprintf(char* buf, size_t size, const char* fmt, ...) {
    va_list args;
    va_start(args, fmt);
    int n = vsnprintf(buf, size, fmt, args);
    va_end(args);
    return n;
}

int fprintf(FILE* f, const char* fmt, ...) {
    va_list args;
    va_start(args, fmt);
    int n = vfprintf(f, fmt, args);
    va_end(args);
    return n;
}

int printf(const char* fmt, ...) {
    va_list args;
    va_start(args, fmt);
    int n = vfprintf(stdout, fmt, args);
    va_end(args);
    return n;
}

int putchar(int c) {
    putConsole((char)c);
    return c;
}

int puts(const char* s) {
    while (*s) putConsole(*s++);
    putConsole('\n');
    return 0;
}

// ---- scanf ----------------------------------------------------------------
// Whitespace, plain characters and %d %i %x %o, into an int.

int sscanf(const char* s, const char* f, ...) {
    va_list args;
    va_start(args, f);
    int count = 0;
    for (; *f; f++) {
        if (isspace(*f)) {
            while (isspace(*s)) s++;
            continue;
        }
        if (*f != '%') {
            if (*s++ != *f) break;
            continue;
        }
        f++;
        while (isspace(*s)) s++;
        int negative = *s == '-';
        if (*s == '-' || *s == '+') s++;

        unsigned int base = *f == 'x' ? 16 : *f == 'o' ? 8 : 10;
        int hexPrefix = s[0] == '0' && (s[1] == 'x' || s[1] == 'X');
        if (*f == 'i' && *s == '0') base = hexPrefix ? 16 : 8;
        if (base == 16 && hexPrefix) s += 2;

        unsigned int v = 0;
        int digits = 0;
        for (;; s++, digits++) {
            int c = tolower((unsigned char)*s);
            unsigned int d = isdigit(c) ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : 99;
            if (d >= base) break;
            v = v * base + d;
        }
        if (!digits) break;
        *va_arg(args, int*) = negative ? -(int)v : (int)v;
        count++;
    }
    va_end(args);
    return count;
}
