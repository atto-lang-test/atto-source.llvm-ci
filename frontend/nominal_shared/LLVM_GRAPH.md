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
`69fbf37c365d4dc1e719214cd27a2ea4f071338f` (tree
`8798a3bad2d430c520f6d5a1e6839c9fc5692c41`), updated from the initial 435a83d extraction. Their original blobs are:

| Upstream file | Git blob |
| --- | --- |
| `src/nominal_native.rs` | `f97bca5168d73ae3be8d591666d47b6c6f2bdea6` |
| `src/nominal_http_native.rs` | `6faed859e5862443713156550af09d6820a73620` |
| `src/nominal_http_program.rs` | `15aee0ec305cc871ea3b93d3f1c49db9d84d8717` |
| `src/nominal_cli_native.rs` | `0366f0f7f51ee940a92cf1eb07835c4a0a110071` |
| `src/nominal_actor_native.rs` | `a2e64f82cea3f6bc12eb7bae6247f2c785b815e3` |
| `src/nominal_actor_v2_native.rs` | `63700594910a55bb535673ec1d1d2b78ac3a0d4d` |
| `src/nominal_mail_native.rs` | `a7545351817c74d63858fad401c3a0ec95dcb549` |
| `src/nominal_nio_native.rs` | `4afeebcb8987aa9ce8bdd6a71acbedeb4747b418` |
| `src/nominal_control_native.rs` | `552fa49426e46a127a1ac89aa797064822168c89` |
`606d649df8ea20cea03991806c1a23487a6425e4` (tree
`f89c7184c4980d1b4311a116c84ba8880617858d`), updated from the initial 435a83d extraction. Their original blobs are:
`ab993042752782fc1a1b7e30043570fdfa03fad5` (tree
`58e7fb55f3392c568dcf2441d593c773da6e64ac`), updated from the initial 435a83d extraction. Their original blobs are:
`d8c5d85e4cdae9e87dda937c8a7b57939ddb857a` (tree
`b5ecf5f24517ce1a66acbabb00e34f649119c5b3`), updated from the initial 435a83d extraction. Their original blobs are:
`763019da035c3e3bff47d46101d87c8f723de39e` (tree
`94f6632272d747184bfa14ab37be93c615407550`), updated from the initial 435a83d extraction. Their original blobs are:
`47a438facb5a835ceee86b42f13f241a7410a6df` (tree
`789dcd26ae4434ad4e7c5a7611fdfd83819974cf`), updated from the initial 435a83d extraction. Their original blobs are:
`d6a014ca5b367412526efbb2d06ae385a4bd2280` (tree
`fd71cba8d9102556679bbda6a0e1dcc3958cd369`), updated from the initial 435a83d extraction. Their original blobs are:
`6219cc61283484b32694b1d9e5df86846df4127a` (tree
`c116db8471d7934cd4e02ed9ba0f77bfe0db9654`), updated from the initial 435a83d extraction. Their original blobs are:
`94d08c8567b0c97a91a52b13bf46e74a0c78da74` (tree
`8da3907e7c3ff949a5546446525ee5fa60e979c7`), updated from the initial 435a83d extraction. Their original blobs are:

| Upstream file | Git blob |
| --- | --- |
| `src/nominal_native.rs` | `823f536c9c73140216a909b5738ea1207c5bdb02` |
| `src/nominal_http_native.rs` | `c7db62d86e7eeb7bfb5f7351b30d9530eb2b84a9` |
| `src/nominal_http_program.rs` | `260000fad37c376141d16b678c28a5dcf00d3a43` |
| `src/nominal_cli_native.rs` | `dd887ae83bc9faca0bb9fed67f96ed440ff62c39` |
| `src/nominal_actor_native.rs` | `a2e64f82cea3f6bc12eb7bae6247f2c785b815e3` |
| `src/nominal_actor_v2_native.rs` | `49ad5f3edff9faccc0610dfbd5a82b32d6f4efb1` |
| `src/nominal_mail_native.rs` | `fd5674d485c298e2c06e53df760d631521dd317d` |
| `src/nominal_http_program.rs` | `bade8080a193121eff7ad9c23c9d77ab05226c89` |
| `src/nominal_http_program.rs` | `b8230563f49805285395e3f49cbbd04c4b0255df` |
| `src/nominal_cli_native.rs` | `070577b99159ab9c1f0a47065f7b1318fc6e9b80` |
| `src/nominal_http_program.rs` | `984e0ab3ba5fdc1de334845feb51b4c510a0e6c9` |
| `src/nominal_cli_native.rs` | `e3031cd2ef7dc2e01f88bcf3273c7fbdc5bcda68` |
| `src/nominal_http_program.rs` | `73e7fad8ba512fb8ef2c41f4e20e5943c27f2af6` |
| `src/nominal_http_program.rs` | `1b175f0c62167fec91adc38e397e4cc21b9cee27` |
| `src/nominal_http_program.rs` | `b4b8e8286a30b277072a7030025b8b8720b9cd8c` |
| `src/nominal_cli_native.rs` | `6a4a1fbd9f2402bb25f2f13c4e761dec3cf9cc1e` |
| `src/nominal_actor_native.rs` | `a2e64f82cea3f6bc12eb7bae6247f2c785b815e3` |
| `src/nominal_actor_v2_native.rs` | `034fefaef7f30fb3d7f71534ebb07b7eb5740330` |
| `src/nominal_mail_native.rs` | `0530aefadd89696ee0fd9dec76e74c439beface3` |
| `src/nominal_nio_native.rs` | `915087fb2596b67d329404a7e28b51bee652b756` |
| `src/nominal_mail_schema_native.rs` | `bad6b7941391ac0d32ae2e5cef07e74d42c01803` |
| `src/nominal_array_lifetime.rs` | `f94638d129ef335115a9c46c03630ff601b116c1` |
| `src/nominal_array_programs.rs` | `b7e4d23272d77f9412637904dcbec6162c03e774` |
| `src/nominal_array_lifetime.rs` | `e2f054b4f7c3ac8daa96adccc362a6ec1da6d606` |
| `src/nominal_array_lifetime.rs` | `e272316109d7c711a2085423026e7323f23009dd` |
| `src/nominal_array_lifetime.rs` | `02e99d9225fcbd90be5d3e0f9875e42f7a2a073e` |
| `src/nominal_array_lifetime.rs` | `4990585eef4e82f5a8e614ae3fd44017d222e714` |
| `src/nominal_array_lifetime.rs` | `ebb88c173d1f72da86b53a5d6590de8a5493259c` |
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
