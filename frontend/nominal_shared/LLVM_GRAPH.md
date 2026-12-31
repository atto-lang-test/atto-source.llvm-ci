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
`4ad123b53597c099221f0ba7e3aade4e1492f3ad` (tree
`b66498344551f17c9caf44f5b948c82d7e9b73f0`), updated from the initial 435a83d extraction. Their original blobs are:

| Upstream file | Git blob |
| --- | --- |
| `src/nominal_native.rs` | `5c8a42ca7c5319acb8e8765d6092200969018095` |
| `src/nominal_http_native.rs` | `6faed859e5862443713156550af09d6820a73620` |
| `src/nominal_http_program.rs` | `a382d686465cdfa204cc2711ddd51bce5f87e4b5` |
| `src/nominal_cli_native.rs` | `079dc01cde8cf572e4d3ed54513909bb374f0351` |
| `src/nominal_actor_native.rs` | `a2e64f82cea3f6bc12eb7bae6247f2c785b815e3` |
| `src/nominal_actor_v2_native.rs` | `a67ab592beac44eaf74121854def7f7ccf577c1a` |
| `src/nominal_mail_native.rs` | `80cdfa5b1ef376c5d8ecbe3d2aa29dc0fd79d44a` |
| `src/nominal_nio_native.rs` | `4afeebcb8987aa9ce8bdd6a71acbedeb4747b418` |
| `src/nominal_control_native.rs` | `467d1c52c318cae84b818f2bf432bbf851b37213` |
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
