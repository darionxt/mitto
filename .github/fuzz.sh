#!/usr/bin/env bash
# Runs fuzz targets for FUZZ_SECONDS each, one per core at a time, and fails when one of them does:
#
#     fuzz.sh TARGET...
#
# A target is one process that uses one core, so side by side each gets through as much as it would by itself. A target's
# output comes whole, once it has ended.
set -euo pipefail

fuzz() {
  local target="$1" status=0
  mkdir "$RUNNER_TEMP/corpus-$target"
  "$RUNNER_TEMP/native-core/${target}_fuzzer" \
    -max_total_time="$FUZZ_SECONDS" \
    -dict="native/test/${target}_fuzzer.dict" \
    -artifact_prefix="$RUNNER_TEMP/crashes/$target-" \
    "$RUNNER_TEMP/corpus-$target" "native/test/${target}_corpus" > "$RUNNER_TEMP/fuzz-$target.log" 2>&1 || status=$?
  # One echo, so that no other target's output comes in between.
  echo "::group::$target ended with $status
$(cat "$RUNNER_TEMP/fuzz-$target.log")
::endgroup::"
  [ "$status" = 0 ] || echo "::error::The fuzz target $target failed"
  return "$status"
}

export -f fuzz
mkdir "$RUNNER_TEMP/crashes"
# xargs ends with an error when any target failed, after it has run them all.
printf '%s\n' "$@" | xargs -n 1 -P "$(nproc)" bash -c 'fuzz "$1" || exit 1' _
