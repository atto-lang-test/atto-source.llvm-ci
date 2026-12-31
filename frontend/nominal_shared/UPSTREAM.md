# Source frontend provenance

Source repository: `atto-lang/atto-source.cranelift` (authorized local Git checkout).
Pinned source commit: `64b692d7db767290a779e9a23ffe12daf0db274a`.
Pinned source tree: `c51498e8c81e77492a5b632406f812411d10c121`.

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
| `src/frontend/nominal.rs` | `e3edf3f1edcca2ee60c59945e36f58ffe9850f81` |
| `src/frontend/nominal_borrow_audit.rs` | `71dc949d3653177cde0bbc374d1c469d4d4dd64a` |
| `src/frontend/nominal_http.rs` | `21aa61481601808b2fc8264a9f29e2bd4c0dff21` |
| `src/frontend/nominal_nio.rs` | `ca7f0fac71c3ddc9318b079e11536dd4a342bb47` |
| `src/frontend/nominal_cli.rs` | `93d6091c874b09fe256cff4bbd36da64e4cb6960` |
| `src/frontend/nominal_actor.rs` | `6f9d7c1cdde409d69396a2cd2af87fbbaf30e15a` |
| `src/frontend/nominal_mail.rs` | `3b230b68930dc7e1460abd8f69dcc7f48e5fbdfc` |
| `src/frontend/nominal_enum.rs` | `fecc81f30f93a99b779203bbd3d94e71ed846247` |
| `src/frontend/nominal_targets.rs` | `e4d21743786b330460ab8bdccc84b0ef105c668f` |
| `src/frontend/nominal_stream.rs` | `0d6b2fc6edb149fc8d31e1e268cbd619207e8596` |
| `src/frontend/nominal_purity.rs` | `af78f5ec21c3a0d88a58e66cb5af00d60f38ad39` |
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

    python3 tools/sync_from_cranelift.py /path/to/atto-source.cranelift 64b692d7db767290a779e9a23ffe12daf0db274a .

Use the standalone Cargo manifest for graph and linker tests. This check does not assert that a backend emitted or executed native code.
