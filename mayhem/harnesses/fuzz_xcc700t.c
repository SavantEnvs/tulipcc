// xcc700t: tulip's small-C compiler (user C DSP) to an Xtensa ELF, as tulip's user_c_dsp calls it.
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "xcc700t.h"

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
    char *src = malloc(size + 1);  // the API takes a NUL-terminated C string
    memcpy(src, data, size);
    src[size] = 0;
    uint8_t *elf = NULL;
    uint32_t elf_sz = 0;
    char err[256];
    if (xcc700_compile(src, "process", &elf, &elf_sz, err, sizeof err) == 0) free(elf);
    free(src);
    return 0;
}
