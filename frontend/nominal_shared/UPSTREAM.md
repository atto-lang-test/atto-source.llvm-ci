# Source frontend provenance

Source repository: `atto-lang/atto-source.cranelift` (authorized local Git checkout).
Pinned source commit: `d1a94210e02c1c800b61e8b639b07746b6ce2a38`.
Pinned source tree: `076656bc5eb1e205b6a3fce72547645ac89a4e04`.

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
| `src/frontend/nominal.rs` | `327ee42fbf826f20af8e09a1451789689457ff14` |
| `src/frontend/nominal_borrow_audit.rs` | `9263ca3c62084dba93fc08d40e4b96512d72833d` |
| `src/frontend/nominal_http.rs` | `21aa61481601808b2fc8264a9f29e2bd4c0dff21` |
| `src/frontend/nominal_nio.rs` | `ca7f0fac71c3ddc9318b079e11536dd4a342bb47` |
| `src/frontend/nominal_cli.rs` | `93d6091c874b09fe256cff4bbd36da64e4cb6960` |
| `src/frontend/nominal_actor.rs` | `6f9d7c1cdde409d69396a2cd2af87fbbaf30e15a` |
| `src/frontend/nominal_mail.rs` | `d3230f65fd0f1022e9912ea9662c376463f1cb1c` |
| `src/frontend/nominal_enum.rs` | `c1c3a71ebdcf807f6eebdf63acafb48cc012e6f8` |
| `src/frontend/nominal_error.rs` | `1ce5e2bed36ff0b5a7a8e842611ee2d4975c276e` |
| `src/frontend/nominal_targets.rs` | `96e1780733f776d512ddc42e41f050df4c45ccee` |
| `src/frontend/nominal_stream.rs` | `0d6b2fc6edb149fc8d31e1e268cbd619207e8596` |
| `src/frontend/nominal_purity.rs` | `a879cc7cbe1a5784af9b4f659b6b2bb2916c3651` |
| `src/frontend.rs` | `a08ee9c9bb3977d14a03373148d713f57c95c070` |
| `src/quoted_source.rs` | `b98689d7cf5e4a7c55c3cb65b7fe98642640bbbe` |
| `src/functional_pipelines_core.rs` | `d259e9b5d8228b1f3b2648a0f519a8300770be46` |
| `src/module_link.rs` | `0c6408912e1818b422cd8aa1c895cf5b55a41e83` |
| `src/main.rs` | `db3110af3f1010e89cb9f56bdb1ed5708bb323a1` |
| `stdlib/core/budget_growth_v2.atto` | `c42b30cbd7c417a27d9aa95941c9a27e3a7e1a87` |
| `stdlib/core/html_text_width_v1.atto` | `9ca030338f9d1010929fddab60a0c927a11c7784` |
| `stdlib/core/utf8_width_v1.atto` | `32d92d04bc6b59f690e1852cfb8a58c9c8003472` |
| `stdlib/alloc/string.atto` | `e901c2ed5e21a5b0a3a0b591df3c2cf2a78b1acc` |
| `stdlib/std/json_text_object.atto` | `9f3a880a6f019bf52c96bd995a675db6fdc5556e` |

After synchronizing the root shared-library lock, reproducibly refresh using an authorized local source checkout:

    python3 tools/sync_from_cranelift.py /path/to/atto-source.cranelift d1a94210e02c1c800b61e8b639b07746b6ce2a38 .

Use the standalone Cargo manifest for graph and linker tests. This check does not assert that a backend emitted or executed native code.
