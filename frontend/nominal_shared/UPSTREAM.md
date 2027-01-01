# Source frontend provenance

Source repository: `atto-lang/atto-source.cranelift` (authorized local Git checkout).
Pinned source commit: `6e89ebadb0ac335f5e4f289c917750ea8a7c07b5`.
Pinned source tree: `3174d3910726c1f649097bd3cc1ce2b9d50f8246`.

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
| `src/frontend/nominal.rs` | `61d17b63bcbb6fde70f04058e71fb11d6aee7bc3` |
| `src/frontend/nominal_borrow_audit.rs` | `9263ca3c62084dba93fc08d40e4b96512d72833d` |
| `src/frontend/nominal_http.rs` | `88b50f3581cbe6b8d713d41c87d560de0c82d55c` |
| `src/frontend/nominal_nio.rs` | `0d655d70b42d663b557b54e056010745268fbbb7` |
| `src/frontend/nominal_cli.rs` | `df93e2312f4b792b8baafe2cf8bd43aebfaed02a` |
| `src/frontend/nominal_actor.rs` | `e9868cc9c6b8086aac23319650f5d0943bf64210` |
| `src/frontend/nominal_generics.rs` | `a9165b2e58512d1bbd8d21af80a7bf93a667b765` |
| `src/frontend/nominal_mail.rs` | `7103bb52eb1ed3d418dc348bff0123637a810564` |
| `src/frontend/nominal_migration.rs` | `d190a55c9bfcebf8509df824d5eec92e6f3b93f0` |
| `src/frontend/nominal_migration_test.rs` | `0b8ceace31c63ab1f14284f1552c8b0ce9e557b1` |
| `src/frontend/nominal_enum.rs` | `bcfa63de520b7caee954654547a88f81d620fcf3` |
| `src/frontend/nominal_error.rs` | `8bc8e187025c4fc19cf90adcc5734dd4538242ee` |
| `src/frontend/nominal_targets.rs` | `01358d65d2aa15f5895054eb066c3428f7454e8f` |
| `src/frontend/nominal_stream.rs` | `e2432d97e4bb5f280273306ec99655a87d795727` |
| `src/frontend/nominal_coverage.rs` | `fa73cbe2f935cf0c58cd249b7202a04be2d6151a` |
| `src/frontend/nominal_inverted.rs` | `5154c4c47bc2cb20be95996418237ca205e0c797` |
| `src/frontend/nominal_columns.rs` | `d51282e8d2cb3783a0da38ee77c7cc7d6c7ca8e7` |
| `src/frontend/nominal_function.rs` | `aacf3e415b69d604826838b5535cc7d6a16ddc69` |
| `src/frontend/nominal_held.rs` | `5dd5b1dca212a204fa8490cb393821cba06d3b0d` |
| `src/frontend/nominal_alias.rs` | `6bb863a587551293c9bfda7e9ea49ae33cc0cbfa` |
| `src/frontend/nominal_arrow.rs` | `34771490056025e878d951aed83e5f834bd4b137` |
| `src/frontend/nominal_thread.rs` | `583db8b725f4854bf1cc2bc40c5da6877878b9d6` |
| `src/frontend/nominal_purity.rs` | `7f951fff5a307edf21dd7cafd6e03cd9d5130ad5` |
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

    python3 tools/sync_from_cranelift.py /path/to/atto-source.cranelift 6e89ebadb0ac335f5e4f289c917750ea8a7c07b5 . --alloc-string-source 5eea9d7378d4d8d05a06d4413060a72c02e872f4 --json-text-source 5eea9d7378d4d8d05a06d4413060a72c02e872f4

Use the standalone Cargo manifest for graph and linker tests. This check does not assert that a backend emitted or executed native code.
