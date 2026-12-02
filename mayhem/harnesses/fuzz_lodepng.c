// tulip's vendored lodepng (tulip/shared/lodepng.c), decoding PNG bytes to RGBA8 the way
// modtulip.c's bg_png / sprite_png do (lodepng_decode_memory to LCT_RGBA, 8).
#include <stdint.h>
#include <stdlib.h>
#include "lodepng.h"

// polyfills.c (tulip/shared) provides these on top of the MicroPython HAL; on a host they are plain
// libc allocations (MALLOC_CAP_* are 0 off-ESP).
void *malloc_caps(uint32_t size, uint32_t flags) { (void)flags; return malloc(size); }
void *realloc_caps(void *ptr, uint32_t size, uint32_t caps) { (void)caps; return realloc(ptr, size); }
void free_caps(void *ptr) { free(ptr); }

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
    // lodepng_decode_memory(..., LCT_RGBA, 8) is lodepng_decode with this state (lodepng.c). The
    // CRC/Adler-32/NLEN checks are turned off, as upstream lodepng's own fuzzer does: a mutated input
    // almost never keeps its checksums valid, so with them on nearly every input stops at the first
    // changed chunk and the decoder is never reached. The decode path itself is unchanged.
    LodePNGState state;
    lodepng_state_init(&state);
    state.info_raw.colortype = LCT_RGBA;
    state.info_raw.bitdepth = 8;
#ifdef LODEPNG_COMPILE_ANCILLARY_CHUNKS
    state.decoder.read_text_chunks = 0;  // as lodepng_decode_memory: the device never reads these
    state.decoder.remember_unknown_chunks = 0;
#endif
    state.decoder.ignore_crc = 1;
    state.decoder.zlibsettings.ignore_adler32 = 1;
    state.decoder.zlibsettings.ignore_nlen = 1;
    unsigned char *img = NULL;
    unsigned w = 0, h = 0;
    // With the CRCs off a mutated IHDR is accepted, and decodeGeneric reserves the IHDR-declared
    // raw size (lodepng_get_raw_size_idat(w, h, bpp), up to ~2^31 x 2^31 pixels) before inflating, a
    // documented allocation that max_output_size does not bound (lodepng.h). As upstream lodepng's
    // fuzzer does, decline images above 16 Mpixel (64 MiB RGBA8; tulip's screen is 1024x600) so the
    // target finds decoder bugs rather than libFuzzer's out-of-memory limit.
    if (lodepng_inspect(&w, &h, &state, data, size) == 0 && (uint64_t)w * h > (1u << 24)) {
        lodepng_state_cleanup(&state);
        return -1;
    }
    unsigned e = lodepng_decode(&img, &w, &h, &state, data, size);
    (void)e;
    free(img);
    lodepng_state_cleanup(&state);
    return 0;
}
