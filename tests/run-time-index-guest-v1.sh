#!/usr/bin/env bash
set -euo pipefail
test "$(git hash-object --no-filters tests/fixtures/time-index-guest-v1/kernels.atto)" = "20793e0b028e2d50d7f87ba674346528797789be"
test "$(git hash-object --no-filters tests/fixtures/time-index-guest-v1/main-suffix.atto)" = "206748fe719de54842a9e84b84a157a8b9daf9c5"
work="$(mktemp -d)"
trap 'rm -rf -- "$work"' EXIT
cat tests/fixtures/time-index-guest-v1/kernels.atto tests/fixtures/time-index-guest-v1/main-suffix.atto > "$work/guest.atto"
cmake -S . -B "$work/build" -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
cmake --build "$work/build" --parallel 2 --target oreslang-llvmc
"$work/build/oreslang-llvmc" "$work/guest.atto" > "$work/guest.ll"
test -s "$work/guest.ll"
for opt in 0 2; do
  clang -O"$opt" -Wno-override-module -x ir "$work/guest.ll" -o "$work/guest-$opt"
  rc=0; timeout 20 "$work/guest-$opt" || rc=$?
  test "$rc" = 42
done
echo 'ATTO_TIME_INDEX_GUEST_PASS cases=32 backend=llvm-native-O0-O2'
