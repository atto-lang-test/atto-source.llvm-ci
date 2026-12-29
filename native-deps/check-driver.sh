#!/bin/sh
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
hash=$(printf '%064d' 0)
"${CXX:-c++}" -std=c++17 -Wall -Wextra -Werror -I"$here/../src/main/cpp" "$here/driver-test.cpp" -o "$tmp/driver"
driver=${ATTO_LLVM_DRIVER:-$tmp/driver}
compile() {
    "$driver" --native-dep-v1 regular archive "$1" "$hash" "$tmp/main.atto"
}
deny() {
    if compile "$1" > "$tmp/rejected.ll" 2>/dev/null; then exit 1; fi
    test ! -s "$tmp/rejected.ll"
}
for symbol in unsafe try_publish; do
    sed "s/roundtrip_blocking/$symbol/" "$here/archive.atto" > "$tmp/main.atto"
    deny "$symbol"
done
for args in '1, 2, 3' '1__0, 1' '-9223372036854775809, 0' '42, true'; do
    sed "s/4096, 3/$args/" "$here/archive.atto" > "$tmp/main.atto"
    deny roundtrip_blocking
done
echo '// oreslang:checked-i64' > "$tmp/main.atto"
cat "$here/archive.atto" >> "$tmp/main.atto"
deny roundtrip_blocking
echo '// mention oreslang:checked-i64' > "$tmp/main.atto"
sed 's/4096, 3/4_096, -3/' "$here/archive.atto" >> "$tmp/main.atto"
compile roundtrip_blocking > "$tmp/main.ll"
grep -q 'i64 4096, i64 -3)' "$tmp/main.ll"
