# Source frontend provenance

Source repository: `atto-lang/atto-source.cranelift` (authorized local Git checkout).
Pinned source commit: `b9cedc4e2def70fa0bdce02d7a5cfe51b6b400e2`.
Pinned source tree: `b6d9f1833c03178b8c8ffd3ba55601734a5c8a9c`.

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
| `src/frontend/nominal.rs` | `735c55e910d3fb997cf66f3757aea181b4228b55` |
| `src/frontend/nominal_borrow_audit.rs` | `9263ca3c62084dba93fc08d40e4b96512d72833d` |
| `src/frontend/nominal_http.rs` | `88b50f3581cbe6b8d713d41c87d560de0c82d55c` |
| `src/frontend/nominal_nio.rs` | `0d655d70b42d663b557b54e056010745268fbbb7` |
| `src/frontend/nominal_cli.rs` | `3acba16ddd9a17c414b15f744d71432d737abe6e` |
| `src/frontend/nominal_actor.rs` | `05c02498e1c376b4ee5db56e7158281b9213c2e2` |
| `src/frontend/nominal_generics.rs` | `2ac54e324967e6a3ce1f017da4288f63457a7dbd` |
| `src/frontend/nominal_mail.rs` | `e5dc82af889d1959d7de482da8b464da39b37724` |
| `src/frontend/nominal_migration.rs` | `175cf38417037fbce410c7d29b68a1466742641a` |
| `src/frontend/nominal_migration_test.rs` | `0b8ceace31c63ab1f14284f1552c8b0ce9e557b1` |
| `src/frontend/nominal_enum.rs` | `c84323b284378597f813a07cb8cb8701ab666c1a` |
| `src/frontend/nominal_error.rs` | `8bc8e187025c4fc19cf90adcc5734dd4538242ee` |
| `src/frontend/nominal_targets.rs` | `25134a52df61e6a9a3403394db611ac19ecfd89a` |
| `src/frontend/nominal_stream.rs` | `e2432d97e4bb5f280273306ec99655a87d795727` |
| `src/frontend/nominal_coverage.rs` | `8655aad6e06a2f7e2f90c00930d13e785e7e0f06` |
| `src/frontend/nominal_inverted.rs` | `5154c4c47bc2cb20be95996418237ca205e0c797` |
| `src/frontend/nominal_columns.rs` | `4ec42602c47b3c74a178132786839ee8936cbdbf` |
| `src/frontend/nominal_function.rs` | `135b7d095948c1bb9e1a46d6f68d68abb5966092` |
| `src/frontend/nominal_held.rs` | `5dd5b1dca212a204fa8490cb393821cba06d3b0d` |
| `src/frontend/nominal_alias.rs` | `6bb863a587551293c9bfda7e9ea49ae33cc0cbfa` |
| `src/frontend/nominal_arrow.rs` | `c45d80a7d056e06301dc9759d61b339b4a37c3ca` |
| `src/frontend/nominal_thread.rs` | `583db8b725f4854bf1cc2bc40c5da6877878b9d6` |
| `src/frontend/nominal_inference.rs` | `833a64520d483d58428351cd39cd1888a5ac6fa8` |
| `src/frontend/nominal_purity.rs` | `54d5817b4ede96761f8ff454087aa308d1b377b9` |
| `src/frontend.rs` | `96e23787de31d98d27ad3f578f20682b86a1e593` |
| `src/quoted_source.rs` | `b98689d7cf5e4a7c55c3cb65b7fe98642640bbbe` |
| `src/functional_pipelines_core.rs` | `c6fb1b742c3a99fb578c75a8f87fb6cc512d423f` |
| `src/module_link.rs` | `bfccd8a3e3e3c0dbfa7e5249abe1eba9b477ee78` |
| `src/module_names.rs` | `2fe65986574be8fac7de8f8a3421b12702b7e256` |
| `src/main.rs` | `e52b45e6cf192cd0a1d3641c12cd5b09fbd18f3a` |
| `stdlib/core/budget_growth_v2.atto` | `c42b30cbd7c417a27d9aa95941c9a27e3a7e1a87` |
| `stdlib/core/html_text_width_v1.atto` | `9ca030338f9d1010929fddab60a0c927a11c7784` |
| `stdlib/core/utf8_width_v1.atto` | `32d92d04bc6b59f690e1852cfb8a58c9c8003472` |
| `stdlib/alloc/string.atto` | `8f7b0088fcce2ac05b0a3405db1eb48c67dcf2cf` |
| `stdlib/std/json_text_object.atto` | `e6c3ef61da8899b919d364d494e9bb70a10d84b2` |

The allocation String source matches atto-common-source `06c9b1b76b997881bd8df8ae2de9d721f86646ea`, SHA-256 `dc3b21bf5d1e6feb30ef3a8c44f8d121f95d31889b2f75ff05da7e06b4856cf5`.

The JSON text object source matches atto-common-source `06c9b1b76b997881bd8df8ae2de9d721f86646ea`, SHA-256 `516179782750b1966d66ec48f2fb07441a6537eb859a6c86dc24a3d060b3a731`.

After synchronizing the root shared-library lock, reproducibly refresh using an authorized local source checkout:

    python3 tools/sync_from_cranelift.py /path/to/atto-source.cranelift b9cedc4e2def70fa0bdce02d7a5cfe51b6b400e2 . --alloc-string-source 06c9b1b76b997881bd8df8ae2de9d721f86646ea --json-text-source 06c9b1b76b997881bd8df8ae2de9d721f86646ea

Use the standalone Cargo manifest for graph and linker tests. This check does not assert that a backend emitted or executed native code.
