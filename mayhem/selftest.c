// Known-answer functional checks for the code the fuzz targets reach, built with normal flags by
// build.sh and run by test.sh. Each check prints "PASS <name>" or "FAIL <name>: <why>".
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "harnesses/amy_fuzz_common.h"
#include "amy_midi.h"
#include "xcc700t.h"
#include "xcc700w.h"
#include "lodepng.h"

// AMY (amy.c) defines malloc_caps; lodepng also needs these two, which tulip's polyfills.c provides.
void *realloc_caps(void *ptr, uint32_t size, uint32_t caps) { (void)caps; return realloc(ptr, size); }
void free_caps(void *ptr) { free(ptr); }
static int fails = 0;
#define CHECK(name, cond, ...) do { if (cond) printf("PASS %s\n", name); \
    else { printf("FAIL %s: ", name); printf(__VA_ARGS__); printf("\n"); fails++; } } while (0)

// Render `blocks` blocks; return RMS of the left channel and count of upward zero crossings.
static double render_stats(int blocks, int *crossings) {
    double acc = 0; long n = 0; int prev = 0, xc = 0;
    for (int b = 0; b < blocks; b++) {
        int16_t *buf = amy_simple_fill_buffer();
        for (int i = 0; i < AMY_BLOCK_SIZE; i++) {
            int s = buf[i * AMY_NCHANS];
            acc += (double)s * s; n++;
            if (prev < 0 && s >= 0) xc++;
            prev = s;
        }
    }
    if (crossings) *crossings = xc;
    return sqrt(acc / n);
}

static void test_amy_sine(void) {
    amy_fuzz_start(0);
    int xc;
    double rms0 = render_stats(10, NULL);
    CHECK("amy_silence_before_note", rms0 < 1.0, "rms=%f", rms0);
    char m[] = "v0w0f440a1l1";
    amy_add_message(m);
    int blocks = AMY_SAMPLE_RATE / AMY_BLOCK_SIZE;  // ~1 second
    double rms = render_stats(blocks, &xc);
    double secs = (double)blocks * AMY_BLOCK_SIZE / AMY_SAMPLE_RATE;
    double hz = xc / secs;
    CHECK("amy_sine_audible", rms > 500.0, "rms=%f", rms);
    CHECK("amy_sine_440hz", fabs(hz - 440.0) < 10.0, "measured %f Hz", hz);
    char off[] = "v0l0";
    amy_add_message(off);
    render_stats(blocks, NULL);
    double rms2 = render_stats(10, NULL);
    CHECK("amy_note_off_silences", rms2 < 50.0, "rms=%f", rms2);
    amy_fuzz_stop();
}

static void test_amy_midi(void) {
    amy_fuzz_start(1);
    uint8_t on[] = {0x90, 69, 100};
    convert_midi_bytes_to_messages(on, sizeof on, 0);
    double rms = render_stats(40, NULL);
    CHECK("midi_note_on_plays", rms > 100.0, "rms=%f", rms);
    // An AMY wire message wrapped in sysex (00 03 45 prefix) sets osc 100 to a 220 Hz sine.
    uint8_t off[] = {0x80, 69, 0};
    convert_midi_bytes_to_messages(off, sizeof off, 0);
    render_stats(200, NULL);
    const char *wire = "v100w0f220a1l1";
    uint8_t sx[64]; size_t k = 0;
    sx[k++] = 0xF0; sx[k++] = 0x00; sx[k++] = 0x03; sx[k++] = 0x45;
    for (const char *p = wire; *p; p++) sx[k++] = (uint8_t)*p;
    sx[k++] = 0xF7;
    convert_midi_bytes_to_messages(sx, k, 0);
    int xc;
    int blocks = AMY_SAMPLE_RATE / AMY_BLOCK_SIZE;
    render_stats(2, NULL);
    double rms2 = render_stats(blocks, &xc);
    double hz = xc / ((double)blocks * AMY_BLOCK_SIZE / AMY_SAMPLE_RATE);
    CHECK("midi_sysex_wire_220hz", rms2 > 500.0 && fabs(hz - 220.0) < 10.0, "rms=%f hz=%f", rms2, hz);
    amy_fuzz_stop();
}

static void put16(uint8_t *p, uint16_t v) { p[0] = v; p[1] = v >> 8; }
static void put32(uint8_t *p, uint32_t v) { p[0] = v; p[1] = v >> 8; p[2] = v >> 16; p[3] = v >> 24; }

