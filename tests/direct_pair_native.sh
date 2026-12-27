#!/bin/sh
set -eu
compiler=$1
llc=$2
src=$(dirname "$0")/direct_pair_native.atto
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
cd_target=x86_64-unknown-linux-gnu
emit() { "$compiler" --experimental-byval-ir-v1 "$cd_target" "$1"; }
negative() {
    sed "$1" "$src" > "$tmp/bad.atto"
    status=0
    emit "$tmp/bad.atto" > "$tmp/bad.ll" 2> "$tmp/err" || status=$?
    if [ "$status" != 2 ] || [ -s "$tmp/bad.ll" ] || ! grep -Fq "$2" "$tmp/err"; then
        echo "Unexpected result for $1" >&2
        cat "$tmp/err" >&2
        exit 1
    fi
}
emit "$src" > "$tmp/read.ll"
grep -Fq '@atto_pair_read_x(i64 %x, i64 %y)' "$tmp/read.ll"
grep -Fq 'ptr byval(%Pair) align 8 %p' "$tmp/read.ll"
sed 's/rebind byval borrow!/byval/' "$src" > "$tmp/plain.atto"
emit "$tmp/plain.atto" > "$tmp/plain.ll"
cmp "$tmp/read.ll" "$tmp/plain.ll"
negative 's/u64 y;/u64 x;/' E_BYVAL_LAYOUT
negative 's/byval Point/byval mut Point/' E_BYVAL_MODE
negative 's/byval Point/byval mut! Point/' E_BYVAL_MODE
negative 's/byval Point/byval byval Point/' E_BYVAL_MODE
negative 's/byval Point/byval take! Point/' E_BYVAL_MODE
negative 's/byval Point/byval Other/' E_BYVAL_LAYOUT
negative 's/borrow!/borrow !/' E_BYVAL_BORROW
negative 's/return p.y/return a.y/' E_BYVAL_ORIGIN
negative 's/return p.y/return p.z/' E_BYVAL_FIELD
negative 's/return p.x/set p.x += 1; return p.x/' E_BYVAL_ACCESS
negative 's/u64 b,/u64 a,/' E_BYVAL_PREFIX
negative 's/read_y/read_x/' E_BYVAL_SYMBOL
negative 's/return p.y/return "p".y/' E_BYVAL_TOKEN
negative 's/u64 e,/u64 e, u64 f, u64 g, u64 h, u64 i, u64 j,/' E_BYVAL_PREFIX
negative 's/byval Point/byref Point/' "expected 'byval'"
cat > "$tmp/peer.c" <<'C'
#include <stdint.h>
#include <stddef.h>
typedef uint64_t U;
typedef struct { U x,y; } Point;
_Static_assert(sizeof(Point)==16 && offsetof(Point,y)==8 && _Alignof(Point)==8, "layout");
extern U atto_pair_read_x(Point);
extern U atto_pair_read_y(U,U,U,U,U,Point);
int main(void) {
    Point p={0x1234567876543210ULL,0xfedcba9876543210ULL};
    for (unsigned i=0;i<256;i++) {
        if (atto_pair_read_x(p)!=p.x || atto_pair_read_y(1,2,3,4,5,p)!=p.y) return 1;
        p.x=p.x*17+3;
        p.y=p.y*31+7;
    }
    return 0;
}
C
# Exercise every supported prefix with both fields through the compiler.
# The C peer uses its own platform classification, independently of Plan.
echo 'define struct Pair as u64 lo; u64 hi; end' > "$tmp/grid.atto"
cat > "$tmp/grid.c" <<'C'
#include <stdint.h>
typedef uint64_t U;
typedef struct { U lo,hi; } Pair;
C
types='' values='' prefix=''
for n in 0 1 2 3 4 5 6 7 8 9; do
    for field in lo hi; do
        fn=pick_${field}_$n
        echo "fnc $fn(${prefix}byval Pair pair): u64 { return pair.$field; }" >> "$tmp/grid.atto"
        echo "extern U atto_pair_$fn(${types}Pair);" >> "$tmp/grid.c"
        echo "static int $fn(Pair p) { return atto_pair_$fn(${values}p) != p.$field; }" >> "$tmp/grid.c"
    done
    types="${types}U, "
    values="${values}$((n+1)), "
    prefix="${prefix}u64 pre$n, "
done
echo 'int main(void) { Pair p = {0x8123456789abcdefULL,0xfedcba9876543210ULL};' >> "$tmp/grid.c"
for n in 0 1 2 3 4 5 6 7 8 9; do
    echo "if (pick_lo_$n(p) || pick_hi_$n(p)) return $((n+1));" >> "$tmp/grid.c"
done
echo 'return 0;}' >> "$tmp/grid.c"
emit "$tmp/grid.atto" > "$tmp/grid.ll"
[ "$(grep -c '^define i64 @atto_pair_' "$tmp/grid.ll")" = 20 ]
[ "$(grep -c 'ptr byval(%Pair)' "$tmp/grid.ll")" = 10 ]
for opt in 0 2; do
    "$llc" -O"$opt" "$tmp/grid.ll" -filetype=obj -relocation-model=pic -o "$tmp/grid.o"
    "${CC:-cc}" -std=c11 -O"$opt" -fno-lto "$tmp/grid.c" "$tmp/grid.o" -o "$tmp/grid"
    "$tmp/grid"
    "$llc" -O"$opt" "$tmp/read.ll" -filetype=obj -relocation-model=pic -o "$tmp/read.o"
    "${CC:-cc}" -std=c11 -O"$opt" -fno-lto "$tmp/peer.c" "$tmp/read.o" -o "$tmp/peer"
    "$tmp/peer"
done
echo 'PASS direct pair: 15 rejects, equivalent IR, 1064 native calls'
