# Source frontend provenance

Source repository: `atto-lang/atto-source.cranelift` (authorized local Git checkout).
Pinned source commit: `a9ce2402be26c265aba727fc563a0b372e06c5ec`.
Pinned source tree: `5b0b3b31472a25b785847247952c74f1aba3fd21`.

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
| `src/frontend/nominal.rs` | `f8f7b5f7ad1bb98404eb8d2b2a8ab1b300c179da` |
| `src/frontend/nominal_borrow_audit.rs` | `71dc949d3653177cde0bbc374d1c469d4d4dd64a` |
| `src/frontend/nominal_http.rs` | `88b50f3581cbe6b8d713d41c87d560de0c82d55c` |
| `src/frontend/nominal_nio.rs` | `0d655d70b42d663b557b54e056010745268fbbb7` |
| `src/frontend/nominal_cli.rs` | `654284d79a343c5c2bbf4d6d8c53cfd59f341bbf` |
| `src/frontend/nominal_actor.rs` | `07862bc1d42674106fee363daa7de927bebbca33` |
| `src/frontend/nominal_generics.rs` | `4b872cae591235ef8388115c2c6f9426b3163809` |
| `src/frontend/nominal_mail.rs` | `43e9b157672dca6373d2894e4ed1f20a47d7c365` |
| `src/frontend/nominal_migration.rs` | `d190a55c9bfcebf8509df824d5eec92e6f3b93f0` |
| `src/frontend/nominal_migration_test.rs` | `0b8ceace31c63ab1f14284f1552c8b0ce9e557b1` |
| `src/frontend/nominal_enum.rs` | `c3feebd79d6cba837132645511126a38598128b0` |
| `src/frontend/nominal_targets.rs` | `e982a5c526a10d7a1d8448b4ba56608ec21281eb` |
| `src/frontend/nominal_stream.rs` | `0d6b2fc6edb149fc8d31e1e268cbd619207e8596` |
| `src/frontend/nominal_coverage.rs` | `fa73cbe2f935cf0c58cd249b7202a04be2d6151a` |
| `src/frontend/nominal_inverted.rs` | `58cb2ca9ae44cb44858be1c73923e11a785ba025` |
| `src/frontend/nominal_columns.rs` | `9d335dd61d336480820614373caa67f13085be2c` |
| `src/frontend/nominal_function.rs` | `fb4e2016fe8fc6ec2a8cc73a18d2dd0c73d03e60` |
| `src/frontend/nominal_held.rs` | `e6f781fa4e92ee5835998eff8dc1709f495efa27` |
| `src/frontend/nominal_alias.rs` | `00a243aa90e01024d1405ba2a1631f06b4457661` |
| `src/frontend/nominal_thread.rs` | `583db8b725f4854bf1cc2bc40c5da6877878b9d6` |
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
| `stdlib/alloc/string.atto` | `8f7b0088fcce2ac05b0a3405db1eb48c67dcf2cf` |
| `stdlib/std/json_text_object.atto` | `e6c3ef61da8899b919d364d494e9bb70a10d84b2` |

The allocation String source matches atto-common-source `3b237f16d97e8b1c50db8bc9112689a3b8f62c6f`, SHA-256 `dc3b21bf5d1e6feb30ef3a8c44f8d121f95d31889b2f75ff05da7e06b4856cf5`.

The JSON text object source matches atto-common-source `3b237f16d97e8b1c50db8bc9112689a3b8f62c6f`, SHA-256 `516179782750b1966d66ec48f2fb07441a6537eb859a6c86dc24a3d060b3a731`.

After synchronizing the root shared-library lock, reproducibly refresh using an authorized local source checkout:

    python3 tools/sync_from_cranelift.py /path/to/atto-source.cranelift a9ce2402be26c265aba727fc563a0b372e06c5ec . --alloc-string-source 3b237f16d97e8b1c50db8bc9112689a3b8f62c6f --json-text-source 3b237f16d97e8b1c50db8bc9112689a3b8f62c6f

Use the standalone Cargo manifest for graph and linker tests. This check does not assert that a backend emitted or executed native code.
