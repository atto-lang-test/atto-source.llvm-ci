#!/bin/sh
# Inputs are trusted absolute paths to the JS frontend, manager, ABI checkout.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
frontend=$1
manager=$2
abi=$3
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
mkdir -m700 "$tmp/store"
manifest=$tmp/.atto.pkg.toml
image=$abi/build/archive.so
helper=$abi/build/pinned
hash=$(sha256sum "$image" | cut -d' ' -f1)
cp "$here/archive.atto" "$tmp/main.atto"
cat > "$manifest" <<END
schema_version="1"
[project]
name="archive_demo"
version="1"
root="."
[entrypoints]
main="main.atto"
[native]
archive="$hash"
END
reject() {
    expected=$1
    shift
    status=0
    "$@" >"$tmp/out" 2>"$tmp/err" || status=$?
    test "$status" = "$expected" && test ! -s "$tmp/out" || {
        cat "$tmp/err" >&2
        echo "expected $expected with empty stdout, got $status" >&2
        exit 1
    }
}
emit() {
    node "$here/emit.mjs" "$frontend" "$tmp/main.atto" "$1" archive roundtrip_blocking "$hash"
}
reject 1 emit tenant
grep -q E_NATIVE_DENIED "$tmp/err"
reject 2 "$manager" "$manifest" --profile tenant
reject 2 "$manager" "$manifest" --profile tenant --allow-native archive "$hash" --host "$helper" "$tmp/store" install "$image"
test ! -e "$tmp/store/$hash"
"$manager" "$manifest" --profile regular --allow-native archive "$hash" --host "$helper" "$tmp/store" install "$image"
build_guest() {
    emit regular > "$tmp/main.ll"
    "${LLC:-llc}" -filetype=obj -relocation-model=pic -o "$tmp/main.o" "$tmp/main.ll"
    "${CC:-cc}" -std=c17 -Wall -Wextra -Werror "$here/launch.c" "$tmp/main.o" -o "$tmp/main"
}
build_guest
guest() {
    "$tmp/main" "$1" archive "$2" "$3" "$manager" "$manifest" "$helper" "$tmp/store"
}
reject 1 guest tenant roundtrip_blocking "$hash"
reject 1 guest regular wrong_symbol "$hash"
reject 1 guest regular roundtrip_blocking "${hash}0"
compare() {
    result=$(guest regular roundtrip_blocking "$hash")
    reference=$(node "$here/node-reference.mjs" "$frontend" "$manager" "$helper" "$tmp/store" "$manifest" "$hash")
    test "$result" = "$1" && test "$reference" = "$1" || exit 1
    echo "Node and LLVM AOT verified $1 bytes"
}
compare 4096
sed 's/4096, 3/8193, 5/' "$here/archive.atto" > "$tmp/main.atto"
build_guest
compare 8193
sed 's/4096, 3/1048577, 3/' "$here/archive.atto" > "$tmp/main.atto"
build_guest
reject 6 guest regular roundtrip_blocking "$hash"
cp "$here/archive.atto" "$tmp/main.atto"
build_guest
cp "$manifest" "$tmp/valid"
sed -i '/^\[native\]/,$d' "$manifest"
reject 2 guest regular roundtrip_blocking "$hash"
mv "$tmp/valid" "$manifest"
printf tampered > "$tmp/store/$hash"
reject 64 guest regular roundtrip_blocking "$hash"
grep -q 'digest mismatch' "$tmp/err"
echo "Tenant, symbol, digest, bounds, revocation and tamper checks passed."
