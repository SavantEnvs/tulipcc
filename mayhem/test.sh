#!/usr/bin/env bash
#
# mayhem/test.sh — run the known-answer self-test that mayhem/build.sh built (normal flags):
# AMY renders a 440 Hz sine from a wire message and goes silent on note-off, MIDI note-on plays and a
# sysex-wrapped wire message yields 220 Hz, a WAV file preset plays at the right pitch, xcc700t/xcc700w emit an Xtensa ELF / a wasm module and reject a syntax error,
# and lodepng round-trips an RGBA image and rejects a bad CRC. Counts come from its PASS/FAIL lines.
set -uo pipefail
[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH
: "${SRC:=/mayhem}"
cd "$SRC"

emit_ctrf() {
  local tool="$1" passed="$2" failed="$3" skipped="${4:-0}" pending="${5:-0}" other="${6:-0}"
  local tests=$(( passed + failed + skipped + pending + other ))
  cat > "${CTRF_REPORT:-$SRC/ctrf-report.json}" <<JSON
{
  "results": {
    "tool": { "name": "$tool" },
    "summary": {
      "tests": $tests,
      "passed": $passed,
      "failed": $failed,
      "pending": $pending,
      "skipped": $skipped,
      "other": $other
    }
  }
}
JSON
  printf 'CTRF {"results":{"tool":{"name":"%s"},"summary":{"tests":%d,"passed":%d,"failed":%d,"pending":%d,"skipped":%d,"other":%d}}}\n' \
    "$tool" "$tests" "$passed" "$failed" "$pending" "$skipped" "$other"
  [ "$failed" -eq 0 ]
}

EXPECTED=16   # number of CHECKs in mayhem/selftest.c
BIN="$SRC/mayhem/build/bin/tulipcc_selftest"
if [ ! -x "$BIN" ]; then
  echo "missing $BIN — run mayhem/build.sh first" >&2
  emit_ctrf "tulipcc-selftest" 0 "$EXPECTED"
  exit 1
fi

out="$(timeout 300 "$BIN" 2>/dev/null)"; rc=$?
echo "$out"
passed=$(grep -c '^PASS ' <<<"$out" || true)
failed=$(grep -c '^FAIL ' <<<"$out" || true)
# A check that never reported (crash, early exit) counts as failed.
missing=$(( EXPECTED - passed - failed ))
[ "$missing" -gt 0 ] && failed=$(( failed + missing ))
[ "$rc" -ne 0 ] && [ "$failed" -eq 0 ] && failed=1
emit_ctrf "tulipcc-selftest" "$passed" "$failed"
