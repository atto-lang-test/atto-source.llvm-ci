# Source frontend provenance

Source repository: `atto-lang/atto-source.cranelift` (authorized local Git checkout).
Pinned source commit: `522ed91ac18e48f61529e0d5762ed64c9f39f579`.
Pinned source tree: `355cc334c74987ed9b88576c242606d70f511755`.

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
| `src/frontend/nominal.rs` | `c7a432f9ee1637e0591b29bc4263413a67228247` |
| `src/frontend/nominal_borrow_audit.rs` | `9263ca3c62084dba93fc08d40e4b96512d72833d` |
| `src/frontend/nominal_http.rs` | `08de86ef0c95131cacea37131177bbb1e9622d0b` |
| `src/frontend/nominal_nio.rs` | `ca7f0fac71c3ddc9318b079e11536dd4a342bb47` |
| `src/frontend/nominal_cli.rs` | `22d74f4deeb19ad517800a7355bd786c401b17bc` |
| `src/frontend/nominal_actor.rs` | `5a9e00cdb4dcd373aa640b74967f739cbebd7dd5` |
| `src/frontend/nominal_generics.rs` | `0a2b041c9c89e3e9db6a3d4b5e062f05ba9c3d04` |
| `src/frontend/nominal_mail.rs` | `f726f951c330d1c5981d3485edab179f8e3f191e` |
| `src/frontend/nominal_migration.rs` | `d190a55c9bfcebf8509df824d5eec92e6f3b93f0` |
| `src/frontend/nominal_migration_test.rs` | `0b8ceace31c63ab1f14284f1552c8b0ce9e557b1` |
| `src/frontend/nominal_enum.rs` | `40d78d2fd11b4fe47ff87f6d50605a38672a797f` |
| `src/frontend/nominal_error.rs` | `0ed93473b81a46edfe6fd344c6c8d9eec7492e22` |
| `src/frontend/nominal_targets.rs` | `6f7c1c2c547afccd39de550026014798e9d86472` |
| `src/frontend/nominal_stream.rs` | `0d6b2fc6edb149fc8d31e1e268cbd619207e8596` |
| `src/frontend/nominal_coverage.rs` | `772e353b22e807dc335be0da16268d4dee047d68` |
| `src/frontend/nominal_inverted.rs` | `5154c4c47bc2cb20be95996418237ca205e0c797` |
| `src/frontend/nominal_columns.rs` | `d6b7d5629354bf537815777741db861b7302e100` |
| `src/frontend/nominal_purity.rs` | `5ed2dd138dbc191530cb3a21fb1f6b052304d734` |
| `src/frontend.rs` | `2f768bcb05b620face5fe096f8a702341af5c52d` |
| `src/quoted_source.rs` | `b98689d7cf5e4a7c55c3cb65b7fe98642640bbbe` |
| `src/functional_pipelines_core.rs` | `caff82a921c5c764adb465e0a1642af627495d16` |
| `src/module_link.rs` | `c4c75f5247bd9cda9bfed60f1456111f821bb976` |
| `src/module_names.rs` | `802ac0bf8b9838d4040684ccaa7851c5f41076cc` |
| `src/main.rs` | `bf6177806273ffa02761013728df0af149842f72` |
| `stdlib/core/budget_growth_v2.atto` | `c42b30cbd7c417a27d9aa95941c9a27e3a7e1a87` |
| `stdlib/core/html_text_width_v1.atto` | `9ca030338f9d1010929fddab60a0c927a11c7784` |
| `stdlib/core/utf8_width_v1.atto` | `32d92d04bc6b59f690e1852cfb8a58c9c8003472` |
| `stdlib/alloc/string.atto` | `e901c2ed5e21a5b0a3a0b591df3c2cf2a78b1acc` |
| `stdlib/std/json_text_object.atto` | `099efad36e53995887f1a1d95acc2e900b4351c5` |

The allocation String source matches atto-common-source `5eea9d7378d4d8d05a06d4413060a72c02e872f4`, SHA-256 `d195cf2965d8170206b0aa400a6a50fbc53d1dd9e4da16c8739f432aab9dae47`.

The JSON text object source matches atto-common-source `5eea9d7378d4d8d05a06d4413060a72c02e872f4`, SHA-256 `e7a64d0e2f6acce55df7e35a19a569ee7711e408a0811e5b89517e6d381f5fee`.

After synchronizing the root shared-library lock, reproducibly refresh using an authorized local source checkout:

    python3 tools/sync_from_cranelift.py /path/to/atto-source.cranelift 522ed91ac18e48f61529e0d5762ed64c9f39f579 . --alloc-string-source 5eea9d7378d4d8d05a06d4413060a72c02e872f4 --json-text-source 5eea9d7378d4d8d05a06d4413060a72c02e872f4

Use the standalone Cargo manifest for graph and linker tests. This check does not assert that a backend emitted or executed native code.
