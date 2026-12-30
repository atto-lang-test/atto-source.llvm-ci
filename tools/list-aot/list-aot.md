# Bounded list AOT driver

This Linux x86-64 profile uses the strict Java frontend and LLVM IR emitter
from atto-lang/atto-source.java#3983 at
`6fadb16876026581b2587e10010f82adee63fbec`. Use that checkout as JAVA_TREE.
It is a separate build command. The default C++ parser and the frozen
Rust frontend are unchanged.

Install JDK 21, Python 3, the LLVM 19 shared library and a system cc linker.
Build the compiler classes from the pinned checkout, then compile a guest.

```sh
classes=$(mktemp -d)
(
    cd "$JAVA_TREE"
    sed 's|^|src/main/java/dev/oreslang/|' ci/list-aot/sources.txt >"$classes/sources"
    javac --enable-preview -source 21 -d "$classes" @"$classes/sources"
)
python3 tools/list-aot/build_list_aot.py --compiler-classes "$classes" \
    "$JAVA_TREE/ci/list-aot/cases/pairs.atto" ./pairs
bash tools/list-aot/test_list_aot.sh "$classes" "$JAVA_TREE/ci/list-aot/cases"
```

The compiler accepts only the bounded, pure List<int> profile documented
in the Java checkout at ci/list-aot/README.md. Run trusted compiler classes.
The driver creates fresh IR, verifies it, emits a position-independent
object and links a native executable. It refuses to replace an existing
output. Java and Python are build tools only. The executable needs libc.
The test checks ordering with a reversed oracle, diagnostics without
artifacts, and execution from a temporary directory with an empty environment.
