# Source frontend provenance

Source repository: `atto-lang/atto-source.cranelift` (authorized local Git checkout).
Pinned source commit: `8e7a0db310bf7455a7d683e8325e5b1fd2c3b838`.
Pinned source tree: `7f073d7c1cb089dcc0753363fcf95d5708fd9a3a`.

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
| `src/frontend/nominal.rs` | `bf181b80c01c9a6bdf6b10d70db82864d0324afd` |
| `src/frontend/nominal_borrow_audit.rs` | `9263ca3c62084dba93fc08d40e4b96512d72833d` |
| `src/frontend/nominal_http.rs` | `88b50f3581cbe6b8d713d41c87d560de0c82d55c` |
| `src/frontend/nominal_nio.rs` | `ca7f0fac71c3ddc9318b079e11536dd4a342bb47` |
| `src/frontend/nominal_cli.rs` | `22d74f4deeb19ad517800a7355bd786c401b17bc` |
| `src/frontend/nominal_actor.rs` | `a254829bed2b00f8e0f87f838ddeaf13f107aee2` |
| `src/frontend/nominal_generics.rs` | `01f2f607ec5363cf062a3fbd7882f617c30735de` |
| `src/frontend/nominal_mail.rs` | `9929b7e63dc2ab68136ccce296ea3b1dd7e7274f` |
| `src/frontend/nominal_migration.rs` | `d190a55c9bfcebf8509df824d5eec92e6f3b93f0` |
| `src/frontend/nominal_migration_test.rs` | `0b8ceace31c63ab1f14284f1552c8b0ce9e557b1` |
| `src/frontend/nominal_enum.rs` | `323a6c997ba90cc8a82d3cecf4b0d8ffac662d73` |
| `src/frontend/nominal_error.rs` | `0ed93473b81a46edfe6fd344c6c8d9eec7492e22` |
| `src/frontend/nominal_targets.rs` | `26689027fb91f818743a9732d7786f0dd209415d` |
| `src/frontend/nominal_stream.rs` | `0d6b2fc6edb149fc8d31e1e268cbd619207e8596` |
| `src/frontend/nominal_coverage.rs` | `41e4334adf85a3785b82c4ed2e24362f757b4d18` |
| `src/frontend/nominal_inverted.rs` | `5154c4c47bc2cb20be95996418237ca205e0c797` |
| `src/frontend/nominal_columns.rs` | `d6b7d5629354bf537815777741db861b7302e100` |
| `src/frontend/nominal_function.rs` | `aacf3e415b69d604826838b5535cc7d6a16ddc69` |
| `src/frontend/nominal_held.rs` | `e66467b4ee852311d81054785614bb4284fe5825` |
| `src/frontend/nominal_purity.rs` | `defef9adb79a11600145ad2a554205e611c9dd11` |
| `src/frontend.rs` | `2f768bcb05b620face5fe096f8a702341af5c52d` |
| `src/quoted_source.rs` | `b98689d7cf5e4a7c55c3cb65b7fe98642640bbbe` |
| `src/functional_pipelines_core.rs` | `caff82a921c5c764adb465e0a1642af627495d16` |
| `src/module_link.rs` | `c4c75f5247bd9cda9bfed60f1456111f821bb976` |
| `src/module_names.rs` | `2fe65986574be8fac7de8f8a3421b12702b7e256` |
| `src/main.rs` | `bf6177806273ffa02761013728df0af149842f72` |
| `stdlib/core/budget_growth_v2.atto` | `c42b30cbd7c417a27d9aa95941c9a27e3a7e1a87` |
| `stdlib/core/html_text_width_v1.atto` | `9ca030338f9d1010929fddab60a0c927a11c7784` |
| `stdlib/core/utf8_width_v1.atto` | `32d92d04bc6b59f690e1852cfb8a58c9c8003472` |
| `stdlib/alloc/string.atto` | `e901c2ed5e21a5b0a3a0b591df3c2cf2a78b1acc` |
| `stdlib/std/json_text_object.atto` | `099efad36e53995887f1a1d95acc2e900b4351c5` |

The allocation String source matches atto-common-source `5eea9d7378d4d8d05a06d4413060a72c02e872f4`, SHA-256 `d195cf2965d8170206b0aa400a6a50fbc53d1dd9e4da16c8739f432aab9dae47`.

The JSON text object source matches atto-common-source `5eea9d7378d4d8d05a06d4413060a72c02e872f4`, SHA-256 `e7a64d0e2f6acce55df7e35a19a569ee7711e408a0811e5b89517e6d381f5fee`.

After synchronizing the root shared-library lock, reproducibly refresh using an authorized local source checkout:

    python3 tools/sync_from_cranelift.py /path/to/atto-source.cranelift 8e7a0db310bf7455a7d683e8325e5b1fd2c3b838 . --alloc-string-source 5eea9d7378d4d8d05a06d4413060a72c02e872f4 --json-text-source 5eea9d7378d4d8d05a06d4413060a72c02e872f4

Use the standalone Cargo manifest for graph and linker tests. This check does not assert that a backend emitted or executed native code.
