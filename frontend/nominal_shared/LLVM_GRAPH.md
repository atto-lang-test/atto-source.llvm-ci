# Nominal native LLVM graph pipeline

The Rust `atto-llvm` and `attoc-llvm` launchers accept an independently isolated
source pipeline for nominal program graphs:

The separately locked compiler manifest enables the graph planner while the
existing scalar-only manifest remains dependency-free and offline-buildable.
Both manifests build the same production CLI implementation.

```
cargo build --locked --manifest-path nominal-compiler/Cargo.toml --bin atto-llvm
export PATH="$PWD/nominal-compiler/target/debug:$PATH"
atto-llvm --check-nominal-source-v1 /absolute/path/main.atto
atto-llvm --emit-nominal-llvm-v1 /absolute/path/main.atto -o main.ll
clang -O2 -c -x ir main.ll -o main.o
```

For diagnostic builds, append `--sanitize-address` to IR emission and compile
with Clang `-fsanitize=address`. This explicitly marks the guest LLVM
functions for address instrumentation, while the shared C/C++ runtime can
independently use address and undefined-behavior checks.

Hosted HTTP linking uses the shared native source-supervisor runtime and its
versioned root and actor descriptor ABI. Synchronous nominal sources have an
ordinary compiled `main` entry. The existing scalar Rust and C++ LLVM entrypoints
retain their separate compiler paths.

The source checker is the source-only crate described in `UPSTREAM.md`. The
nominal control-flow planner constructs verified CLIF SSA as a transitional
intermediate representation. The independent `src/nominal_llvm_ir.rs` collector
verifies each function, translates SSA operations, block arguments, checked
integer overflow, call signatures, symbol references, and stack slots to LLVM
IR. LLVM/Clang then emits the target machine code. The pipeline has no
Cranelift object writer, native ISA selection, JIT invocation, or guest machine
code dependency.

The graph planner and descriptor emission were adapted from the same exact
source revision as the typed frontend, atto-source.cranelift
`c034a9f21dd3a51699a8954995bdefad44ee18a1` (tree
`56c3131c0ce13146c442ab5270c09cd8d026d714`), updated from the initial 435a83d extraction. Their original blobs are:

| Upstream file | Git blob |
| --- | --- |
| `src/nominal_native.rs` | `1e9b1cb0691417f0ce13db7e5edc34db1e400367` |
| `src/nominal_http_native.rs` | `369d1a0301f62efd786296f9dcd2331b64ceaf82` |
| `src/nominal_http_program.rs` | `2507195489aa25fad705fcf3ca20ef193f022d94` |
| `src/nominal_cli_native.rs` | `9e8b493e3819e2c2ad9e940e7ac633eac9a388ef` |
| `src/nominal_actor_native.rs` | `187f9b7049a44aaccd8a13e22f4fe0e0ef714540` |
| `src/http_actor_native.rs` (descriptor subsection) | `d9ae06153bf6fb571ce034d94647bfabbbbc2c76` |

The LLVM collector replaces the object module, uses the graph library's own
verification, and publishes text IR through the normal compiler output staging.
Unsupported graph instructions or data relocations fail closed. A future
shared backend-neutral typed SSA layer can remove the transitional graph
library dependency without changing the source/ABI contract.
