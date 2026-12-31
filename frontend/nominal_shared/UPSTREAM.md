# Source frontend provenance

Source repository: `atto-lang/atto-source.cranelift` (authorized local Git checkout).
Pinned source commit: `2c2b66479ed3ad90d28fb4d6d7d3411768dff656`.
Pinned source tree: `7993edc5ee810e0b7966617684bc461d434a6df3`.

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
| `src/frontend/nominal.rs` | `65cb241db771c95eec6c22430918575c9c6caae2` |
| `src/frontend/nominal_borrow_audit.rs` | `71dc949d3653177cde0bbc374d1c469d4d4dd64a` |
| `src/frontend/nominal_http.rs` | `0715d136f575f9c65f246efaf9ed21cdb0c99166` |
| `src/frontend/nominal_nio.rs` | `ca7f0fac71c3ddc9318b079e11536dd4a342bb47` |
| `src/frontend/nominal_cli.rs` | `c62e5568cae51d6e17cf7990cddc2b0a430554ad` |
| `src/frontend/nominal_actor.rs` | `74c9dd9088e675cea17fb9d718ad371160d19e14` |
| `src/frontend/nominal_generics.rs` | `1da8677143c8706e1d6831b3cffd9a1e9f4df0b6` |
| `src/frontend/nominal_mail.rs` | `cfb85b65ef6251ff5e2e99d7b69974ac473eb3f8` |
| `src/frontend/nominal_enum.rs` | `70dec088a90acee9e85a86f26bb890cf0fb9f606` |
| `src/frontend/nominal_targets.rs` | `f805e97ea53c94220f6b20fd4e35548211d45166` |
| `src/frontend/nominal_inverted.rs` | `1a9f98f2440707e412d64426cb24ae11e63e29f4` |
| `src/frontend/nominal_columns.rs` | `043d86b9cfcc5f48eac2d965ad535f2cb337068b` |
| `src/frontend/nominal_stream.rs` | `0d6b2fc6edb149fc8d31e1e268cbd619207e8596` |
| `src/frontend/nominal_purity.rs` | `aa24dd01f0f8957a8654cad782953858bcacb21a` |
| `src/frontend.rs` | `d4fe180a08f9db740420e7dcaa71b2744d257ae0` |
| `src/quoted_source.rs` | `b98689d7cf5e4a7c55c3cb65b7fe98642640bbbe` |
| `src/functional_pipelines_core.rs` | `d80e33f9da1c46cbf4eb1dae482ded4c8500de1c` |
| `src/module_link.rs` | `17fd38cf9bb8342b859d83acb4f6ad360ccd16e3` |
| `src/module_names.rs` | `8ba2c1c123eb990493d5c153d2ef83030de3c63c` |
| `src/main.rs` | `8b1e71367f8c361c0d7496f19382d675ad873da1` |
| `stdlib/core/budget_growth_v2.atto` | `c42b30cbd7c417a27d9aa95941c9a27e3a7e1a87` |
| `stdlib/core/html_text_width_v1.atto` | `9ca030338f9d1010929fddab60a0c927a11c7784` |
| `stdlib/core/utf8_width_v1.atto` | `32d92d04bc6b59f690e1852cfb8a58c9c8003472` |
| `stdlib/alloc/string.atto` | `e901c2ed5e21a5b0a3a0b591df3c2cf2a78b1acc` |
| `stdlib/std/json_text_object.atto` | `9f3a880a6f019bf52c96bd995a675db6fdc5556e` |

The allocation String source matches atto-common-source `5848329e3954efc2d05f255d48926325b22fe1a2`, SHA-256 `d195cf2965d8170206b0aa400a6a50fbc53d1dd9e4da16c8739f432aab9dae47`.

The JSON text object source matches atto-common-source `fe680e4707acaea61ef9e2a6c487c55782dda3b1`, SHA-256 `9af2e99122c6957aa5b183d54df68c852b1c01e55ad1437043219e2480d2e780`.

After synchronizing the root shared-library lock, reproducibly refresh using an authorized local source checkout:

    python3 tools/sync_from_cranelift.py /path/to/atto-source.cranelift 2c2b66479ed3ad90d28fb4d6d7d3411768dff656 . --alloc-string-source 5848329e3954efc2d05f255d48926325b22fe1a2 --json-text-source fe680e4707acaea61ef9e2a6c487c55782dda3b1

Use the standalone Cargo manifest for graph and linker tests. This check does not assert that a backend emitted or executed native code.
