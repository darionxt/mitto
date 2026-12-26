#!/usr/bin/env bash
# Runs fuzz targets for FUZZ_SECONDS each, one per core at a time:
#
#     fuzz.sh TARGET:LEAST...
#
# It fails when a target does, and when one gets through fewer than LEAST inputs a second. A target that has become slow
# still ends without an error, though it hardly tries anything. FUZZ_FLAGS holds flags for all of them, if any.
#
# A runner's four cores are two with two threads each, so side by side a target gets through half to four fifths of what
# it does by itself, and four of them through at least twice as much in all.
set -euo pipefail

fuzz() {
  local target="${1%:*}" least="${1#*:}" status=0 inputs seconds rate=0
  local log="$RUNNER_TEMP/fuzz-$target.log"
  mkdir "$RUNNER_TEMP/corpus-$target"
  # shellcheck disable=SC2086 # Each word of FUZZ_FLAGS is a flag.
  "$RUNNER_TEMP/native-core/${target}_fuzzer" \
    -max_total_time="$FUZZ_SECONDS" \
    -dict="native/test/${target}_fuzzer.dict" \
    -artifact_prefix="$RUNNER_TEMP/crashes/$target-" \
    ${FUZZ_FLAGS:-} \
    "$RUNNER_TEMP/corpus-$target" "native/test/${target}_corpus" > "$log" 2>&1 || status=$?
  # libFuzzer's last line is "Done 5636 runs in 61 second(s)", unless the target failed.
  if read -r inputs seconds < <(sed -nE 's/^Done ([0-9]+) runs in ([0-9]+) second.*/\1 \2/p' "$log"); then
    rate=$((inputs / seconds))
  fi
  # One target at a time, as the outputs of two that end together would run into each other.
  {
    flock 9
    echo "::group::$target ended with $status, after $rate inputs a second"
    cat "$log"
    echo "::endgroup::"
    if [ "$status" != 0 ]; then
      echo "::error::The fuzz target $target failed"
      # A leak that shows only as the process ends names no input, so the inputs that found something new are kept too.
      tar -czf "$RUNNER_TEMP/crashes/$target-corpus.tar.gz" -C "$RUNNER_TEMP" "corpus-$target"
    elif [ "$rate" -lt "$least" ]; then
      echo "::error::The fuzz target $target got through $rate inputs a second, and should through $least or more"
      status=1
    fi
  } 9> "$RUNNER_TEMP/fuzz-output.lock"
  return "$status"
}

for argument in "$@"; do
  if ! [[ "$argument" =~ ^[a-z0-9_]+:[0-9]+$ ]]; then
    echo "::error::$argument does not name a fuzz target and its least inputs a second, as in xslt:100"
    exit 1
  fi
done

export -f fuzz
mkdir "$RUNNER_TEMP/crashes"
# xargs ends with an error when any target failed, after it has run them all.
printf '%s\n' "$@" | xargs -n 1 -P "$(nproc)" bash -c 'fuzz "$1" || exit 1' _
