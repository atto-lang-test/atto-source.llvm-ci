# Experimental native select guest path

From the LLVM checkout, use Node 22+, LLVM 19 llc, and a C++20 compiler.
The frontend checkout needs the structured lowerLiveSelectV1 export in
atto-source.js #1391. The fixture checkout needs the 27-case typed-v1
manifest in atto-platform-conformance #2461.

```sh
node tools/select-v1/test.mjs ../atto-source.js ../atto-platform-conformance/fixtures/select-plans/typed-v1
```

Use LLC and CXX to specify the executables. For a single input run

```sh
node tools/select-v1/emit.mjs ../atto-source.js input.atto >guest.ll &&
llc -filetype=obj -relocation-model=pic guest.ll -o guest.o &&
g++ -std=c++20 -O1 -pthread -Isrc/main/cpp tools/select-v1/runtime.cpp guest.o -o guest &&
./guest
```

The emitter consumes the checked structured frontend directly. Each guest
has an LLVM entry point and separate functions for arm projections. Branches
guard reads and arithmetic. The trusted C++ ABI uses NativeDynamicI64ReadPlan
and one owner thread. It prints the full signed result. No JS runtime is
linked into the guest. Each draft publishes once. A receipt resolves its
projection by plan, version and key. All pending handles drain after a
mutation before a later cancellation can run. Contending invocations are
scanned in creation order, which can differ from JS subscription order.
This harness retains projection history for the bounded lifetime of main.

Scope is the straight-line copy-only frontend with capacity-one buffered
channels, groups of two or three, 64 outstanding continuations, and zero
delay only. A private closed channel models a continuously ready zero timer.
An unresolved join with no internal producer fails. No external producers,
actor scheduler suspension, unbuffered rendezvous, nonzero deadlines,
ownership transfers or production compiler integration are claimed.
