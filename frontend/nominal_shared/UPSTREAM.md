# Source frontend provenance

Source repository: `atto-lang/atto-source.cranelift` (authorized local Git checkout).
Pinned source commit: `e24f779c520463c3504d95374e14b298dd38cabb`.
Pinned source tree: `d4e17e845a10e7bdb760de01c10f0e69125d47d4`.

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
| `src/frontend/nominal.rs` | `57e1b030516404a1770df4c1670616b8b639655a` |
| `src/frontend/nominal_borrow_audit.rs` | `9263ca3c62084dba93fc08d40e4b96512d72833d` |
| `src/frontend/nominal_http.rs` | `08de86ef0c95131cacea37131177bbb1e9622d0b` |
| `src/frontend/nominal_nio.rs` | `ca7f0fac71c3ddc9318b079e11536dd4a342bb47` |
| `src/frontend/nominal_cli.rs` | `c4b2a6771c53f7a2aafd4cfd1fec1d2f565aa6e5` |
| `src/frontend/nominal_actor.rs` | `a77db639902ba58a9d72a83be7dc9adc49627442` |
| `src/frontend/nominal_generics.rs` | `557e0e6837ed7d3677655df386adcd9eb8900645` |
| `src/frontend/nominal_mail.rs` | `43889f90feb5a18e87f72c176939243c19b992bf` |
| `src/frontend/nominal_migration.rs` | `79f9464930aecfd89b7557082576db3d76e8cccc` |
| `src/frontend/nominal_migration_test.rs` | `ba56fa8a7bbbcdacad5f8d9332a10165b0f6f1ad` |
| `src/frontend/nominal_coverage.rs` | `44d54a8fde3ae5de3767527b73e4fc6036cb1c85` |
| `src/frontend/nominal_enum.rs` | `b4453bd23f99ea94ae5d05c76e00e9ca8d1c6136` |
| `src/frontend/nominal_error.rs` | `1ce5e2bed36ff0b5a7a8e842611ee2d4975c276e` |
| `src/frontend/nominal_targets.rs` | `f53762b51dbae4b70b3406487d9c3d078a1fe870` |
| `src/frontend/nominal_stream.rs` | `0d6b2fc6edb149fc8d31e1e268cbd619207e8596` |
| `src/frontend/nominal_purity.rs` | `e1b05458ddf85a99a12e77373744a9365cea11d3` |
| `src/frontend.rs` | `2f768bcb05b620face5fe096f8a702341af5c52d` |
| `src/quoted_source.rs` | `b98689d7cf5e4a7c55c3cb65b7fe98642640bbbe` |
| `src/functional_pipelines_core.rs` | `caff82a921c5c764adb465e0a1642af627495d16` |
| `src/module_link.rs` | `c4c75f5247bd9cda9bfed60f1456111f821bb976` |
| `src/module_names.rs` | `802ac0bf8b9838d4040684ccaa7851c5f41076cc` |
| `src/main.rs` | `e47ad074110ac73e74eb4ed30bb834cc675dd5b5` |
| `stdlib/core/budget_growth_v2.atto` | `c42b30cbd7c417a27d9aa95941c9a27e3a7e1a87` |
| `stdlib/core/html_text_width_v1.atto` | `9ca030338f9d1010929fddab60a0c927a11c7784` |
| `stdlib/core/utf8_width_v1.atto` | `32d92d04bc6b59f690e1852cfb8a58c9c8003472` |
| `stdlib/alloc/string.atto` | `e901c2ed5e21a5b0a3a0b591df3c2cf2a78b1acc` |
| `stdlib/std/json_text_object.atto` | `099efad36e53995887f1a1d95acc2e900b4351c5` |

The allocation String source matches atto-common-source `5eea9d7378d4d8d05a06d4413060a72c02e872f4`, SHA-256 `d195cf2965d8170206b0aa400a6a50fbc53d1dd9e4da16c8739f432aab9dae47`.

The JSON text object source matches atto-common-source `5eea9d7378d4d8d05a06d4413060a72c02e872f4`, SHA-256 `e7a64d0e2f6acce55df7e35a19a569ee7711e408a0811e5b89517e6d381f5fee`.

After synchronizing the root shared-library lock, reproducibly refresh using an authorized local source checkout:

    python3 tools/sync_from_cranelift.py /path/to/atto-source.cranelift e24f779c520463c3504d95374e14b298dd38cabb . --alloc-string-source 5eea9d7378d4d8d05a06d4413060a72c02e872f4 --json-text-source 5eea9d7378d4d8d05a06d4413060a72c02e872f4

Use the standalone Cargo manifest for graph and linker tests. This check does not assert that a backend emitted or executed native code.
