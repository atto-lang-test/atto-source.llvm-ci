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
`ed414c797ccaf88481c81065b90224e008ce5d92` (tree
`264c5a171eee2108dfd79877007936366a98e0b3`), updated from the initial 435a83d extraction. Their original blobs are:

| Upstream file | Git blob |
| --- | --- |
| `src/nominal_native.rs` | `3f44d8a57d98e06bde91f03bbf3a14f55756a164` |
| `src/nominal_http_native.rs` | `369d1a0301f62efd786296f9dcd2331b64ceaf82` |
| `src/nominal_http_program.rs` | `e76f3da5fd1b94fc5139265b42f97392a49a8fdb` |
| `src/nominal_cli_native.rs` | `d89c016a41c6cd7c0a1a22d6ac3e19f70bbc07a7` |
| `src/http_actor_native.rs` (descriptor subsection) | `d9ae06153bf6fb571ce034d94647bfabbbbc2c76` |

The LLVM collector replaces the object module, uses the graph library's own
verification, and publishes text IR through the normal compiler output staging.
Unsupported graph instructions or data relocations fail closed. A future
shared backend-neutral typed SSA layer can remove the transitional graph
library dependency without changing the source/ABI contract.
