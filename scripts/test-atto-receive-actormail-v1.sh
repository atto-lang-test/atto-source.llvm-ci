#!/usr/bin/env bash
# receive(ActorMail<int>) admission on the native compiler: what compiles, what
# is refused, and that a refusal names its reason and emits no IR.
# Env: ATTOLANG_LLVMC = built oreslang-llvmc
set -euo pipefail
llvmc="${ATTOLANG_LLVMC:?set ATTOLANG_LLVMC to the built oreslang-llvmc}"
work="$(mktemp -d)"; trap 'rm -rf "$work"' EXIT
n=0
actor() { printf 'define actor Counter as\n%s\nend\n' "$1" >"$work/a.atto"; }
ok() { actor "$1"; n=$((n + 1)); "$llvmc" --target=host "$work/a.atto" >"$work/out" 2>"$work/err" || { echo "FAIL refused: $1"; cat "$work/err"; exit 1; }
  grep -q '^@atto_actor_Counter_abi_v1' "$work/out"; }
no() { local want="$1"; shift; actor "$1"; n=$((n + 1))
  if "$llvmc" "${2:---target=host}" "$work/a.atto" >"$work/out" 2>"$work/err"; then echo "FAIL accepted: $1"; exit 1; fi
  test ! -s "$work/out"; grep -qF -- "$want" "$work/err" || { echo "FAIL wrong reason, wanted '$want': $1"; cat "$work/err"; exit 1; }; }
P='let int total = 0;' Z='state { let int total: -3 val int step: 2 }' R='receive(ActorMail<int> m): void'
G='self.handle_state(critical-write |s| -> {'
ok "$P $R { return; }"
ok "$P $R { }"
ok "$P $R { self.total = m.value; self.total = self.total + 1; self.send(self.total * 2); return; }"
ok "$P receive(ActorMail<int> total2) -> void :: self.total = total2.value end"
ok "$Z $R { $G s.total = s.total + s.step + m.value; }); self.send(self.handle_state(critical-read |r| -> r.total)); return; }"
INGRESS=NATIVE_ACTOR_INGRESS_UNSUPPORTED
# the message
no "$INGRESS" "$P receive(int m): void { return; }"
no "$INGRESS" "$P receive(ActorMail<String> m): void { return; }"
no "$INGRESS" "$P receive(ActorMail<int> m, int x): void { return; }"
no "$INGRESS" "$P receive(self, ActorMail<int> m): void { return; }"
no "$INGRESS" "$P pub receive(ActorMail<int> m): void { return; }"
no E_ACTOR_MAIL_VALUE "$P $R { self.total = m; return; }"
no E_ACTOR_MAIL_VALUE "$P $R { self.total = m.sender; return; }"
no "message shadows field" "$P receive(ActorMail<int> total): void { return; }"
no "expected 'void'" "$P receive(ActorMail<int> m): int { return 1; }"
# plain fields
no "written as a member of self" "$P $R { self.total = total + 1; return; }"
no "unknown actor field" "$P $R { self.nope = 1; return; }"
no "unknown actor field" "$P $R { self.total = self.nope; return; }"
no "immutable or unknown actor field" "val int total = 0; $R { self.total = 1; return; }"
# sealed state
no E_SEALED "$Z $R { self.total = 1; return; }"
no E_SEALED "$Z $R { self.send(self.total); return; }"
no "written as a member of self" "$Z $R { self.send(total); return; }"
no "immutable or unknown actor field" "$Z $R { $G s.step = 1; }); return; }"
no "may not use self" "$Z $R { $G s.total = self.handle_state(critical-read |r| -> r.total); }); return; }"
no "expected critical-write" "$Z $R { self.handle_state(critical-read |s| -> { s.total = 1; }); return; }"
no "expected critical-read" "$Z $R { self.send(self.handle_state(critical-write |s| -> s.total)); return; }"
no "unknown" "$Z $R { $G s.total = 1; }); self.send(s.total); return; }"
no "requires an int literal" "state { let int total: 1 + 1 } $R { return; }"
no "requires sealed handle_state lowering" "state { let int total: 0 } pub fnc read(): int { return 1; }"
# order and effects
no "must be the last action" "$P $R { self.send(1); self.total = 2; return; }"
no "must be the last action" "$P $R { self.send(1); self.send(2); return; }"
no "$INGRESS" "$P $R { stdio.println(1); return; }"
no "$INGRESS" "$P $R { self.stop(); return; }"
no "$INGRESS" "$P $R { return; }" --target=wasm32
echo "ATTO_RECEIVE_ACTORMAIL_V1_PASS cases=$n"
