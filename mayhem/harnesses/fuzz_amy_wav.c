// WAV file sample loading: the input is a .wav file that the wire command `zF<preset>,<file>,<note>`
// loads as a file-backed PCM preset (wave_parse_header + pcm_load_file), then a note plays it so
// the streaming reader in pcm.c pulls the sample data during render.
#include "amy_fuzz_common.h"

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
    amy_fuzz_start(0);
    memfs_put("in.wav", data, size);
    char m1[] = "zF1024,in.wav,60";
    amy_add_message(m1);
    char m2[] = "v0w7p1024n60l1";
    amy_add_message(m2);
    amy_fuzz_render(8);
    char m3[] = "v0l0";
    amy_add_message(m3);
    amy_fuzz_render(2);
    amy_fuzz_stop();
    return 0;
}
