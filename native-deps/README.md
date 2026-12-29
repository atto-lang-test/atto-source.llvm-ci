# Native scalar AOT preview for Linux

This is a standalone LLVM emitter using the checked JS scalar frontend.
It does not change the standard C++ compiler or enable general FFI.
The frontend resolves one native import, two i64 literals and a single
return call. The emitter embeds the approved package, export, image digest
and checked operands in LLVM IR. The linked launcher rechecks the host's
grant and replaces itself with the package manager. That manager revalidates
the local graph before starting the sealed helper. The process prints the
i64 result on success and returns a separate status code.

Use Node 22+, LLVM 19 llc, a C compiler and the following checkouts.

- atto-source.js PR 1387 with lowerNativeMain and native-host.node.mjs
- atto-package.rs PR 6 built with cargo build --locked --release
- atto-native-deps-abi.c PR 2 built with make archive

Run from this repository with absolute paths.

```sh
LLC=llc-19 sh native-deps/check.sh \
  /absolute/atto-source.js/src/compiler.mjs \
  /absolute/atto-package.rs/target/release/atto-package \
  /absolute/atto-native-deps-abi.c
```

The test derives a digest from its local fixture only. In deployment, use a
trusted digest for the target. Keep the frontend, launcher, arguments, project
snapshot, helper, system libraries and store under host control. Tenant VMs
must never receive executable access. AOT execution is a blocking process
replacement for a standalone main. There is no actor scheduler integration,
general shared-library sandbox, or compiler ownership proof for C internals.
