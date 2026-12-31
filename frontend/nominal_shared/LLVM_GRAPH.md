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
`992a96eaab20620995ee678a19e3f2a2d8c5988a` (tree
`a5d4277fe929bb748210819dee9ad04a22a7ccee`), updated from the initial 435a83d extraction. Their original blobs are:

| Upstream file | Git blob |
| --- | --- |
| `src/nominal_native.rs` | `635e14e24f0dd342214bb620ea3bff6475dd23d7` |
| `src/nominal_http_native.rs` | `c7db62d86e7eeb7bfb5f7351b30d9530eb2b84a9` |
| `src/nominal_http_program.rs` | `f34ae126febf8980bbcccd62a738a5762053160e` |
| `src/nominal_cli_native.rs` | `6dd02a2895d3282d50b3479ca1f8908dab6d17d0` |
| `src/nominal_actor_native.rs` | `6e5e11086c050d9ec1c418bb213cd98a22832234` |
| `src/nominal_actor_v2_native.rs` | `a575f0b0470d1966a7499b4a6a8bdc8bd2dc83fc` |
| `src/nominal_nio_native.rs` | `915087fb2596b67d329404a7e28b51bee652b756` |
| `src/http_actor_native.rs` (descriptor subsection) | `d9ae06153bf6fb571ce034d94647bfabbbbc2c76` |

`upstream-delta/` records every local difference in the copied files, and
`tools/check_upstream_delta.py` (CTest `native_nominal_upstream_delta`) fails
on any other difference. `frontend/mod.rs`, `functional_pipelines.rs`, `lib.rs`
and `src/nominal_http_descriptor.rs` are assembled from excerpts and are not
covered by that check.

The LLVM collector replaces the object module, uses the graph library's own
verification, and publishes text IR through the normal compiler output staging.
Unsupported graph instructions or data relocations fail closed. A future
shared backend-neutral typed SSA layer can remove the transitional graph
library dependency without changing the source/ABI contract.
