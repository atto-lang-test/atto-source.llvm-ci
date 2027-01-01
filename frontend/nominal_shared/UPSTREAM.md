# Source frontend provenance

Source repository: `atto-lang/atto-source.cranelift` (authorized local Git checkout).
Pinned source commit: `df1ac30d356c8bb2e68b271453fb1fcf5fff46ed`.
Pinned source tree: `1ba21a8e6ec6ae513883d27db3bf2f64534ce2d5`.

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
| `src/frontend/nominal.rs` | `26171f5e11105ecd6d71fe4bbfe73595935dad4d` |
| `src/frontend/nominal_borrow_audit.rs` | `9263ca3c62084dba93fc08d40e4b96512d72833d` |
| `src/frontend/nominal_http.rs` | `88b50f3581cbe6b8d713d41c87d560de0c82d55c` |
| `src/frontend/nominal_nio.rs` | `0d655d70b42d663b557b54e056010745268fbbb7` |
| `src/frontend/nominal_cli.rs` | `3acba16ddd9a17c414b15f744d71432d737abe6e` |
| `src/frontend/nominal_actor.rs` | `5f7f3b4d3df985ac1bda555448dd265cc7691174` |
| `src/frontend/nominal_generics.rs` | `6e9cdd2552dad56ce6bddd17ee0f60808bd11f2a` |
| `src/frontend/nominal_mail.rs` | `ba846fd876b61567d3c15b96dd018cc639d6dcd7` |
| `src/frontend/nominal_migration.rs` | `31d6d1992eb3aca38cb4440abe821d7b0cfbb2a1` |
| `src/frontend/nominal_migration_test.rs` | `0b8ceace31c63ab1f14284f1552c8b0ce9e557b1` |
| `src/frontend/nominal_enum.rs` | `25f651943283b064a455c6198c48bd5a1e2fc8c7` |
| `src/frontend/nominal_error.rs` | `8bc8e187025c4fc19cf90adcc5734dd4538242ee` |
| `src/frontend/nominal_targets.rs` | `cb213c33c820645a999fd3d2cf9d4e4b20c6a88d` |
| `src/frontend/nominal_stream.rs` | `4068b0c95f6eeb7bbfab2e04b2466e48782b6dee` |
| `src/frontend/nominal_coverage.rs` | `8655aad6e06a2f7e2f90c00930d13e785e7e0f06` |
| `src/frontend/nominal_inverted.rs` | `39e902b2d05f815e82006e88323ab5ea4eba8c36` |
| `src/frontend/nominal_columns.rs` | `5f9c5ae7346a666a77dbc573e3bd8f86c4658a58` |
| `src/frontend/nominal_function.rs` | `1d2e79586bf965ad7a772e19a0461a4acf459acd` |
| `src/frontend/nominal_held.rs` | `5dd5b1dca212a204fa8490cb393821cba06d3b0d` |
| `src/frontend/nominal_alias.rs` | `6bb863a587551293c9bfda7e9ea49ae33cc0cbfa` |
| `src/frontend/nominal_arrow.rs` | `c45d80a7d056e06301dc9759d61b339b4a37c3ca` |
| `src/frontend/nominal_double.rs` | `88858cf2e575c35801a527391f57677dda3a6750` |
| `src/frontend/nominal_thread.rs` | `3ee8c9de25b80e71eddb335729de07589031175d` |
| `src/frontend/nominal_inference.rs` | `3b17d9952ac40a620a3d93a47c908e2bd08f8b85` |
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

The allocation String source matches atto-common-source `3b237f16d97e8b1c50db8bc9112689a3b8f62c6f`, SHA-256 `dc3b21bf5d1e6feb30ef3a8c44f8d121f95d31889b2f75ff05da7e06b4856cf5`.

The JSON text object source matches atto-common-source `3b237f16d97e8b1c50db8bc9112689a3b8f62c6f`, SHA-256 `516179782750b1966d66ec48f2fb07441a6537eb859a6c86dc24a3d060b3a731`.

After synchronizing the root shared-library lock, reproducibly refresh using an authorized local source checkout:

    python3 tools/sync_from_cranelift.py /path/to/atto-source.cranelift df1ac30d356c8bb2e68b271453fb1fcf5fff46ed . --alloc-string-source 3b237f16d97e8b1c50db8bc9112689a3b8f62c6f --json-text-source 3b237f16d97e8b1c50db8bc9112689a3b8f62c6f

Use the standalone Cargo manifest for graph and linker tests. This check does not assert that a backend emitted or executed native code.
