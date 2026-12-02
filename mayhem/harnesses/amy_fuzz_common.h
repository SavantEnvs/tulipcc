// Shared setup for the AMY harnesses: an in-memory file layer installed through AMY's own
// amy_external_f*_hook interface, so a wire message that names a file (zT transfer, zF WAV
// preset) never touches the real filesystem and nothing survives from one input to the next.
#ifndef AMY_FUZZ_COMMON_H
#define AMY_FUZZ_COMMON_H
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "amy.h"
#include "amy_midi.h"

// examples.c references delay_ms(); hosts (amy-message.c etc.) provide it. Nothing waits here.
void delay_ms(uint32_t ms) { (void)ms; }

// AMY is built with -DAMY_HOST_MIDI: the embedding host owns the MIDI device layer (amy_midi.h),
// as macos_midi.m and the VCV plugin do. This host has no MIDI device: it only allocates the sysex
// buffer that every platform must provide, and MIDI bytes arrive via convert_midi_bytes_to_messages.
// (AMY's own no-ALSA Linux fallback leaves sysex_buffer NULL, so any 0xF0 there is a NULL write.)
void run_midi() {
    if (sysex_buffer == NULL) sysex_buffer = malloc(MAX_SYSEX_BYTES);
}
void stop_midi() {
    free(sysex_buffer);
    sysex_buffer = NULL;
    sysex_len = 0;
}
void midi_out(uint8_t *bytes, uint16_t len) { midi_out_external_hook(bytes, len); }

#define MEMFS_FILES 8
#define MEMFS_HANDLES 8
#define MEMFS_MAX_SIZE (1u << 20)
typedef struct { char name[MAX_FILENAME_LEN]; uint8_t *data; uint32_t size; int used; } memfs_file_t;
typedef struct { int file; uint32_t pos; int used; } memfs_handle_t;
static memfs_file_t memfs_files[MEMFS_FILES];
static memfs_handle_t memfs_handles[MEMFS_HANDLES + 1];  // handle 0 is invalid

static int memfs_find(const char *name) {
    for (int i = 0; i < MEMFS_FILES; i++)
        if (memfs_files[i].used && strncmp(memfs_files[i].name, name, MAX_FILENAME_LEN) == 0) return i;
    return -1;
}
static int memfs_create(const char *name) {
    int i = memfs_find(name);
    if (i >= 0) { free(memfs_files[i].data); memfs_files[i].data = NULL; memfs_files[i].size = 0; return i; }
    for (i = 0; i < MEMFS_FILES; i++) if (!memfs_files[i].used) {
        memfs_files[i].used = 1;
        strncpy(memfs_files[i].name, name, MAX_FILENAME_LEN - 1);
        memfs_files[i].name[MAX_FILENAME_LEN - 1] = 0;
        memfs_files[i].data = NULL; memfs_files[i].size = 0;
        return i;
    }
    return -1;
}
static uint32_t memfs_fopen(char *filename, const char *mode) {
    int f = (mode[0] == 'w' || mode[0] == 'a') ? memfs_create(filename) : memfs_find(filename);
    if (f < 0) return 0;
    for (uint32_t h = 1; h <= MEMFS_HANDLES; h++) if (!memfs_handles[h].used) {
        memfs_handles[h].used = 1; memfs_handles[h].file = f; memfs_handles[h].pos = 0;
        return h;
    }
    return 0;
}
static memfs_handle_t *memfs_h(uint32_t h) {
    return (h >= 1 && h <= MEMFS_HANDLES && memfs_handles[h].used) ? &memfs_handles[h] : NULL;
}
static uint32_t memfs_fread(uint32_t h, uint8_t *buf, uint32_t len) {
    memfs_handle_t *mh = memfs_h(h); if (!mh) return 0;
    memfs_file_t *f = &memfs_files[mh->file];
    if (mh->pos >= f->size) return 0;
    uint32_t n = f->size - mh->pos; if (n > len) n = len;
    memcpy(buf, f->data + mh->pos, n); mh->pos += n;
    return n;
}
static uint32_t memfs_fwrite(uint32_t h, uint8_t *buf, uint32_t len) {
    memfs_handle_t *mh = memfs_h(h); if (!mh) return 0;
    memfs_file_t *f = &memfs_files[mh->file];
    if ((uint64_t)mh->pos + len > MEMFS_MAX_SIZE) return 0;
    if (mh->pos + len > f->size) {
        uint8_t *d = realloc(f->data, mh->pos + len); if (!d) return 0;
        if (mh->pos > f->size) memset(d + f->size, 0, mh->pos - f->size);
        f->data = d; f->size = mh->pos + len;
    }
    memcpy(f->data + mh->pos, buf, len); mh->pos += len;
    return len;
}
static void memfs_fseek(uint32_t h, uint32_t pos) { memfs_handle_t *mh = memfs_h(h); if (mh) mh->pos = pos; }
static void memfs_fclose(uint32_t h) { memfs_handle_t *mh = memfs_h(h); if (mh) mh->used = 0; }
static void memfs_reset(void) {
    for (int i = 0; i < MEMFS_FILES; i++) { free(memfs_files[i].data); memset(&memfs_files[i], 0, sizeof memfs_files[i]); }
    memset(memfs_handles, 0, sizeof memfs_handles);
}
static void memfs_put(const char *name, const uint8_t *data, size_t size) {
    int f = memfs_create(name); if (f < 0) return;
    memfs_files[f].data = malloc(size ? size : 1);
    if (size) memcpy(memfs_files[f].data, data, size);
    memfs_files[f].size = (uint32_t)size;
}

// Fresh AMY per input: amy_start() rebuilds every global (oscs, synths, sequencer, transfer
// state) and amy_stop() frees them, so no input sees another input's state. Single-threaded,
// no audio device, no MIDI device.
static void amy_fuzz_start(int default_synths) {
    amy_config_t c = amy_default_config();
    c.audio = AMY_AUDIO_IS_NONE;
    c.midi = AMY_MIDI_IS_NONE;
    c.platform.multicore = 0;
    c.platform.multithread = 0;
    c.features.default_synths = default_synths;
    c.features.startup_bleep = 0;
    amy_start(c);
    // transfer_init() installs the posix file hooks; replace them with the in-memory layer.
    amy_global.config.amy_external_fopen_hook = memfs_fopen;
    amy_global.config.amy_external_fread_hook = memfs_fread;
    amy_global.config.amy_external_fwrite_hook = memfs_fwrite;
    amy_global.config.amy_external_fseek_hook = memfs_fseek;
    amy_global.config.amy_external_fclose_hook = memfs_fclose;
}
static void amy_fuzz_stop(void) {
    amy_stop();
    memfs_reset();
}
static void amy_fuzz_render(int blocks) {
    for (int i = 0; i < blocks; i++) amy_simple_fill_buffer();
}
// Send each '\n'-separated line as one wire message (NUL-terminated, mutable copy, shorter than
// MAX_MESSAGE_LEN as amy_add_message requires — longer lines are truncated, as amy-message's
// fgets() does), rendering a block after each.
static void amy_fuzz_send_lines(const uint8_t *data, size_t size) {
    char line[MAX_MESSAGE_LEN];
    size_t i = 0;
    while (i < size) {
        size_t n = 0;
        while (i < size && data[i] != '\n') {
            if (n < MAX_MESSAGE_LEN - 2) line[n++] = (char)data[i];
            i++;
        }
        i++;  // skip '\n'
        line[n] = 0;
        amy_add_message(line);
        amy_fuzz_render(1);
    }
}
#endif
