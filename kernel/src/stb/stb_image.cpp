// The stb_image implementation, set up for the kernel (see image.uhc).
#include <stddef.h>
#include <string.h>

// From memory.uhc. C++ linkage: this file can't be a .c.
void* malloc(unsigned long long size);
void free(void* ptr);

static void* stbRealloc(void* ptr, size_t oldSize, size_t newSize) {
    void* out = malloc(newSize);
    if (ptr && out) memcpy(out, ptr, oldSize < newSize ? oldSize : newSize);
    free(ptr);
    return out;
}

#define STBI_MALLOC(size) malloc(size)
#define STBI_FREE(ptr) free(ptr)
#define STBI_REALLOC_SIZED(ptr, oldSize, newSize) stbRealloc(ptr, oldSize, newSize)
#define STBI_ASSERT(x) ((void)0)

#define STBI_NO_STDIO
#define STBI_NO_HDR             // these two need pow / ldexp
#define STBI_NO_LINEAR
#define STBI_NO_SIMD            // no emmintrin.h
#define STBI_NO_THREAD_LOCALS   // no TLS in the kernel

// malloc panics when out of memory: refuse absurd sizes from corrupt files.
#define STBI_MAX_DIMENSIONS 4096

#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>
