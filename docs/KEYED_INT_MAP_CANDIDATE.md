# LLVM IntMap keyed comparison

`atto.alloc/map` lives in `stdlib/alloc/map.atto` and needs an explicit allocator provider. It is an integer map, not generic Map support. Chain scans visit live nodes only, are bounded by the entry count, and allocate no temporary collections. `eq` and `neq` are scalar value comparisons. The older `stdlib/policy/alloc/map.atto` is not in the active library manifest; it is kept for existing references.

## Native status

The native compiler compiles and runs the module. These guests link the record, string and array runtimes and exit 42 at `-O0` and `-O2`:

- `tests/atto_libraries/llvm_alloc_map.atto`: every value returned by `try_insert`, `get` and `remove`, plus capacity and slot reuse. It runs in `tests/atto_libraries_v1.py`.
- `tests/atto_libraries/llvm_alloc_map_keyed.atto`: the two-map predicates. It runs in the same script.
- `tests/fixtures/alloc-collections-v1/map.atto` and `map-keyed.atto`, and the two `map-keyed-native-*` variants, which spell out the owner type as `map.IntMap`.

`try_insert` returns `Result<Option<int>, String>`: `Ok(None)` for a new key, `Ok(Some(previous))` for a replaced value, and `Err("CapacityExceeded")` when the map is full.

## Nested Option and Result

The native compiler supports one nested level with a scalar inner payload, such as `Result<Option<int>, String>` or `Option<Option<int>>`. Queries, `unwrap` and `expect` work on the outer value. These stay rejected:

- a second nested level, a class inside the inner value, and `Result<_, Error>` at either level;
- `unwrap_or` and `match` payload bindings on the outer value;
- nested values in a program with actors;
- the `name: Option<Option<T>>` spelling of a local, which has its own diagnostic. Write the type first.
