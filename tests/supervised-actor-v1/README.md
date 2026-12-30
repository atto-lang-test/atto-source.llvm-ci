# Supervised integer actors on LLVM

Build with `cargo build --locked --bin atto-llvm` and put Clang on PATH. Run
`cargo test --locked --test supervised_actor_v1` on Linux x86-64 or supply an
absolute `ATTO_LLVM_COMPILER` path and run `sh check.sh ./run.sh` here.
The four shared files are copied from atto-platform-conformance PR 2472,
commit af9f61ce07ea0907fefa20d8df91a630b6b89e35.

The explicit hosted mode `atto-llvm source.atto -o guest --supervised-actor-v1`
accepts the bounded supervised profile from atto-source.cranelift PR 1175.
The usual frontend and check-only behavior remain unchanged. With
`--emit-llvm`, link the IR with `runtime/supervised_actor_v1.c` and `-pthread`.
This translation unit includes the existing actor runtime.

A trusted root owns up to eight children, accepts both supervisor spellings,
and submits one integer to each real pthread mailbox. The generated receive
computes a checked signed addition on the delivered value. It closes the
mailbox and publishes a copied reply. Only the root waits for lifecycle
events. Completion traces follow physical join and cleanup. A failed spawn
drains the children already started and returns failure without publishing
an answer.

The profile provides a hosted root and one invocation per child. It does
not test parallel receives, general async lowering, recovery, cross-node
routing or concurrent shutdown. Serial and ordinary fixtures have the same
single-consumer scheduling in this runtime.

The linked program reads `ATTO_WORKERS_MAX_CHILDREN` at startup. The default
is eight children. A single ASCII digit from 1 through 8 sets a smaller or
equal limit. Invalid values produce `E_SPAWN_POLICY`. If the entire chain
cannot fit, the root exits with status 1 and `E_SPAWN_QUOTA` before starting
any child. This cap applies to one closed group and counts children only.
