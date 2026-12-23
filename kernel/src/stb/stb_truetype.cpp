// The stb_truetype implementation, set up for the kernel, behind a few plain
// functions (see Graphics.Font in graphics.uhc).
#include <stddef.h>
#include <string.h>

// From memory.uhc. C++ linkage: this file can't be a .c.
void* malloc(unsigned long long size);
void free(void* ptr);

// ---- the bit of <math.h> stb_truetype wants ---------------------------------
// floor, sqrt and fabs are what TrueType outlines use. pow, fmod, cos and
// acos only serve cubic curves (OpenType/CFF fonts): correct, not fast.

static const double PI = 3.14159265358979323846;

static double mFabs(double x) { return x < 0 ? -x : x; }

static int mFloor(double x) {
    int i = (int)x;
    return (double)i > x ? i - 1 : i;
}

static int mCeil(double x) {
    int i = (int)x;
    return (double)i < x ? i + 1 : i;
}

static double mSqrt(double x) {
    double r;
    __asm__ ("sqrtsd %1, %0" : "=x"(r) : "x"(x));
    return r;
}

static double mFmod(double x, double y) {
    if (y == 0) return 0;
    double q = x / y;
    if (mFabs(q) > 9e15) return 0;
    return x - (double)(long long)q * y;
}

static double mCos(double x) {
    x = mFmod(x, 2 * PI);
    if (x > PI) x -= 2 * PI;
    if (x < -PI) x += 2 * PI;
    double sign = 1;
    if (x > PI / 2) { x = PI - x; sign = -1; }
    if (x < -PI / 2) { x = -PI - x; sign = -1; }
    double x2 = x * x;
    double term = 1;
    double sum = 1;
    for (int i = 1; i <= 10; i++) {
        term *= -x2 / ((2 * i - 1) * (2 * i));
        sum += term;
    }
    return sign * sum;
}

// cos goes down from 1 to -1 over 0..pi: search it.
static double mAcos(double x) {
    if (x >= 1) return 0;
    if (x <= -1) return PI;
    double lo = 0;
    double hi = PI;
    for (int i = 0; i < 50; i++) {
        double mid = (lo + hi) / 2;
        if (mCos(mid) > x) lo = mid;
        else hi = mid;
    }
    return (lo + hi) / 2;
}

static double mLog(double x) {
    if (x <= 0) return -1e300;
    int k = 0;
    while (x > 1.5) { x /= 2; k++; }
    while (x < 0.75) { x *= 2; k--; }
    double t = (x - 1) / (x + 1);       // ln x = 2 atanh(t)
    double t2 = t * t;
    double term = t;
    double sum = 0;
    for (int i = 1; i < 40; i += 2) {
        sum += term / i;
        term *= t2;
    }
    return 2 * sum + k * 0.69314718055994530942;
}

static double mExp(double x) {
    if (x > 700) return 1e300;
    if (x < -700) return 0;
    int k = mFloor(x / 0.69314718055994530942 + 0.5);
    double r = x - k * 0.69314718055994530942;
    double term = 1;
    double sum = 1;
    for (int i = 1; i < 20; i++) {
        term *= r / i;
        sum += term;
    }
    while (k > 0) { sum *= 2; k--; }
    while (k < 0) { sum /= 2; k++; }
    return sum;
}

static double mPow(double x, double y) {
    if (y == 0) return 1;
    if (x == 0) return 0;
    if (x < 0) {
        long long whole = (long long)y;
        if ((double)whole != y) return 0;           // no real result
        double r = mExp(y * mLog(-x));
        return (whole & 1) ? -r : r;
    }
    return mExp(y * mLog(x));
}

static size_t mStrlen(const char* s) {
    size_t n = 0;
    while (s[n]) n++;
    return n;
}

#define STBTT_ifloor(x)    mFloor(x)
#define STBTT_iceil(x)     mCeil(x)
#define STBTT_sqrt(x)      mSqrt(x)
#define STBTT_pow(x, y)    mPow(x, y)
#define STBTT_fmod(x, y)   mFmod(x, y)
#define STBTT_cos(x)       mCos(x)
#define STBTT_acos(x)      mAcos(x)
#define STBTT_fabs(x)      mFabs(x)
#define STBTT_malloc(x, u) ((void)(u), malloc(x))
#define STBTT_free(x, u)   ((void)(u), free(x))
#define STBTT_assert(x)    ((void)0)
#define STBTT_strlen(x)    mStrlen(x)

#define STBTT_STATIC
#define STB_TRUETYPE_IMPLEMENTATION
#include "stb_truetype.h"

// ---- what the kernel uses ---------------------------------------------------

static stbtt_fontinfo font;
static int ready = 0;

extern "C" {

// The font file stays where it is: it must outlive every other call.
int ttfInit(const unsigned char* data) {
    ready = 0;
    int offset = stbtt_GetFontOffsetForIndex(data, 0);
    if (offset < 0) return 0;
    if (!stbtt_InitFont(&font, data, offset)) return 0;
    ready = 1;
    return 1;
}

// What to multiply the font's units by for letters `pixels` high (the em).
float ttfScale(float pixels) {
    return ready ? stbtt_ScaleForMappingEmToPixels(&font, pixels) : 0;
}

// The font's glyph for a character, 0 when it has none.
int ttfGlyph(int codepoint) {
    return ready ? stbtt_FindGlyphIndex(&font, codepoint) : 0;
}

// How far the pen moves after a glyph, in font units.
int ttfAdvance(int glyph) {
    if (!ready) return 0;
    int advance = 0;
    int bearing = 0;
    stbtt_GetGlyphHMetrics(&font, glyph, &advance, &bearing);
    return advance;
}

// A glyph drawn at `scale`: w by h bytes of coverage (0..255) to free(),
// whose top left goes at (xoff, yoff) from the pen on the baseline.
// nullptr when there is nothing to draw (a space).
unsigned char* ttfBitmap(int glyph, float scale, int* w, int* h, int* xoff, int* yoff) {
    *w = 0;
    *h = 0;
    *xoff = 0;
    *yoff = 0;
    if (!ready) return nullptr;
    return stbtt_GetGlyphBitmap(&font, scale, scale, glyph, w, h, xoff, yoff);
}

}
