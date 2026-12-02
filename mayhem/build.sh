#!/usr/bin/env bash
#
# mayhem/build.sh — build tulipcc's fuzz harnesses and the functional self-test.
#
# The harnesses are standalone (no MicroPython / SDL / ESP-IDF): they link the AMY synthesizer
# sources from the `amy` submodule (wire protocol, MIDI/sysex, WAV loading), tulip's xcc700
# small-C compilers, and tulip's vendored lodepng. Everything is compiled from the checkout; no
# network access is needed, and every run rebuilds from scratch into mayhem/build/ (gitignored).
set -euo pipefail
[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH

: "${SANITIZER_FLAGS=-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer}"
: "${DEBUG_FLAGS:=-g -gdwarf-3}"
: "${CC:=clang}" ; : "${CXX:=clang++}" ; : "${LIB_FUZZING_ENGINE:=-fsanitize=fuzzer}"
: "${MAYHEM_JOBS:=$(nproc)}"
: "${COVERAGE_FLAGS=}"
: "${SRC:=/mayhem}"
export SANITIZER_FLAGS DEBUG_FLAGS CC CXX LIB_FUZZING_ENGINE MAYHEM_JOBS COVERAGE_FLAGS

cd "$SRC"
if [ ! -f amy/src/amy.c ]; then
  echo "amy submodule is not checked out (git submodule update --init amy)" >&2
  exit 1
fi

B="$SRC/mayhem/build"
rm -rf "$B"
mkdir -p "$B/fuzz" "$B/test" "$B/bin"

AMY_SRCS="algorithms amy envelope examples parse filters oscillators pcm interp_partials custom delay
  log2_exp2 patches transfer sequencer libminiaudio-audio instrument amy_midi api midi_mappings
  cv_trigger note_output"
# AMY_HOST_MIDI: the harness is the MIDI host layer (see mayhem/harnesses/amy_fuzz_common.h).
AMY_DEFS="-DAMY_WAVETABLE -DAMY_HOST_MIDI -I$SRC/amy/src"
# AMY's fixed-point DSP (amy_fixedpoint.h SHIFTL/SHIFTR) left-shifts negative samples by design,
# and exp2_lut() shifts by more than 31 for very quiet levels: UBSan's shift checks halt on the
# simplest note message (`v0w0f440l1`), so no input could get past them. Relax only -fsanitize=shift,
# only for the AMY sources (ASan and the rest of UBSan stay on and halting).
AMY_UB_RELAX="-fno-sanitize=shift"
XCC="$SRC/tulip/shared/3rdparty/xcc700"
SHARED="$SRC/tulip/shared"

# compile_set <outdir> <cflags...>: AMY sources -> <outdir>/libamy.a, xcc700t/w and lodepng objects.
compile_set() {
  local out="$1"; shift
  local flags="$*"
  printf '%s\n' $AMY_SRCS | xargs -P "$MAYHEM_JOBS" -I{} \
    sh -c "$CC $flags ${AMY_RELAX:-} $AMY_DEFS -c '$SRC/amy/src/{}.c' -o '$out/{}.o'"
  ar rcs "$out/libamy.a" $(for s in $AMY_SRCS; do echo "$out/$s.o"; done)
  $CC $flags -c "$XCC/xcc700t.c" -o "$out/xcc700t.o"
  $CC $flags -c "$XCC/xcc700w.c" -o "$out/xcc700w.o"
  # tulip's lodepng.c includes polyfills.h (MicroPython HAL + amy.h). Pre-define that header's
  # include guard so it is skipped, and force-include a shim with only the allocation hooks.
  $CC $flags -DPOLYFILLS_H -include "$SRC/mayhem/harnesses/shim/lodepng_host.h" -I"$SHARED" -c "$SHARED/lodepng.c" -o "$out/lodepng.o"
}

# 1) Sanitized + instrumented build of the fuzzed code, then each harness twice
#    (libFuzzer binary, and a -standalone run-once reproducer).
FUZZ_CFLAGS="-O1 $SANITIZER_FLAGS $DEBUG_FLAGS -fsanitize=fuzzer-no-link"
AMY_RELAX="$AMY_UB_RELAX" compile_set "$B/fuzz" $FUZZ_CFLAGS
$CC $SANITIZER_FLAGS $DEBUG_FLAGS -c "$SRC/mayhem/lsan_off.c" -o "$B/fuzz/lsan_off.o"
$CC $SANITIZER_FLAGS $DEBUG_FLAGS -c "$STANDALONE_FUZZ_MAIN" -o "$B/fuzz/standalone_main.o"

link_harness() {  # link_harness <name> <objects/libs...>
  local name="$1"; shift
  $CC $FUZZ_CFLAGS $AMY_DEFS -I"$XCC" -I"$SHARED" -c "$SRC/mayhem/harnesses/$name.c" -o "$B/fuzz/$name.o"
  $CC $SANITIZER_FLAGS $DEBUG_FLAGS $LIB_FUZZING_ENGINE "$B/fuzz/$name.o" "$@" "$B/fuzz/lsan_off.o" \
    -lm -lpthread -ldl -o "$B/bin/$name"
  $CC $SANITIZER_FLAGS $DEBUG_FLAGS "$B/fuzz/standalone_main.o" "$B/fuzz/$name.o" "$@" "$B/fuzz/lsan_off.o" \
    -lm -lpthread -ldl -o "$B/bin/$name-standalone"
}
link_harness fuzz_amy_message "$B/fuzz/libamy.a"
link_harness fuzz_amy_midi    "$B/fuzz/libamy.a"
link_harness fuzz_amy_wav     "$B/fuzz/libamy.a"
link_harness fuzz_xcc700t     "$B/fuzz/xcc700t.o"
link_harness fuzz_xcc700w     "$B/fuzz/xcc700w.o"
link_harness fuzz_lodepng     "$B/fuzz/lodepng.o"

# 2) Functional self-test with normal flags (no sanitizers), run by mayhem/test.sh.
TEST_CFLAGS="-O2 $COVERAGE_FLAGS"
compile_set "$B/test" $TEST_CFLAGS
$CC $TEST_CFLAGS $AMY_DEFS -I"$XCC" -I"$SHARED" "$SRC/mayhem/selftest.c" \
  "$B/test/libamy.a" "$B/test/xcc700t.o" "$B/test/xcc700w.o" "$B/test/lodepng.o" \
  -lm -lpthread -ldl -o "$B/bin/tulipcc_selftest"

ls -l "$B/bin"
