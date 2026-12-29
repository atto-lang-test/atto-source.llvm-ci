#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
d=$(mktemp -d)
trap 'rm -rf "$d"' EXIT
flags="-Wall -Wextra -Werror -O2 -fsanitize=undefined -fno-sanitize-recover=all"
g++ -std=c++17 $flags experiments/rir1.cpp -o "$d/emit"
for row in a00 w11 x23x z12 s40; do
  if printf 'RIR1\n%s\n' "$row" | "$d/emit" > "$d/bad"; then exit 1; fi
  test ! -s "$d/bad"
done
printf 'RIR1\na01\ns20\nx32\nw03\n' | "$d/emit" > "$d/step.c"
gcc -std=c11 $flags -c "$d/step.c" -o "$d/step.o"
g++ -std=c++17 $flags -Isrc/main/cpp tests/rir1.cpp "$d/step.o" -o "$d/test"
"$d/test"