static void test_amy_wav(void) {
    // 1 s mono 16-bit 44.1 kHz WAV of a full-scale-ish 441 Hz square wave.
    enum { SR = 44100, N = 44100 };
    size_t sz = 44 + N * 2;
    uint8_t *w = calloc(1, sz);
    memcpy(w, "RIFF", 4); put32(w + 4, sz - 8); memcpy(w + 8, "WAVEfmt ", 8);
    put32(w + 16, 16); put16(w + 20, 1); put16(w + 22, 1); put32(w + 24, SR); put32(w + 28, SR * 2);
    put16(w + 32, 2); put16(w + 34, 16); memcpy(w + 36, "data", 4); put32(w + 40, N * 2);
    for (int i = 0; i < N; i++) put16(w + 44 + 2 * i, (uint16_t)(int16_t)(((i / 50) & 1) ? -16000 : 16000));
    amy_fuzz_start(0);
    memfs_put("sq.wav", w, sz);
    free(w);
    char m1[] = "zF1024,sq.wav,60";
    amy_add_message(m1);
    char m2[] = "v0w7p1024n60a1l1";
    amy_add_message(m2);
    int xc;
    double rms = render_stats(100, &xc);
    double hz = xc / (100.0 * AMY_BLOCK_SIZE / AMY_SAMPLE_RATE);
    CHECK("wav_file_preset_plays", rms > 500.0, "rms=%f", rms);
    CHECK("wav_file_preset_pitch", fabs(hz - 441.0 * SR / AMY_SAMPLE_RATE) < 25.0, "hz=%f", hz);
    amy_fuzz_stop();
}

static const char *DSP =
    "void process(int *buf, int frames, int chans) {\n"
    "    int i = 0;\n"
    "    while (i < frames * chans) { buf[i] = (buf[i] >> 18) << 18; i = i + 1; }\n"
    "}\n";
static const char *BAD = "void process(int x) { return x +; }";

static void test_xcc700(void) {
    uint8_t *out = NULL; uint32_t sz = 0, bss = 0, ro = 0; char err[256] = {0};
    int r = xcc700_compile(DSP, "process", &out, &sz, err, sizeof err);
    CHECK("xcc700t_compiles_dsp", r == 0 && out && sz > 52 && memcmp(out, "\x7f" "ELF", 4) == 0 && out[4] == 1,
          "r=%d sz=%u err=%s", r, sz, err);
    // e_machine (offset 18) is EM_XTENSA = 94
    CHECK("xcc700t_elf_is_xtensa", r == 0 && out[18] == 94 && out[19] == 0, "e_machine=%d", out ? out[18] : -1);
    free(out); out = NULL; err[0] = 0;
    r = xcc700_compile(BAD, "process", &out, &sz, err, sizeof err);
    CHECK("xcc700t_rejects_syntax_error", r != 0 && err[0] != 0, "r=%d", r);
    err[0] = 0;
    r = xcc700w_compile(DSP, "process", &out, &sz, &bss, &ro, err, sizeof err);
    CHECK("xcc700w_compiles_dsp", r == 0 && out && sz > 8 && memcmp(out, "\0asm\1\0\0\0", 8) == 0,
          "r=%d sz=%u err=%s", r, sz, err);
    free(out); out = NULL; err[0] = 0;
    r = xcc700w_compile(BAD, "process", &out, &sz, &bss, &ro, err, sizeof err);
    CHECK("xcc700w_rejects_syntax_error", r != 0 && err[0] != 0, "r=%d", r);
}

static void test_lodepng(void) {
    // 3x2 RGBA image, encode then decode through tulip's lodepng.
    unsigned char px[3 * 2 * 4];
    for (int i = 0; i < 24; i++) px[i] = (unsigned char)(i * 11 + 3);
    unsigned char *png = NULL; size_t pngsz = 0;
    unsigned e = lodepng_encode32(&png, &pngsz, px, 3, 2);
    CHECK("lodepng_encode", e == 0 && pngsz > 8 && memcmp(png, "\x89PNG\r\n\x1a\n", 8) == 0, "e=%u", e);
    unsigned char *img = NULL; unsigned w = 0, h = 0;
    e = lodepng_decode_memory(&img, &w, &h, png, pngsz, LCT_RGBA, 8);
    CHECK("lodepng_decode_roundtrip", e == 0 && w == 3 && h == 2 && img && memcmp(img, px, 24) == 0,
          "e=%u w=%u h=%u", e, w, h);
    free(img); img = NULL;
    if (png && pngsz > 40) png[33] ^= 0xff;  // corrupt the IHDR CRC
    e = lodepng_decode_memory(&img, &w, &h, png, pngsz, LCT_RGBA, 8);
    CHECK("lodepng_rejects_bad_crc", e != 0, "e=%u", e);
    free(img); free(png);
}

int main(void) {
    test_amy_sine();
    test_amy_midi();
    test_amy_wav();
    test_xcc700();
    test_lodepng();
    printf("selftest done: %d failure(s)\n", fails);
    return fails ? 1 : 0;
}
