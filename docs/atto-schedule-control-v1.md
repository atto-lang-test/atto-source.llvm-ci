# Chosen schedules for programs under test

`ATTO_SCHEDULE_CONTROL=1 scripts/build-native-source-cli.sh GUEST.o OUT` links a
compiled program with a runtime that runs its turns in an order the caller
chooses, on a virtual clock, and writes down what each turn did. It is what
`atto test --race` in atto-test.rs runs. It works for the objects of both
atto-source.llvm and atto-source.cranelift, because they share this runtime.

    native-cli --schedule-plan PLAN --schedule-trace TRACE -- [program arguments]

The plan and trace formats are in
`src/main/cpp/oreslang/runtime/AttoScheduleControlV1.h`.

- The same plan gives the same trace, byte for byte.
- An empty plan gives the runtime's own order on one carrier.
- Exit 97 is a deadlock: main has not finished, and nothing can run, no timer
  is armed and no descriptor is watched. Exit 98 is the turn limit.
- An ordinary build contains none of this and refuses both options.

What it does not reach:

- Orders inside one turn. Two sends of main that have no `await` between them
  always arrive next to each other.
- Actors of the older kinds (pipe, unary). Their turns appear as `M` records
  without details.
- Memory races between carrier threads of the runtime itself. There is one
  carrier here; the ThreadSanitizer tests cover those.

Test: `node tests/schedule_control_v1.mjs --compiler atto-llvm`.
