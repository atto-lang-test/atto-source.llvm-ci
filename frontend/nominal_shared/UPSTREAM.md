# Source frontend provenance

Source repository: `atto-lang/atto-source.cranelift` (authorized local Git checkout).
Pinned source commit: `cbff007c5ec6f273c90bc2523c389a15f91f2141`.
Pinned source tree: `9fdb717498794c96dbe59418b46c7cfb9a21e09f`.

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
| `src/frontend/nominal.rs` | `bbf9afac7fac12c709a5e6c33ed87e4d48533d70` |
| `src/frontend/nominal_borrow_audit.rs` | `9263ca3c62084dba93fc08d40e4b96512d72833d` |
| `src/frontend/nominal_http.rs` | `88b50f3581cbe6b8d713d41c87d560de0c82d55c` |
| `src/frontend/nominal_nio.rs` | `0d655d70b42d663b557b54e056010745268fbbb7` |
| `src/frontend/nominal_cli.rs` | `f29a74956aa3c4ac56c0fc3e4591402a0231b116` |
| `src/frontend/nominal_actor.rs` | `7cfff62923ca919e7197f4fcc8f4616087643080` |
| `src/frontend/nominal_generics.rs` | `58227472b47f88e160acda0ea64b3f7b423dcd10` |
| `src/frontend/nominal_mail.rs` | `18b1bd408ca5fd5b3a9ab7d8b3f24d3fd3839f63` |
| `src/frontend/nominal_migration.rs` | `d97d400ce987444fe38feb372b0c79792f68b2e7` |
| `src/frontend/nominal_migration_test.rs` | `0b8ceace31c63ab1f14284f1552c8b0ce9e557b1` |
| `src/frontend/nominal_enum.rs` | `3f12d331d393fd4b9061f13f67e1f1debffa2b9d` |
| `src/frontend/nominal_error.rs` | `8bc8e187025c4fc19cf90adcc5734dd4538242ee` |
| `src/frontend/nominal_targets.rs` | `118b13faa31317fde3a5d868ff5c51ac6ee2fa4c` |
| `src/frontend/nominal_stream.rs` | `ecadc7d0d73f4c8c2b808f5f7677fc251e9cdfbd` |
| `src/frontend/nominal_coverage.rs` | `fa73cbe2f935cf0c58cd249b7202a04be2d6151a` |
| `src/frontend/nominal_inverted.rs` | `39e902b2d05f815e82006e88323ab5ea4eba8c36` |
| `src/frontend/nominal_columns.rs` | `528a8c6a9c7d5db097065b505b320fc08383b640` |
| `src/frontend/nominal_function.rs` | `1d2e79586bf965ad7a772e19a0461a4acf459acd` |
| `src/frontend/nominal_held.rs` | `dc978f89fee9b253579f8724c8b2025d0f96232a` |
| `src/frontend/nominal_alias.rs` | `6bb863a587551293c9bfda7e9ea49ae33cc0cbfa` |
| `src/frontend/nominal_double.rs` | `88858cf2e575c35801a527391f57677dda3a6750` |
| `src/frontend/nominal_thread.rs` | `3ee8c9de25b80e71eddb335729de07589031175d` |
| `src/frontend/nominal_inference.rs` | `3b17d9952ac40a620a3d93a47c908e2bd08f8b85` |
| `src/frontend/nominal_purity.rs` | `62a0eb07ae8e36e0d1f345c6f8d82ad126a261da` |
| `src/frontend.rs` | `96e23787de31d98d27ad3f578f20682b86a1e593` |
| `src/quoted_source.rs` | `b98689d7cf5e4a7c55c3cb65b7fe98642640bbbe` |
| `src/functional_pipelines_core.rs` | `c6fb1b742c3a99fb578c75a8f87fb6cc512d423f` |
| `src/module_link.rs` | `bfccd8a3e3e3c0dbfa7e5249abe1eba9b477ee78` |
| `src/module_names.rs` | `2fe65986574be8fac7de8f8a3421b12702b7e256` |
| `src/main.rs` | `01e980d072078bf55e0e89d373d411e9a3ea85e9` |
| `stdlib/core/budget_growth_v2.atto` | `c42b30cbd7c417a27d9aa95941c9a27e3a7e1a87` |
| `stdlib/core/html_text_width_v1.atto` | `9ca030338f9d1010929fddab60a0c927a11c7784` |
| `stdlib/core/utf8_width_v1.atto` | `32d92d04bc6b59f690e1852cfb8a58c9c8003472` |
| `stdlib/alloc/string.atto` | `e901c2ed5e21a5b0a3a0b591df3c2cf2a78b1acc` |
| `stdlib/std/json_text_object.atto` | `099efad36e53995887f1a1d95acc2e900b4351c5` |

The allocation String source matches atto-common-source `5eea9d7378d4d8d05a06d4413060a72c02e872f4`, SHA-256 `d195cf2965d8170206b0aa400a6a50fbc53d1dd9e4da16c8739f432aab9dae47`.

The JSON text object source matches atto-common-source `5eea9d7378d4d8d05a06d4413060a72c02e872f4`, SHA-256 `e7a64d0e2f6acce55df7e35a19a569ee7711e408a0811e5b89517e6d381f5fee`.

After synchronizing the root shared-library lock, reproducibly refresh using an authorized local source checkout:

    python3 tools/sync_from_cranelift.py /path/to/atto-source.cranelift cbff007c5ec6f273c90bc2523c389a15f91f2141 . --alloc-string-source 5eea9d7378d4d8d05a06d4413060a72c02e872f4 --json-text-source 5eea9d7378d4d8d05a06d4413060a72c02e872f4

Use the standalone Cargo manifest for graph and linker tests. This check does not assert that a backend emitted or executed native code.
