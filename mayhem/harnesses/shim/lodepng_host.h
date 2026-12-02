// Host stand-in for tulip/shared/polyfills.h, which pulls in MicroPython's py/mphal.h and amy.h.
// build.sh compiles lodepng.c with -DPOLYFILLS_H (the real header's include guard, so its body is
// skipped) and -include this file; lodepng.c only needs the allocation hooks, defined in
// fuzz_lodepng.c / selftest.c.
#ifndef LODEPNG_HOST_H
#define LODEPNG_HOST_H
#include <stdint.h>
#include <stdlib.h>
#define MALLOC_CAP_INTERNAL 0
#define MALLOC_CAP_SPIRAM 0
#define MALLOC_CAP_8BIT 0
void *malloc_caps(uint32_t size, uint32_t flags);
void *realloc_caps(void *ptr, uint32_t size, uint32_t caps);
void free_caps(void *ptr);
#endif
