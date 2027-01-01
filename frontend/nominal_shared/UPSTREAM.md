# Source frontend provenance

Source repository: `atto-lang/atto-source.cranelift` (authorized local Git checkout).
Pinned source commit: `e72e29f2abc2528a929aea394dd492bdc1ad23b8`.
Pinned source tree: `33a260cc6c1a26bb5ed6300c677435f295f36cdc`.

This source-only crate carries the checked nominal AST, type and ownership graph,
HTTP capability declarations, and validated source package graph resolver.
The LLVM backend has independent LLVM code generation and native runtime
lowering; this crate imports no Cranelift code generator, object writer, or JIT.

Changes from the pinned sources are limited to public visibility for the typed
frontend interface, extraction of the required lexer/source graph definitions,
removal of scalar backend-only linkage entry points, and provision of
`parse_file(&Path)` using the original bounded/no-follow reader and full
source Unicode control admission. Compiler-owned library source bytes are
verified against the pinned frontend and embedded from the canonical root
standard library tracked in `vendor/atto-stdlib/lock.json`.

| Upstream path | Git blob |
| --- | --- |
| `src/frontend/nominal.rs` | `3015df92e3d25cbac33e70982c3c495fc7418663` |
| `src/frontend/nominal_borrow_audit.rs` | `9263ca3c62084dba93fc08d40e4b96512d72833d` |
| `src/frontend/nominal_http.rs` | `88b50f3581cbe6b8d713d41c87d560de0c82d55c` |
| `src/frontend/nominal_nio.rs` | `0d655d70b42d663b557b54e056010745268fbbb7` |
| `src/frontend/nominal_cli.rs` | `3acba16ddd9a17c414b15f744d71432d737abe6e` |
| `src/frontend/nominal_actor.rs` | `58c71963cdc91849582ac06d157b0561be8fee7b` |
| `src/frontend/nominal_generics.rs` | `a3e7cf1c919b3caed201b24ade040d9e3125022f` |
| `src/frontend/nominal_mail.rs` | `6af1572f077d23707465a462bfb06ef49c42573d` |
| `src/frontend/nominal_migration.rs` | `31d6d1992eb3aca38cb4440abe821d7b0cfbb2a1` |
| `src/frontend/nominal_migration_test.rs` | `0b8ceace31c63ab1f14284f1552c8b0ce9e557b1` |
| `src/frontend/nominal_enum.rs` | `7a92eba5e9f133d198ae4ecf594dec70d59b0c3c` |
| `src/frontend/nominal_error.rs` | `3040106eac4644827d5510971dbcb95ba7d571de` |
| `src/frontend/nominal_targets.rs` | `cb213c33c820645a999fd3d2cf9d4e4b20c6a88d` |
| `src/frontend/nominal_stream.rs` | `4068b0c95f6eeb7bbfab2e04b2466e48782b6dee` |
| `src/frontend/nominal_coverage.rs` | `8655aad6e06a2f7e2f90c00930d13e785e7e0f06` |
| `src/frontend/nominal_inverted.rs` | `f9a1e74ee3f7aae0b91508140fcbf4547800f088` |
| `src/frontend/nominal_columns.rs` | `5f9c5ae7346a666a77dbc573e3bd8f86c4658a58` |
| `src/frontend/nominal_function.rs` | `b91b5de9393918f248d091fed4d75ab106f29592` |
| `src/frontend/nominal_held.rs` | `5dd5b1dca212a204fa8490cb393821cba06d3b0d` |
| `src/frontend/nominal_alias.rs` | `d731240f4a5e4f0d4608944648d2838a3b01decd` |
| `src/frontend/nominal_arrow.rs` | `c45d80a7d056e06301dc9759d61b339b4a37c3ca` |
| `src/frontend/nominal_double.rs` | `88858cf2e575c35801a527391f57677dda3a6750` |
| `src/frontend/nominal_thread.rs` | `aac21f7c976d5290b2b916a002e07ff1b77da67f` |
| `src/frontend/nominal_inference.rs` | `271cba90b05ef55aa84b00ec7942d7cb4cd0143d` |
| `src/frontend/nominal_namespace.rs` | `9c6a17ae79b0f524c145c6093a0e05883996e463` |
| `src/frontend/nominal_purity.rs` | `54d5817b4ede96761f8ff454087aa308d1b377b9` |
| `src/frontend.rs` | `96e23787de31d98d27ad3f578f20682b86a1e593` |
| `src/quoted_source.rs` | `b98689d7cf5e4a7c55c3cb65b7fe98642640bbbe` |
| `src/functional_pipelines_core.rs` | `44dd93ffda4359f2748a879c6eef24d9c8d14cea` |
| `src/module_link.rs` | `97e64b99450a6deac9c9eb06e6048b6d814df8de` |
| `src/module_names.rs` | `2fe65986574be8fac7de8f8a3421b12702b7e256` |
| `src/main.rs` | `470f789f60032fed6d0be6dffa078c97299e224c` |
| `stdlib/core/budget_growth_v2.atto` | `c42b30cbd7c417a27d9aa95941c9a27e3a7e1a87` |
| `stdlib/core/html_text_width_v1.atto` | `9ca030338f9d1010929fddab60a0c927a11c7784` |
| `stdlib/core/utf8_width_v1.atto` | `32d92d04bc6b59f690e1852cfb8a58c9c8003472` |
| `stdlib/alloc/string.atto` | `8f7b0088fcce2ac05b0a3405db1eb48c67dcf2cf` |
| `stdlib/std/json_text_object.atto` | `e6c3ef61da8899b919d364d494e9bb70a10d84b2` |

The allocation String source matches atto-common-source `3b237f16d97e8b1c50db8bc9112689a3b8f62c6f`, SHA-256 `dc3b21bf5d1e6feb30ef3a8c44f8d121f95d31889b2f75ff05da7e06b4856cf5`.

The JSON text object source matches atto-common-source `3b237f16d97e8b1c50db8bc9112689a3b8f62c6f`, SHA-256 `516179782750b1966d66ec48f2fb07441a6537eb859a6c86dc24a3d060b3a731`.

After synchronizing the root shared-library lock, reproducibly refresh using an authorized local source checkout:

    python3 tools/sync_from_cranelift.py /path/to/atto-source.cranelift e72e29f2abc2528a929aea394dd492bdc1ad23b8 . --alloc-string-source 3b237f16d97e8b1c50db8bc9112689a3b8f62c6f --json-text-source 3b237f16d97e8b1c50db8bc9112689a3b8f62c6f

Use the standalone Cargo manifest for graph and linker tests. This check does not assert that a backend emitted or executed native code.
