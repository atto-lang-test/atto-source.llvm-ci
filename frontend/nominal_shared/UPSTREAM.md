# Source frontend provenance

Source repository: `atto-lang/atto-source.cranelift` (authorized local Git checkout).
Pinned source commit: `7812661428717f2a7ee85e853c5e1ac3f0f76ce9`.
Pinned source tree: `9f31e23d13d5614c56b89eeb8fad4d6425fdc5f7`.

This source-only crate carries the checked nominal AST, type and ownership graph,
HTTP capability declarations, and validated source package graph resolver.
The LLVM backend has independent LLVM code generation and native runtime
lowering; this crate imports no Cranelift code generator, object writer, or JIT.

Changes from the pinned sources are limited to public visibility for the typed
frontend interface, extraction of the required lexer/source graph definitions,
removal of scalar backend-only linkage entry points, and provision of
`parse_file(&Path)` using the original bounded/no-follow reader and full
source Unicode control admission. Compiler-owned library sources are copied
byte-for-byte at the pinned revision.

| Upstream path | Git blob |
| --- | --- |
| `src/frontend/nominal.rs` | `3b33320f19cd11a094c48b86cf55929e0a9b8b73` |
| `src/frontend/nominal_http.rs` | `0f4700870346f64a9ecef663c0aee48892838253` |
| `src/frontend/nominal_nio.rs` | `ca7f0fac71c3ddc9318b079e11536dd4a342bb47` |
| `src/frontend/nominal_cli.rs` | `083e6a247dffed895162b9c343ac13e9bf470636` |
| `src/frontend/nominal_actor.rs` | `9cff4ba35f362258252cbb5e6d99916ceef422d7` |
| `src/frontend/nominal_stream.rs` | `5c9797649d2435431b9120b1debcd7db1fa79ef6` |
| `src/frontend.rs` | `17fe052874cd8c4df16638f23efbdff077807cbf` |
| `src/quoted_source.rs` | `b98689d7cf5e4a7c55c3cb65b7fe98642640bbbe` |
| `src/functional_pipelines_core.rs` | `d259e9b5d8228b1f3b2648a0f519a8300770be46` |
| `src/module_link.rs` | `e16a5d8fd7e788eefbe66591a143b5e53d7dd4e4` |
| `src/main.rs` | `9f56ce8f4326990c5d34a9dad06d9bac8384c433` |
| `stdlib/core/budget_growth_v2.atto` | `c42b30cbd7c417a27d9aa95941c9a27e3a7e1a87` |
| `stdlib/core/html_text_width_v1.atto` | `9ca030338f9d1010929fddab60a0c927a11c7784` |
| `stdlib/core/utf8_width_v1.atto` | `32d92d04bc6b59f690e1852cfb8a58c9c8003472` |
| `stdlib/alloc/string.atto` | `e901c2ed5e21a5b0a3a0b591df3c2cf2a78b1acc` |
| `stdlib/std/json_text_object.atto` | `8d44442fe553e7145f3dcdcf3a8d688992c017e2` |

The allocation String source matches atto-common-source `5848329e3954efc2d05f255d48926325b22fe1a2`, SHA-256 `d195cf2965d8170206b0aa400a6a50fbc53d1dd9e4da16c8739f432aab9dae47`.

The JSON text object source matches atto-common-source `fe680e4707acaea61ef9e2a6c487c55782dda3b1`, SHA-256 `15dc738ffc789b0884ff8d4895e542d6f6e299125f8096ae48d188a38f4ab8f2`.

Reproducible refresh using an authorized local source checkout:

    python3 tools/sync_from_cranelift.py /path/to/atto-source.cranelift 7812661428717f2a7ee85e853c5e1ac3f0f76ce9 . --alloc-string-source 5848329e3954efc2d05f255d48926325b22fe1a2 --json-text-source fe680e4707acaea61ef9e2a6c487c55782dda3b1

Use the standalone Cargo manifest for graph and linker tests. This check does not assert that a backend emitted or executed native code.
