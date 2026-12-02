// Raw MIDI byte stream (DIN/UART or USB) incl. sysex-wrapped AMY wire messages, through AMY's
// MIDI parser. First byte picks the transport flag; the rest is fed in chunks of up to 64 bytes
// with a render block between chunks (as a MIDI RX task interleaves with audio).
#include "amy_fuzz_common.h"
#include "amy_midi.h"

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
    if (size < 1) return -1;
    uint8_t usb = data[0] & 1;
    data++; size--;
    // Not features.default_synths: amy_default_synths() loads the GM drum patch (patches.h), whose
    // trailing `io77,...` midi-mapping message is read past its end by midi_mapping_from_message
    // (parse.c) — an ASan global-buffer-overflow on every start, before any input byte is used.
    // Instead give channel 1 a Juno patch, so note/CC/program/pitch-bend messages reach a synth.
    amy_fuzz_start(0);
    char synth[] = "i1iv6K0";
    amy_add_message(synth);
    uint8_t buf[64];
    while (size > 0) {
        size_t n = size < sizeof buf ? size : sizeof buf;
        memcpy(buf, data, n);  // the parser takes a mutable buffer
        convert_midi_bytes_to_messages(buf, n, usb);
        amy_fuzz_render(1);
        data += n; size -= n;
    }
    amy_fuzz_render(4);
    amy_fuzz_stop();
    return 0;
}
