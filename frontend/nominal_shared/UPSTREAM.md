# Source frontend provenance

Source repository: `atto-lang/atto-source.cranelift` (authorized local Git checkout).
Pinned source commit: `3a44cf02a2ee62229663de635807b61dabc39554`.
Pinned source tree: `0fb768eebb092b700df741b1fd9edc7490b629fa`.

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
| `src/frontend/nominal.rs` | `1e9a3a45e85d188320a92935aad82ae83e6004e9` |
| `src/frontend/nominal_borrow_audit.rs` | `9263ca3c62084dba93fc08d40e4b96512d72833d` |
| `src/frontend/nominal_http.rs` | `08de86ef0c95131cacea37131177bbb1e9622d0b` |
| `src/frontend/nominal_nio.rs` | `ca7f0fac71c3ddc9318b079e11536dd4a342bb47` |
| `src/frontend/nominal_cli.rs` | `c4b2a6771c53f7a2aafd4cfd1fec1d2f565aa6e5` |
| `src/frontend/nominal_actor.rs` | `a77db639902ba58a9d72a83be7dc9adc49627442` |
| `src/frontend/nominal_generics.rs` | `557e0e6837ed7d3677655df386adcd9eb8900645` |
| `src/frontend/nominal_mail.rs` | `43889f90feb5a18e87f72c176939243c19b992bf` |
| `src/frontend/nominal_migration.rs` | `21536d8a1bb94b687c1d7772236170e0294d3366` |
| `src/frontend/nominal_migration_test.rs` | `ba56fa8a7bbbcdacad5f8d9332a10165b0f6f1ad` |
| `src/frontend/nominal_coverage.rs` | `8e4254d012ae43e22fb6afd1c43adf5f7a082ee5` |
| `src/frontend/nominal_enum.rs` | `722f2ea42f707f9bd77301532657b6e0657b528c` |
| `src/frontend/nominal_error.rs` | `1ce5e2bed36ff0b5a7a8e842611ee2d4975c276e` |
| `src/frontend/nominal_targets.rs` | `f53762b51dbae4b70b3406487d9c3d078a1fe870` |
| `src/frontend/nominal_stream.rs` | `0d6b2fc6edb149fc8d31e1e268cbd619207e8596` |
| `src/frontend/nominal_purity.rs` | `64eb72f1306f4ca9ef4d3b3fe214340c87bfdf1b` |
| `src/frontend.rs` | `363ca95cca98e7d14fd1543af3740acdf5b37e68` |
| `src/quoted_source.rs` | `b98689d7cf5e4a7c55c3cb65b7fe98642640bbbe` |
| `src/functional_pipelines_core.rs` | `2ff9a1d5146a2f693b205d667c236555ef89c423` |
| `src/module_link.rs` | `17fd38cf9bb8342b859d83acb4f6ad360ccd16e3` |
| `src/module_names.rs` | `802ac0bf8b9838d4040684ccaa7851c5f41076cc` |
| `src/main.rs` | `078b9a3349953cdc30e39f9c08479e9703d0086c` |
| `stdlib/core/budget_growth_v2.atto` | `c42b30cbd7c417a27d9aa95941c9a27e3a7e1a87` |
| `stdlib/core/html_text_width_v1.atto` | `9ca030338f9d1010929fddab60a0c927a11c7784` |
| `stdlib/core/utf8_width_v1.atto` | `32d92d04bc6b59f690e1852cfb8a58c9c8003472` |
| `stdlib/alloc/string.atto` | `e901c2ed5e21a5b0a3a0b591df3c2cf2a78b1acc` |
| `stdlib/std/json_text_object.atto` | `099efad36e53995887f1a1d95acc2e900b4351c5` |

After synchronizing the root shared-library lock, reproducibly refresh using an authorized local source checkout:

    python3 tools/sync_from_cranelift.py /path/to/atto-source.cranelift 3a44cf02a2ee62229663de635807b61dabc39554 .

Use the standalone Cargo manifest for graph and linker tests. This check does not assert that a backend emitted or executed native code.
