# Bounded list AOT driver

The independent C++17 frontend emits LLVM IR for a pure subset of Atto.
It needs no Java installation. Use Linux x86-64 with the LLVM 19 shared
library, Python 3 and a system cc linker. These are separate build commands.
The default C++ compiler and frozen Rust frontend are unchanged.

```sh
g++ -std=c++17 -O2 -Wall -Wextra -Werror tools/list-aot/list_frontend.cpp -o list_frontend
python3 tools/list-aot/build_list_aot.py --frontend ./list_frontend input.atto ./products
bash tools/list-aot/test_syntax.sh ./list_frontend
```

The input below must exit 42.

```atto
pub fnc main(): int {
    val List<int> xs = [3, 1];
    val List<int> ys = [2, 1];
    val List<int> products = list!
        for x in xs,
        for y in ys,
        when x > y,
        -> x * y;
    val List<int> expected = [6, 3];
    return if products eq expected then 42 else 1 fi;
}
```

The profile models one public main, explicit val int and List<int> locals,
list literals, ordered generators, Boolean guards, projections and a final
exit code or conditional choice of two exit codes. It requires conservative
signed 32-bit arithmetic bounds, at most 8192 static element slots and
65536 generator visits, including dependent inner sources. This is a
restricted ASCII grammar with decimal integers and line comments. It does
not support general calls, borrowed elements, effectful sources, arbitrary
iterators or suspension. The driver verifies IR before emitting and linking
a position-independent executable. It refuses to replace existing output.

## Differential checks

Use the shared cases from atto-lang/atto-source.java#3983 at
`4f27b6670f2ed2d5cc07e67b71e84b6219358eed` as JAVA_TREE.
The first test uses only data from that checkout. The optional second path
uses the Java frontend with JDK 21 to generate LLVM IR for comparison.

```sh
bash tools/list-aot/test_list_aot.sh --frontend ./list_frontend "$JAVA_TREE/ci/list-aot/cases"
classes=$(mktemp -d)
(
    cd "$JAVA_TREE"
    sed 's|^|src/main/java/dev/oreslang/|' ci/list-aot/sources.txt >"$classes/sources"
    javac --enable-preview -source 21 -d "$classes" @"$classes/sources"
)
bash tools/list-aot/test_list_aot.sh "$classes" "$JAVA_TREE/ci/list-aot/cases"
```
