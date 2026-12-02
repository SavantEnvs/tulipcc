// AMY ASCII wire protocol: the messages AMYboard receives over I2C/UART/sysex and Tulip's amy.send().
#include "amy_fuzz_common.h"

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
    amy_fuzz_start(0);
    amy_fuzz_send_lines(data, size);
    amy_fuzz_render(4);
    amy_fuzz_stop();
    return 0;
}
