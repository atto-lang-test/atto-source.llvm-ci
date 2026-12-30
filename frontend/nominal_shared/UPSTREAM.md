# Source frontend provenance

Source repository: `atto-lang/atto-source.cranelift` (authorized local Git checkout).
Pinned source commit: `435a83d09c7fd1299b3b4a2b8c6113318ac33009`.
Pinned source tree: `3d61470c0fe58c444e721ab520ec1ae9c1123187`.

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
| `src/frontend/nominal.rs` | `805e9d15762961a2df4de490cf77c195e2069f83` |
| `src/frontend/nominal_http.rs` | `06c0768c221fac963efadbcfd629016709a495b4` |
| `src/frontend.rs` | `17fe052874cd8c4df16638f23efbdff077807cbf` |
| `src/quoted_source.rs` | `b98689d7cf5e4a7c55c3cb65b7fe98642640bbbe` |
| `src/functional_pipelines_core.rs` | `d259e9b5d8228b1f3b2648a0f519a8300770be46` |
| `src/module_link.rs` | `48e3f471f0acf488b8c3e143c353a4c79b3a24e7` |
| `src/main.rs` | `23226186815d39c47ddf1301aecbe2728a29cdc9` |
| `stdlib/core/budget_growth_v2.atto` | `c42b30cbd7c417a27d9aa95941c9a27e3a7e1a87` |
| `stdlib/core/html_text_width_v1.atto` | `9ca030338f9d1010929fddab60a0c927a11c7784` |
| `stdlib/core/utf8_width_v1.atto` | `32d92d04bc6b59f690e1852cfb8a58c9c8003472` |
| `stdlib/alloc/string.atto` | `e901c2ed5e21a5b0a3a0b591df3c2cf2a78b1acc` |

The allocation String source matches atto-common-source `5848329e3954efc2d05f255d48926325b22fe1a2`, SHA-256 `d195cf2965d8170206b0aa400a6a50fbc53d1dd9e4da16c8739f432aab9dae47`.

Reproducible refresh using an authorized local source checkout:

    python3 tools/sync_from_cranelift.py /path/to/atto-source.cranelift 435a83d09c7fd1299b3b4a2b8c6113318ac33009 . --alloc-string-source 5848329e3954efc2d05f255d48926325b22fe1a2

Use the standalone Cargo manifest for graph and linker tests. This check does not assert that a backend emitted or executed native code.
