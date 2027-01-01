# Thread pools of a compiled program

Tasks and actors share operating system threads, called carriers. Which carriers
depends on the kind of actor (atto-spec chapter 06 and runtime control loop v1,
section 5). All pools are in the one process of the program.

| What runs | Where |
| --- | --- |
| `main`, its tasks, shared actors | the shared pool: `--carriers N`, 4 by default |
| an `isolated` general actor | a pool of its own with one carrier, which runs nothing else |
| a native thread (`thread.create`) | a thread of its own: `--threads N`, 0 by default |
| an `untrusted` actor | only inside a tenant VM, whose host has carriers of its own. Both compilers refuse it in an ordinary program |

- One carrier is enough for an isolated actor, because the turns of an actor
  never overlap. It starts when the actor is spawned and ends with the actor. Its
  name is `own:` and the name of the actor.
- `--isolated-actors N` limits how many may live at once: 64 by default, 0 to
  1024. A spawn past the limit fails with `E_SPAWN_QUOTA`, which `trap!` can
  take. It never falls back to the shared pool.
- A message or a wake for an actor in another pool is queued there. The sender's
  carrier never runs the receiver's code. The `workers` supervisor hears of the
  end of an isolated child in the shared pool.
- A live upgrade cannot change whether an actor is isolated.
- With a schedule plan (`atto test --race`) everything runs on one carrier, also
  isolated actors, so that an order can be repeated.

Work on a carrier is cooperative: it goes on until it waits. Every sleep ends the
turn, also `process.sleep_async(0)`, so a loop can use that to let others run.

A pool keeps one kind of work from holding up another. It is not a security
boundary: see `NativeOresVM.h` and the tenant VM documents for that.

When `main` returns, its unfinished tasks are cancelled and end, with their
cleanup, and then its actors finish. This does not change the result of `main`.
A task that failed without anybody awaiting it makes the program end with status
1 and a message.

Tests: `scripts/test-native-programs.sh` in atto-source.cranelift, with the
suites `actor-pools-v1` and `tasks-v1`.
