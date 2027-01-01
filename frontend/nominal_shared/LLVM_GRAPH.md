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
`13d083d8ad50e4c3f63ba28a18a9480cc0408086` (tree
`e0cdef7844895fd69a52245baf66fd4ac3ab4fe4`), updated from the initial 435a83d extraction. Their original blobs are:

| Upstream file | Git blob |
| --- | --- |
| `src/nominal_native.rs` | `f2d1f7aef38885e73bb6593878f45009b99251a5` |
| `src/nominal_http_native.rs` | `6faed859e5862443713156550af09d6820a73620` |
| `src/nominal_http_program.rs` | `08f0164e886e3f124068631df2c8f558a1e271a4` |
| `src/nominal_cli_native.rs` | `b25f156526da91f0d049ac7e00fccc668c0971c1` |
| `src/nominal_actor_native.rs` | `a2e64f82cea3f6bc12eb7bae6247f2c785b815e3` |
| `src/nominal_actor_v2_native.rs` | `422e7da3faf9c6ee121599c72eeb57aa5704aa82` |
| `src/nominal_mail_native.rs` | `c1df27a5b493cc353c221fb7897706aa5865b639` |
| `src/nominal_nio_native.rs` | `4afeebcb8987aa9ce8bdd6a71acbedeb4747b418` |
| `src/nominal_control_native.rs` | `419f1f86f3cb1600ace65b4dfa2afd919c0c66e5` |
`606d649df8ea20cea03991806c1a23487a6425e4` (tree
`f89c7184c4980d1b4311a116c84ba8880617858d`), updated from the initial 435a83d extraction. Their original blobs are:
`ab993042752782fc1a1b7e30043570fdfa03fad5` (tree
`58e7fb55f3392c568dcf2441d593c773da6e64ac`), updated from the initial 435a83d extraction. Their original blobs are:
`d8c5d85e4cdae9e87dda937c8a7b57939ddb857a` (tree
`b5ecf5f24517ce1a66acbabb00e34f649119c5b3`), updated from the initial 435a83d extraction. Their original blobs are:

| Upstream file | Git blob |
| --- | --- |
| `src/nominal_native.rs` | `f364b6640313612c62b626604e80705793ae9c3d` |
| `src/nominal_http_native.rs` | `c7db62d86e7eeb7bfb5f7351b30d9530eb2b84a9` |
| `src/nominal_http_program.rs` | `260000fad37c376141d16b678c28a5dcf00d3a43` |
| `src/nominal_cli_native.rs` | `dd887ae83bc9faca0bb9fed67f96ed440ff62c39` |
| `src/nominal_actor_native.rs` | `a2e64f82cea3f6bc12eb7bae6247f2c785b815e3` |
| `src/nominal_actor_v2_native.rs` | `49ad5f3edff9faccc0610dfbd5a82b32d6f4efb1` |
| `src/nominal_mail_native.rs` | `fd5674d485c298e2c06e53df760d631521dd317d` |
| `src/nominal_http_program.rs` | `bade8080a193121eff7ad9c23c9d77ab05226c89` |
| `src/nominal_http_program.rs` | `b8230563f49805285395e3f49cbbd04c4b0255df` |
| `src/nominal_cli_native.rs` | `070577b99159ab9c1f0a47065f7b1318fc6e9b80` |
| `src/nominal_actor_native.rs` | `a2e64f82cea3f6bc12eb7bae6247f2c785b815e3` |
| `src/nominal_actor_v2_native.rs` | `49ad5f3edff9faccc0610dfbd5a82b32d6f4efb1` |
| `src/nominal_mail_native.rs` | `3d16fe772cb0e89592b0e374eef0fcef30ef6623` |
| `src/nominal_nio_native.rs` | `915087fb2596b67d329404a7e28b51bee652b756` |
| `src/nominal_mail_schema_native.rs` | `bad6b7941391ac0d32ae2e5cef07e74d42c01803` |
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
