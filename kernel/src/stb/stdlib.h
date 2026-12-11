// stb_image.h always includes <stdlib.h>, but with our macros it only needs abs.
#pragma once

static inline int abs(int x) { return x < 0 ? -x : x; }
