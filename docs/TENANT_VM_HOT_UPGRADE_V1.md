# Hot upgrade of a tenant's actors

`TenantVmHost::upgrade` gives the actors of a running tenant another version of their code, inside the same process and
the same tenant VM. They keep their references, their queued mail and the state of their last committed turn.

## What happens

1. The host loads the new version as it loaded the first one, with the same digest check.
2. The tenant is held: no new turn of it starts. Messages are still accepted and wait. Other tenants are not affected.
3. The caller waits for the turns in progress, up to the time it gave. If that is not enough, the status is `Busy`.
4. The new code must fit (see below), and all new memory is reserved. Until here nothing has changed.
5. All actors switch together, so no actor runs old code once another one runs new code.
6. An actor's memory is cleared just before its next turn, and its state is loaded from its stored bytes. Its starting hook
   does not run again. It does after a later restart.

Going back to an earlier version is another upgrade.

## What has to fit

A library says it in a second symbol, `atto_vm_guest_contract`: for each kind a digest of its interface, one of the form of
its state, and where the host tells it that it was taken over.

| Status | Reason |
| --- | --- |
| `NoContract` | One of the versions has no contract, or one that contradicts its module |
| `InterfaceChanged` | A kind has another interface, is gone, has another number, or takes smaller messages |
| `StateChanged` | A kind with a live actor keeps its state in another form |
| `HeapBudget` | The tenant's limit does not hold the new memory. Actors whose size changes need the old and the new at once |
| `Busy` | A turn did not end in time, or another upgrade is under way |

New kinds may be added after the old ones.

## Actors without state to take over

`main` is one. Such an actor stays on its old code until it ends, and `left` counts them. The old library then stays loaded
until the tenant ends. Otherwise it is unloaded when `upgrade` returns.

## Not there yet

- `atto-lower-guest` does not write contracts, so libraries that it makes are refused with `NoContract`.
- The C API, and with it the other host languages, does not offer upgrades.
- State whose form changed is refused. There are no `upgrade from` blocks here.
- Mail must have the same types in both versions. Chapter 27 lets old mail finish on the old code.
- This does not change which tenants may run untrusted code. The same admission applies to every version.
