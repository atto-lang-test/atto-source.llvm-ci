#!/bin/sh
# Use a unique database per test, but a fresh process for every operation.
set -eu
test "$#" -eq 3 || exit 64
for path in "$@"; do case "$path" in /*) ;; *) exit 64 ;; esac; done
frontend=$1
manager=$2
abi=$3
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
umask 077
tmp=$(mktemp -d)
tmp=$(CDPATH= cd -- "$tmp" && pwd)
trap 'rm -rf "$tmp"' EXIT
mkdir "$tmp/store" "$tmp/db"
manifest=$tmp/.atto.pkg.toml
source=$tmp/main.atto
image=$abi/build/archive_store.so
helper=$abi/build/pinned
test -f "$image"
hash=$(sha256sum "$image" | cut -d' ' -f1)
cat > "$manifest" <<END
schema_version="1"
[project]
name="archive_store_demo"
version="1"
root="."
[entrypoints]
main="main.atto"
[native]
archive_store="$hash"
END
driver=${ATTO_LLVM_DRIVER:-$tmp/driver}
if test -z "${ATTO_LLVM_DRIVER:-}"; then
    "${CXX:-c++}" -std=c++17 -Wall -Wextra -Werror -I"$here/../src/main/cpp" "$here/driver-test.cpp" -o "$driver"
fi
make_source() {
    printf 'import store from "native:archive_store";\npub fnc main(): int { return store.%s(%s, %s); }\n' "$1" "$2" "$3" > "$source"
}
compile_guest() {
    "$driver" --native-dep-v1 regular archive_store "$1" "$hash" "$source" > "$tmp/main.ll"
    node "$here/emit.mjs" "$frontend" "$source" regular archive_store "$1" "$hash" > "$tmp/reference.ll"
    cmp "$tmp/reference.ll" "$tmp/main.ll"
    "${LLC:-llc}" -filetype=obj -relocation-model=pic -o "$tmp/main.o" "$tmp/main.ll"
    "${CC:-cc}" -std=c17 -Wall -Wextra -Werror "$here/launch.c" "$tmp/main.o" -o "$tmp/main"
}
guest() (
    cd "$tmp/db"
    exec "$tmp/main" "$1" archive_store "$2" "$3" "$manager" "$manifest" "$helper" "$tmp/store"
)
node_guest() (
    cd "$tmp/db"
    exec node --input-type=module - "$here/read-source.mjs" "$frontend" "$manager" "$helper" "$tmp/store" "$manifest" "$hash" "$1" <<'JS'
import {dirname,join} from 'node:path';
import {pathToFileURL} from 'node:url';
const [reader,frontend,manager,helper,store,manifest,digest,symbol] = process.argv.slice(2);
const {compileNativeNodeMain} = await import(new URL('./native-host.node.mjs',pathToFileURL(frontend)));
const {readSource} = await import(pathToFileURL(reader));
const guest = compileNativeNodeMain(readSource(join(dirname(manifest),'main.atto')),{
  mode:'project',profile:'regular',package:'archive_store',symbol,signature:'i64,i64->i64',
  manager,helper,store,manifest,digest,workDir:process.cwd()
});
console.log(String(await guest.main()));
JS
)
reject() {
    expected=$1
    shift
    status=0
    "$@" > "$tmp/out" 2> "$tmp/err" || status=$?
    test "$status" = "$expected" && test ! -s "$tmp/out" || {
        cat "$tmp/err" >&2
        echo "expected status $expected with empty stdout, got $status" >&2
        exit 1
    }
}
make_source append_blocking 4096 3
"$manager" "$manifest" --profile regular --allow-native archive_store "$hash" --host "$helper" "$tmp/store" install "$image"
compile_guest append_blocking
reject 1 guest tenant append_blocking "$hash"
reject 1 guest regular verify_blocking "$hash"
reject 1 guest regular append_blocking "${hash}0"
cp "$manifest" "$tmp/declared"
sed -i '/^\[native\]/,$d' "$manifest"
reject 2 guest regular append_blocking "$hash"
reject 1 node_guest append_blocking
grep -q 'E_NATIVE_EXIT 2' "$tmp/err"
mv "$tmp/declared" "$manifest"
test ! -e "$tmp/db/events.db"

row1=$(guest regular append_blocking "$hash")
test "$row1" = 1
test -s "$tmp/db/events.db"
make_source verify_blocking "$row1" 4096
test "$(node_guest verify_blocking)" = 4096
make_source append_blocking 8193 5
row2=$(node_guest append_blocking)
test "$row2" = 2
make_source verify_blocking "$row2" 8193
compile_guest verify_blocking
test "$(guest regular verify_blocking "$hash")" = 8193
make_source verify_blocking "$row1" 8193
compile_guest verify_blocking
reject 6 guest regular verify_blocking "$hash"
make_source verify_blocking "$row1" 4096
test "$(node_guest verify_blocking)" = 4096
echo 'Persistent archive: LLVM wrote row 1, Node wrote row 2, fresh readers verified both. Grants and wrong length rejected.'

# Optional independent Linux x86-64 Forge emitter. Only the launch ABI is shared.
if test -n "${ATTO_FORGE_DRIVER:-}"; then
    forge_build() {
        "$ATTO_FORGE_DRIVER" --native-dep-v1 regular archive_store "$1" "$hash" "$source" > "$tmp/forge.s"
        "${CC:-cc}" -std=c17 -Wall -Wextra -Werror "$here/launch.c" "$tmp/forge.s" -o "$tmp/main"
    }
    reject 1 "$ATTO_FORGE_DRIVER" --native-dep-v1 tenant archive_store verify_blocking "$hash" "$source"
    forge_build verify_blocking
    test "$(guest regular verify_blocking "$hash")" = 4096
    make_source verify_blocking "$row2" 8193
    forge_build verify_blocking
    test "$(guest regular verify_blocking "$hash")" = 8193
    make_source append_blocking 16385 2
    forge_build append_blocking
    reject 1 guest tenant append_blocking "$hash"
    row3=$(guest regular append_blocking "$hash")
    test "$row3" = 3
    make_source verify_blocking "$row3" 16385
    compile_guest verify_blocking
    test "$(guest regular verify_blocking "$hash")" = 16385
    test "$(node_guest verify_blocking)" = 16385
    echo 'Forge verified LLVM and Node rows. LLVM and Node verified the Forge row.'
fi
