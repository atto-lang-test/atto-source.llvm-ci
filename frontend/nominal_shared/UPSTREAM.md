# Source frontend provenance

Source repository: `atto-lang/atto-source.cranelift` (authorized local Git checkout).
Pinned source commit: `f87eff94121db710eadd037565ef2f51c890d112`.
Pinned source tree: `9f5b5ca4a307fafcd2bd602bd29ddc4b6912fab6`.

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
| `src/frontend/nominal.rs` | `4ea7d52d99b8cf6b012c0c6700a60b4eb0e479aa` |
| `src/frontend/nominal_borrow_audit.rs` | `71dc949d3653177cde0bbc374d1c469d4d4dd64a` |
| `src/frontend/nominal_http.rs` | `88b50f3581cbe6b8d713d41c87d560de0c82d55c` |
| `src/frontend/nominal_nio.rs` | `0d655d70b42d663b557b54e056010745268fbbb7` |
| `src/frontend/nominal_cli.rs` | `654284d79a343c5c2bbf4d6d8c53cfd59f341bbf` |
| `src/frontend/nominal_actor.rs` | `87b3b217b5e4947c428c2606324600e8f25ff68a` |
| `src/frontend/nominal_generics.rs` | `f3a20f757aff863510edf914f9c6626c27be0d43` |
| `src/frontend/nominal_mail.rs` | `978f228f0deb5d09dfd166dc012b30aa67a0c0a6` |
| `src/frontend/nominal_migration.rs` | `d97d400ce987444fe38feb372b0c79792f68b2e7` |
| `src/frontend/nominal_migration_test.rs` | `0b8ceace31c63ab1f14284f1552c8b0ce9e557b1` |
| `src/frontend/nominal_enum.rs` | `d72cfe47ba5fb2cb336539c12a1fe574ee0d9563` |
| `src/frontend/nominal_targets.rs` | `2fa0d06d993bbf062b7f22162ff594113575b1d5` |
| `src/frontend/nominal_stream.rs` | `ecadc7d0d73f4c8c2b808f5f7677fc251e9cdfbd` |
| `src/frontend/nominal_coverage.rs` | `fa73cbe2f935cf0c58cd249b7202a04be2d6151a` |
| `src/frontend/nominal_inverted.rs` | `c610413605ae415303c4bef1182af64145e2e8ad` |
| `src/frontend/nominal_columns.rs` | `d9a14df928d9c73c12fd3e56347770b201d705e9` |
| `src/frontend/nominal_function.rs` | `7e4c135596811981e44f97f0ce0309d320d4efd6` |
| `src/frontend/nominal_held.rs` | `e6f781fa4e92ee5835998eff8dc1709f495efa27` |
| `src/frontend/nominal_alias.rs` | `00a243aa90e01024d1405ba2a1631f06b4457661` |
| `src/frontend/nominal_double.rs` | `88858cf2e575c35801a527391f57677dda3a6750` |
| `src/frontend/nominal_thread.rs` | `f8669f4161e2013633ed820b0f4a1c1e0be81d99` |
| `src/frontend/nominal_purity.rs` | `7cfca967bcc14aa0649ab1edaa49f1f37e57315a` |
| `src/frontend.rs` | `b27eca008d3b7be2fa73b18a459b2c034179c66c` |
| `src/quoted_source.rs` | `b98689d7cf5e4a7c55c3cb65b7fe98642640bbbe` |
| `src/functional_pipelines_core.rs` | `63214f1d9909511da767cc6704eb124f7d0a7400` |
| `src/module_link.rs` | `bfccd8a3e3e3c0dbfa7e5249abe1eba9b477ee78` |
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

    python3 tools/sync_from_cranelift.py /path/to/atto-source.cranelift f87eff94121db710eadd037565ef2f51c890d112 . --alloc-string-source 5eea9d7378d4d8d05a06d4413060a72c02e872f4 --json-text-source 5eea9d7378d4d8d05a06d4413060a72c02e872f4

Use the standalone Cargo manifest for graph and linker tests. This check does not assert that a backend emitted or executed native code.
