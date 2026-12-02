// xcc700w: tulip's small-C compiler (user C DSP, web backend) to WebAssembly.
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "xcc700w.h"

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
    char *src = malloc(size + 1);  // the API takes a NUL-terminated C string
    memcpy(src, data, size);
    src[size] = 0;
    uint8_t *out = NULL;
    uint32_t out_sz = 0, bss = 0, ro = 0;
    char err[256];
    if (xcc700w_compile(src, "process", &out, &out_sz, &bss, &ro, err, sizeof err) == 0) free(out);
    free(src);
    return 0;
}
