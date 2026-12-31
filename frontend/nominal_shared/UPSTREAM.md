# Source frontend provenance

Source repository: `atto-lang/atto-source.cranelift` (authorized local Git checkout).
Pinned source commit: `01c30777e277ecaac7c790f7fcf63bb33976035a`.
Pinned source tree: `f2ec45ad047203a94162d2ab238f8b3efe4e3483`.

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
| `src/frontend/nominal.rs` | `8b44b51d603b7781679c49cd5de3b57eb5fafc18` |
| `src/frontend/nominal_borrow_audit.rs` | `9263ca3c62084dba93fc08d40e4b96512d72833d` |
| `src/frontend/nominal_http.rs` | `0715d136f575f9c65f246efaf9ed21cdb0c99166` |
| `src/frontend/nominal_nio.rs` | `ca7f0fac71c3ddc9318b079e11536dd4a342bb47` |
| `src/frontend/nominal_cli.rs` | `c4b2a6771c53f7a2aafd4cfd1fec1d2f565aa6e5` |
| `src/frontend/nominal_actor.rs` | `f96f9c8784f61b6a3b516624eb4be8fefbf8a360` |
| `src/frontend/nominal_generics.rs` | `e8e13c769e773d1b950608724076b5e9ad33b1ca` |
| `src/frontend/nominal_mail.rs` | `c13270541c83de42f286bdb7e2d6655743e9fd22` |
| `src/frontend/nominal_enum.rs` | `878e5fe93c6f8546ec8918fbc01030a5421c7e13` |
| `src/frontend/nominal_error.rs` | `1ce5e2bed36ff0b5a7a8e842611ee2d4975c276e` |
| `src/frontend/nominal_targets.rs` | `f53762b51dbae4b70b3406487d9c3d078a1fe870` |
| `src/frontend/nominal_stream.rs` | `0d6b2fc6edb149fc8d31e1e268cbd619207e8596` |
| `src/frontend/nominal_purity.rs` | `f62311f55443c96c4d10bc617f3b4945b070a7e5` |
| `src/frontend.rs` | `363ca95cca98e7d14fd1543af3740acdf5b37e68` |
| `src/quoted_source.rs` | `b98689d7cf5e4a7c55c3cb65b7fe98642640bbbe` |
| `src/functional_pipelines_core.rs` | `2ff9a1d5146a2f693b205d667c236555ef89c423` |
| `src/module_link.rs` | `17fd38cf9bb8342b859d83acb4f6ad360ccd16e3` |
| `src/module_names.rs` | `2ba4cbd7e8b97710edb6333484d2cd9b1a9af0d0` |
| `src/main.rs` | `0479085f08990d03b89c49f8dbadb8d7b98465d8` |
| `stdlib/core/budget_growth_v2.atto` | `c42b30cbd7c417a27d9aa95941c9a27e3a7e1a87` |
| `stdlib/core/html_text_width_v1.atto` | `9ca030338f9d1010929fddab60a0c927a11c7784` |
| `stdlib/core/utf8_width_v1.atto` | `32d92d04bc6b59f690e1852cfb8a58c9c8003472` |
| `stdlib/alloc/string.atto` | `e901c2ed5e21a5b0a3a0b591df3c2cf2a78b1acc` |
| `stdlib/std/json_text_object.atto` | `099efad36e53995887f1a1d95acc2e900b4351c5` |

After synchronizing the root shared-library lock, reproducibly refresh using an authorized local source checkout:

    python3 tools/sync_from_cranelift.py /path/to/atto-source.cranelift 01c30777e277ecaac7c790f7fcf63bb33976035a .

Use the standalone Cargo manifest for graph and linker tests. This check does not assert that a backend emitted or executed native code.
