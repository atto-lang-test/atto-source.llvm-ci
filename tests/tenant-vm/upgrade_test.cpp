// Hot upgrade of a tenant's actors, with real libraries. Run one case by name: tenant_vm_upgrade_test LIBRARIES... [case]
#include "oreslang/runtime/TenantVm.hpp"
#include "oreslang/runtime/TenantVmGuestLoader.hpp"
#include "upgrade_guest.h"

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <thread>
#include <vector>

using namespace oreslang::runtime::vm;
using Bytes = std::vector<std::uint8_t>;
using Ms = std::chrono::milliseconds;

namespace {
std::atomic<int> failures{0};
#define CHECK(c) do { if (!(c)) { std::fprintf(stderr, "  FAIL line %d: %s\n", __LINE__, #c); ++failures; } } while (0)
#define CHECK_EQ(a, b) do { const long long va = static_cast<long long>(a), vb = static_cast<long long>(b); \
    if (va != vb) { std::fprintf(stderr, "  FAIL line %d: %s is %lld, want %lld\n", __LINE__, #a, va, vb); ++failures; } } while (0)
#define CHECK_STATUS(actual, want) do { const Status va = (actual); \
    if (va != (want)) { std::fprintf(stderr, "  FAIL line %d: got %s, want %s\n", __LINE__, to_string(va), to_string(want)); ++failures; } } while (0)

const Ms patient{20000};
std::vector<std::string> libraries; // version 1, 2, and 3, which needs more memory

GuestVersion loaded(std::size_t number) {
    const std::string& path = libraries.at(number - 1);
    std::ifstream in(path, std::ios::binary);
    const std::string bytes{std::istreambuf_iterator<char>(in), {}};
    LoadedGuest guest = load_guest_library(path, sha256_hex(bytes.data(), bytes.size()));
    if (!guest.error.empty() || !guest.contract) {
        std::fprintf(stderr, "cannot load %s: %s\n", path.c_str(), guest.error.c_str());
        std::exit(1);
    }
    return {guest.module, guest.owner, guest.contract};
}

// The same, loaded once: macOS takes long to check a new library.
GuestVersion version(std::size_t number) {
    static const GuestVersion all[] = {loaded(1), loaded(2), loaded(3)};
    return all[number - 1];
}

// A version with something changed about it. It owns the changed tables.
struct Changed {
    std::vector<OresVmGuestKind> kinds;
    std::vector<AttoVmKindContract> contracts;
    std::shared_ptr<const void> library;
    OresVmGuestModule module{};
    AttoVmGuestContract contract{};
};
template <class Change>
GuestVersion changed(std::size_t number, Change change) {
    const GuestVersion from = version(number);
    auto all = std::make_shared<Changed>();
    all->library = from.module_owner;
    all->kinds.assign(from.module->kinds, from.module->kinds + from.module->kind_count);
    all->contracts.assign(from.contract->kinds, from.contract->kinds + from.contract->kind_count);
    change(*all);
    all->module = {ORES_VM_GUEST_ABI_VERSION, static_cast<std::uint32_t>(all->kinds.size()), all->kinds.data()};
    all->contract = {ATTO_VM_CONTRACT_VERSION, static_cast<std::uint32_t>(all->contracts.size()), all->contracts.data()};
    return {&all->module, all, &all->contract};
}

Bytes message(std::int64_t what, std::int64_t a = 0, std::int64_t b = 0) {
    const std::int64_t words[] = {what, a, b};
    Bytes out(sizeof words);
    std::memcpy(out.data(), words, sizeof words);
    return out;
}
Tally told(const TurnResult& result) {
    Tally tally{};
    tally.version = -1;
    if (result.status == Status::Ok && result.payload.size() == sizeof tally) std::memcpy(&tally, result.payload.data(), sizeof tally);
    return tally;
}

struct Tenant {
    TenantVmHost& host;
    VmHandle vm;
    Tenant(TenantVmHost& h, GuestVersion code, const std::string& id = "t", VmLimits limits = {}) : host(h) {
        VmSpec spec;
        spec.tenant_id = id;
        spec.module = code.module;
        spec.module_owner = std::move(code.module_owner);
        spec.contract = code.contract;
        spec.limits = limits;
        spec.limits.turn_deadline_ms = 5000;
        spec.limits.restart_backoff_ms = 0;
        spec.limits.mailbox_capacity = 4096;
        auto opened = host.open(std::move(spec));
        CHECK_STATUS(opened.status, Status::Ok);
        vm = opened.handle;
    }
    VmActor spawn(std::uint32_t kind = KIND_TALLY) {
        auto spawned = host.spawn_actor(vm, kind);
        CHECK_STATUS(spawned.status, Status::Ok);
        return spawned.actor;
    }
    Tally ask(const VmActor& actor, std::int64_t what, std::int64_t a = 0, std::int64_t b = 0) {
        const auto result = host.call(actor, message(what, a, b)).get();
        CHECK_STATUS(result.status, Status::Ok);
        return told(result);
    }
    VmUpgradeResult upgrade(GuestVersion next, Ms patience = patient) { return host.upgrade(vm, std::move(next), patience); }
    void until_running(std::size_t turns) {
        for (int i = 0; i < 20000 && host.snapshot(vm).running != turns; ++i) std::this_thread::sleep_for(Ms(1));
        CHECK_EQ(host.snapshot(vm).running, turns);
    }
    void until_upgrading() {
        for (int i = 0; i < 20000 && !host.snapshot(vm).upgrading; ++i) std::this_thread::sleep_for(Ms(1));
        CHECK(host.snapshot(vm).upgrading);
    }
};

void actors_go_on_with_the_new_code() {
    TenantVmHost host;
    Tenant t(host, version(1));
    const VmActor a = t.spawn(), fresh = t.spawn();
    CHECK_EQ(t.ask(a, TALLY_ADD, 5).version, 1);
    CHECK_EQ(host.snapshot(t.vm).code_generation, 1);
    const auto done = t.upgrade(version(2));
    CHECK_STATUS(done.status, Status::Ok);
    CHECK_EQ(done.switched, 2);
    CHECK_EQ(done.left, 0);
    CHECK_EQ(done.code_generation, 2);
    const Tally after = t.ask(a, TALLY_ADD, 7);
    CHECK_EQ(after.version, 2);
    CHECK_EQ(after.total, 12);
    CHECK_EQ(after.starts, 1); // not again
    CHECK_EQ(after.dirty, 0);  // nothing of what the old code left in memory
    CHECK_EQ(t.ask(fresh, TALLY_ADD, 1).starts, 1); // it had never run, so it starts now
    // A restart goes back to the last turn, on the new code.
    CHECK_STATUS(host.call(a, message(TALLY_ADD_THEN_TRAP, 100)).get().status, Status::ActorRestarted);
    const Tally restarted = t.ask(a, TALLY_READ);
    CHECK_EQ(restarted.version, 2);
    CHECK_EQ(restarted.total, 12);
    CHECK_EQ(restarted.starts, 2);
    // Nor does the hook run again for an actor that had no turn on the code between.
    CHECK_STATUS(t.upgrade(version(1)).status, Status::Ok);
    CHECK_STATUS(t.upgrade(version(2)).status, Status::Ok);
    CHECK_EQ(t.ask(a, TALLY_READ).starts, 2);
    CHECK_EQ(t.ask(fresh, TALLY_READ).starts, 1);
    // Back is one more upgrade.
    CHECK_EQ(t.upgrade(version(1)).code_generation, 5);
    CHECK_EQ(t.ask(a, TALLY_ADD, 1).version, 1);
    CHECK_EQ(t.ask(a, TALLY_READ).total, 13);
    CHECK_EQ(host.snapshot(t.vm).code_generation, 5);
}

void a_restart_right_after_the_switch_loses_nothing() {
    TenantVmHost host;
    Tenant t(host, version(1));
    const VmActor a = t.spawn();
    t.ask(a, TALLY_ADD, 5);
    CHECK_STATUS(t.upgrade(version(2)).status, Status::Ok);
    CHECK_STATUS(host.call(a, message(TALLY_ADD_THEN_TRAP, 100)).get().status, Status::ActorRestarted);
    const Tally now = t.ask(a, TALLY_READ);
    CHECK_EQ(now.total, 5);
    CHECK_EQ(now.version, 2);
    CHECK_EQ(now.dirty, 0);
}

void waiting_mail_goes_to_the_new_code_in_order() {
    TenantVmHost host;
    Tenant t(host, version(1));
    const VmActor busy = t.spawn(), a = t.spawn();
    t.ask(a, TALLY_ADD, 1);
    auto spinning = host.call(busy, message(TALLY_SPIN)); // until its deadline, and the upgrade waits for it
    t.until_running(1);
    std::atomic<bool> returned{false};
    std::thread upgrading([&] {
        CHECK_STATUS(t.upgrade(version(2)).status, Status::Ok);
        returned = true;
    });
    t.until_upgrading();
    std::vector<std::future<TurnResult>> waiting;
    for (int i = 1; i <= 10; ++i) waiting.push_back(host.call(a, message(TALLY_ADD, 1)));
    CHECK(!returned);
    CHECK_STATUS(t.upgrade(version(2)).status, Status::Busy); // one at a time
    CHECK_STATUS(spinning.get().status, Status::ActorRestarted);
    for (int i = 1; i <= 10; ++i) {
        const Tally reply = told(waiting[i - 1].get());
        CHECK_EQ(reply.version, 2);
        CHECK_EQ(reply.total, 1 + i);
    }
    upgrading.join();
}

void an_impatient_upgrade_changes_nothing() {
    TenantVmHost host;
    Tenant t(host, version(1));
    const VmActor busy = t.spawn(), a = t.spawn();
    auto spinning = host.call(busy, message(TALLY_SPIN));
    t.until_running(1);
    GuestVersion next = loaded(2);
    const std::weak_ptr<const void> library = next.module_owner;
    CHECK_STATUS(t.upgrade(std::move(next), Ms(20)).status, Status::Busy);
    CHECK(library.expired());
    CHECK_EQ(t.ask(a, TALLY_ADD, 1).version, 1); // it runs while the other one still spins
    CHECK_EQ(host.snapshot(t.vm).code_generation, 1);
    spinning.get();
    CHECK_STATUS(t.upgrade(version(2), Ms(0)).status, Status::Ok); // nothing to wait for
}

void other_tenants_do_not_wait() {
    HostLimits two;
    two.carriers = 2;
    TenantVmHost host(two);
    Tenant t(host, version(1)), other(host, version(1), "other");
    const VmActor busy = t.spawn(), b = other.spawn();
    auto spinning = host.call(busy, message(TALLY_SPIN));
    t.until_running(1);
    for (int i = 0; i < 100; ++i) host.call(t.spawn(), message(TALLY_ADD, 1));
    std::atomic<bool> returned{false};
    std::thread upgrading([&] {
        CHECK_STATUS(t.upgrade(version(2)).status, Status::Ok);
        returned = true;
    });
    t.until_upgrading();
    int answered = 0;
    while (!returned) {
        CHECK_EQ(other.ask(b, TALLY_ADD, 1).version, 1);
        ++answered;
    }
    CHECK(answered > 10);
    upgrading.join();
    spinning.get();
}

void what_does_not_fit_is_refused() {
    TenantVmHost host;
    VmLimits limits;
    limits.heap_bytes = 1 << 20;
    Tenant t(host, version(1), "t", limits);
    const VmActor a = t.spawn(), together = t.spawn(KIND_TOGETHER), main = t.spawn(KIND_MAIN);
    t.ask(a, TALLY_ADD, 5);
    const auto before = host.snapshot(t.vm);
    const auto refused = [&](Status want, std::uint32_t kind, GuestVersion next) {
        const auto result = t.upgrade(std::move(next));
        CHECK_STATUS(result.status, want);
        CHECK_EQ(result.kind, kind);
        const Tally now = t.ask(a, TALLY_ADD, 0);
        CHECK_EQ(now.version, 1);
        CHECK_EQ(now.total, 5);
        CHECK_EQ(now.starts, 1);
        CHECK_EQ(host.snapshot(t.vm).used_bytes, before.used_bytes);
        CHECK_EQ(host.snapshot(t.vm).code_generation, 1);
    };
    const auto none = [](Changed&) {};
    GuestVersion silent = version(2);
    silent.contract = nullptr;
    refused(Status::NoContract, 0, silent);
    refused(Status::NoContract, 0, changed(2, [](Changed& c) { c.contracts.pop_back(); }));
    refused(Status::NoContract, 0, changed(2, [](Changed& c) { c.contracts[KIND_MAIN].state_digest[9] = 1; })); // it stores nothing
    refused(Status::NoContract, 0, changed(2, [](Changed& c) { c.contracts[KIND_TALLY].taken_over_at = 2; }));
    refused(Status::NoContract, 0, changed(2, [](Changed& c) { c.contracts[KIND_TALLY].taken_over_at = c.kinds[KIND_TALLY].instance_bytes; }));
    refused(Status::InvalidArgument, 0, {});
    refused(Status::InvalidArgument, 0, changed(2, [](Changed& c) { c.kinds[KIND_MAIN].flags = 64; }));
    refused(Status::InterfaceChanged, KIND_TOGETHER, changed(2, [](Changed& c) { c.contracts[KIND_TOGETHER].interface_digest[31] = 1; }));
    refused(Status::InterfaceChanged, KIND_MAIN, changed(2, [](Changed& c) { c.contracts.pop_back(); c.kinds.pop_back(); }));
    refused(Status::InterfaceChanged, KIND_TALLY, changed(2, [](Changed& c) { c.kinds[KIND_TALLY].scratch_bytes -= 8; }));
    refused(Status::StateChanged, KIND_TALLY, changed(2, [](Changed& c) { c.contracts[KIND_TALLY].state_digest[31] = 1; }));
    refused(Status::StateChanged, KIND_TALLY, changed(2, [](Changed& c) { c.contracts[KIND_TALLY].state_digest[0] = 0; }));
    refused(Status::StateChanged, KIND_TOGETHER, changed(2, [](Changed& c) { c.kinds[KIND_TOGETHER].stored_bytes = 16; }));
    // The first actor would fit, and has to give back what it got.
    refused(Status::HeapBudget, KIND_TOGETHER, changed(2, [](Changed& c) {
        c.kinds[KIND_TALLY].state_bytes *= 2;
        c.kinds[KIND_TOGETHER].state_bytes = 1 << 20;
    }));
    refused(Status::HeapBudget, KIND_TOGETHER, changed(2, [](Changed& c) { c.kinds[KIND_TOGETHER].instance_bytes = 1 << 20; }));
    // Form of state matters only where there is state. And there can be more kinds than before.
    host.stop_actor(together);
    host.stop_actor(main);
    CHECK_STATUS(t.upgrade(changed(2, [](Changed& c) {
        c.contracts[KIND_TOGETHER].state_digest[31] = 1;
        c.kinds.push_back(c.kinds[KIND_TALLY]);
        c.contracts.push_back(c.contracts[KIND_TALLY]);
    })).status, Status::Ok);
    CHECK_EQ(t.ask(t.spawn(3), TALLY_ADD, 1).version, 2);
    CHECK_STATUS(t.upgrade(changed(1, none)).status, Status::InterfaceChanged); // it would lose one

    // A version that cannot be upgraded.
    GuestVersion closed = version(1);
    closed.contract = nullptr;
    Tenant u(host, closed, "u");
    CHECK_STATUS(u.upgrade(version(2)).status, Status::NoContract);
}

// A version that lacks the last kinds fits once no actor needs them.
void the_last_kind_can_go() {
    TenantVmHost host;
    const auto with_guard = [](Changed& c) {
        c.kinds.push_back(c.kinds[KIND_TALLY]);
        c.contracts.push_back(c.contracts[KIND_TALLY]);
        c.contracts.back().interface_digest[0] = 4;
    };
    const std::uint32_t guard = KIND_MAIN + 1;
    const GuestVersion two = version(1), three = changed(2, with_guard);
    const GuestVersion other = changed(3, [&](Changed& c) { with_guard(c); c.contracts.back().interface_digest[0] = 5; });
    CHECK_STATUS(check_upgrade(two, three).status, Status::Ok);
    CHECK_STATUS(check_upgrade(three, two).status, Status::Ok);
    CHECK_STATUS(check_upgrade(three, other).status, Status::InterfaceChanged);
    CHECK_EQ(check_upgrade(three, other).kind, guard);

    Tenant t(host, two);
    const VmActor a = t.spawn(), early_main = t.spawn(KIND_MAIN);
    const auto refused = [&] {
        const auto before = host.snapshot(t.vm);
        const auto result = t.upgrade(two);
        CHECK_STATUS(result.status, Status::InterfaceChanged);
        CHECK_EQ(result.kind, guard);
        CHECK_EQ(host.snapshot(t.vm).used_bytes, before.used_bytes);
        CHECK_EQ(host.snapshot(t.vm).code_generation, before.code_generation);
        CHECK_EQ(t.ask(a, TALLY_ADD, 1).version, 2);
    };
    for (int round = 0; round < 3; ++round) {
        CHECK_STATUS(host.spawn_actor(t.vm, guard).status, Status::BadKind);
        CHECK_STATUS(t.upgrade(three).status, Status::Ok);
        const VmActor added = t.spawn(guard);
        CHECK_EQ(t.ask(added, TALLY_ADD, 7).total, 7); // not what an earlier one had
        refused();
        // One that stops still does the work it has.
        std::vector<std::future<TurnResult>> waiting;
        for (int i = 0; i < 50; ++i) waiting.push_back(host.call(added, message(TALLY_ADD, 1)));
        CHECK_STATUS(host.stop_actor(added), Status::Ok);
        for (auto& reply : waiting) CHECK_STATUS(reply.get().status, Status::Ok);
        // This main could start one, and the early one cannot.
        const VmActor main = t.spawn(KIND_MAIN);
        refused();
        CHECK_STATUS(host.stop_actor(main), Status::Ok);
        ServiceQueue queue;
        const auto service = host.spawn_service(t.vm, guard, queue, 1);
        CHECK_STATUS(service.status, Status::Ok);
        refused();
        CHECK_STATUS(host.stop_actor(service.actor), Status::Ok);
        const auto back = t.upgrade(two);
        CHECK_STATUS(back.status, Status::Ok);
        CHECK_EQ(back.left, 1);
        CHECK_EQ(t.ask(a, TALLY_READ).version, 1);
        CHECK_EQ(t.ask(a, TALLY_READ).total, 3 * (round + 1));
        CHECK_STATUS(host.call(added, message(TALLY_READ)).get().status, Status::UnknownActor);
    }
    CHECK_EQ(told(host.call(early_main, message(0)).get()).version, 1);

    // One that stayed on the code with the kind, two versions later.
    Tenant u(host, three, "u");
    const VmActor main = u.spawn(KIND_MAIN);
    CHECK_STATUS(u.upgrade(changed(1, with_guard)).status, Status::Ok);
    CHECK_STATUS(u.upgrade(two).status, Status::InterfaceChanged);
    CHECK_STATUS(host.stop_actor(main), Status::Ok);
    CHECK_STATUS(u.upgrade(two).status, Status::Ok);
}

void memory_of_another_size() {
    TenantVmHost host;
    Tenant t(host, version(1));
    std::vector<VmActor> actors;
    for (int i = 0; i < 20; ++i) {
        actors.push_back(t.spawn());
        t.ask(actors.back(), TALLY_ADD, i);
    }
    const auto before = host.snapshot(t.vm);
    for (int round = 0; round < 50; ++round) { // the memory of the version before is used again
        CHECK_STATUS(t.upgrade(version(3)).status, Status::Ok);
        CHECK(host.snapshot(t.vm).used_bytes > before.used_bytes);
        for (int i = 0; i < 20; ++i) {
            const Tally now = t.ask(actors[i], TALLY_ADD, 1);
            CHECK_EQ(now.version, 3);
            CHECK_EQ(now.total, i + round + 1);
            CHECK_EQ(now.starts, 1);
            CHECK_EQ(now.dirty, 0);
        }
        CHECK_STATUS(t.upgrade(version(1)).status, Status::Ok);
        CHECK_EQ(host.snapshot(t.vm).used_bytes, before.used_bytes);
    }
    CHECK(host.snapshot(t.vm).committed_bytes < before.committed_bytes + (std::uint64_t{20} << 20));
}

void parallel_turns_switch_together() {
    TenantVmHost host;
    Tenant t(host, version(1));
    const VmActor actor = t.spawn(KIND_TOGETHER);
    std::int64_t sent = 0;
    for (int round = 0; round < 20; ++round) {
        std::vector<std::future<TurnResult>> replies;
        for (int i = 0; i < 200; ++i, ++sent) replies.push_back(host.call(actor, message(0, 1)));
        CHECK_STATUS(t.upgrade(version(round % 2 ? 1 : 2)).status, Status::Ok);
        for (auto& reply : replies) CHECK(told(reply.get()).version > 0);
        const Tally now = told(host.call(actor, message(0, 0)).get());
        CHECK_EQ(now.version, round % 2 ? 1 : 2);
        CHECK_EQ(now.total, sent);
        CHECK(now.by_new <= 201); // what it counts in the cage began again
    }
}

void main_stays_on_its_code_and_keeps_it_loaded() {
    TenantVmHost host;
    GuestVersion first = loaded(1);
    const std::weak_ptr<const void> first_library = first.module_owner;
    Tenant t(host, std::move(first));
    const VmActor main = t.spawn(KIND_MAIN), a = t.spawn();
    GuestVersion second = loaded(2);
    const std::weak_ptr<const void> second_library = second.module_owner;
    auto done = t.upgrade(std::move(second));
    CHECK_STATUS(done.status, Status::Ok);
    CHECK_EQ(done.switched, 1);
    CHECK_EQ(done.left, 1);
    done = t.upgrade(version(1));
    CHECK_EQ(done.left, 1); // still the same one
    CHECK(!first_library.expired());
    CHECK(second_library.expired()); // nobody had stayed on that one, so it is gone when upgrade() returns
    CHECK_STATUS(t.upgrade(version(2)).status, Status::Ok);
    CHECK_EQ(told(host.call(main, message(0)).get()).version, 1);
    CHECK_EQ(told(host.call(t.spawn(KIND_MAIN), message(0)).get()).version, 2);
    CHECK_EQ(t.ask(a, TALLY_ADD, 1).version, 2);
    host.kill(t.vm);
    host.wait_closed(t.vm);
    for (int i = 0; i < 5000 && !first_library.expired(); ++i) std::this_thread::sleep_for(Ms(1)); // a carrier can hold the VM a little longer
    CHECK(first_library.expired());
}

void services_stay_who_they_are() {
    TenantVmHost host;
    ServiceQueue queue;
    Tenant t(host, version(1));
    const VmActor a = t.spawn();
    const auto service = host.spawn_service(t.vm, KIND_TALLY, queue, 42);
    CHECK_STATUS(service.status, Status::Ok);
    CHECK_EQ(t.ask(a, TALLY_SEND_ADD, static_cast<std::int64_t>(service.actor.guest_ref()), 2).said, 2);
    ServiceMail before, after;
    CHECK(queue.take(before)); // open during the upgrade
    const auto done = t.upgrade(version(2));
    CHECK_STATUS(done.status, Status::Ok);
    CHECK_EQ(done.switched, 1);
    CHECK_EQ(done.left, 0); // the host does its work
    CHECK_EQ(t.ask(a, TALLY_SEND_ADD, static_cast<std::int64_t>(service.actor.guest_ref()), 1).said, 1);
    CHECK_STATUS(before.answer(message(TALLY_ADD, 10)), Status::Ok);
    for (int i = 0; i < 2; ++i) {
        CHECK(queue.take(after));
        CHECK_EQ(after.token, 42);
        CHECK_EQ(after.sender_kind, KIND_TALLY);
        CHECK_STATUS(after.answer(message(TALLY_ADD, 100)), Status::Ok);
    }
    const Tally now = t.ask(a, TALLY_READ);
    CHECK_EQ(now.total, 210);
    CHECK_EQ(now.by_new, 3);
}

void a_tenant_can_end_while_an_upgrade_waits() {
    for (const bool killed : {true, false}) {
        TenantVmHost host;
        Tenant t(host, version(1));
        const VmActor busy = t.spawn();
        auto spinning = host.call(busy, message(TALLY_SPIN));
        t.until_running(1);
        std::thread upgrading([&] { CHECK_STATUS(t.upgrade(version(2)).status, Status::NotRunning); });
        t.until_upgrading();
        if (killed) host.kill(t.vm);
        else host.begin_shutdown(t.vm);
        upgrading.join();
        host.wait_closed(t.vm);
        CHECK_STATUS(t.upgrade(version(2)).status, Status::StaleHandle);
    }
}

void a_listener_cannot_upgrade() {
    TenantVmHost host;
    Tenant t(host, version(1));
    struct Upgrades final : TurnListener {
        Tenant& t;
        std::promise<Status> said;
        explicit Upgrades(Tenant& tenant) : t(tenant) {}
        void done(TurnResult) noexcept override { said.set_value(t.upgrade(version(2)).status); }
    };
    auto listener = std::make_unique<Upgrades>(t);
    auto said = listener->said.get_future();
    std::unique_ptr<TurnListener> given = std::move(listener);
    CHECK_STATUS(host.start(t.spawn(), message(TALLY_READ), given), Status::Ok);
    CHECK_STATUS(said.get(), Status::InvalidArgument);
}

// Actors send to each other and the host calls them, while their tenants are upgraded. No message is lost, counted twice, or
// handled by older code than sent it.
void upgrades_under_load() {
    TenantVmHost host;
    std::atomic<long long> handled_new{0}, handled{0};
    std::vector<std::thread> tenants;
    for (int n = 0; n < 4; ++n)
        tenants.emplace_back([&, n] {
            for (int round = 0; round < 12; ++round) {
                Tenant t(host, version(1), "t" + std::to_string(n));
                std::vector<VmActor> actors;
                for (int i = 0; i < 8; ++i) actors.push_back(t.spawn());
                std::atomic<bool> stop{false};
                std::atomic<long long> sent{0};
                std::thread driver([&] {
                    for (std::uint32_t i = 0; !stop; ++i) {
                        const auto target = static_cast<std::int64_t>(actors[(i * 5 + 3) % 8].guest_ref());
                        const auto r = host.call(actors[i % 8], message(TALLY_SEND_ADD, target, 1 + i % 20)).get();
                        CHECK_STATUS(r.status, Status::Ok);
                        sent += told(r).said;
                    }
                });
                std::this_thread::sleep_for(Ms(1 + round));
                CHECK_STATUS(t.upgrade(version(2)).status, Status::Ok);
                std::this_thread::sleep_for(Ms(2));
                CHECK_STATUS(t.upgrade(version(3)).status, Status::Ok);
                std::this_thread::sleep_for(Ms(2));
                stop = true;
                driver.join();
                long long total = 0;
                for (const VmActor& actor : actors) {
                    const Tally now = t.ask(actor, TALLY_READ);
                    total += now.total;
                    handled_new += now.by_new;
                    CHECK_EQ(now.version, 3);
                    CHECK_EQ(now.from_newer, 0);
                    CHECK_EQ(now.dirty, 0);
                    CHECK_EQ(now.starts, 1);
                }
                CHECK_EQ(total, sent.load());
                handled += total;
                host.kill(t.vm);
                host.wait_closed(t.vm);
            }
        });
    for (auto& tenant : tenants) tenant.join();
    CHECK(handled_new > 0 && handled > handled_new);
    CHECK_EQ(host.stats().wild_accesses, 0);
    std::printf("  %lld messages, %lld of them by newer code\n", handled.load(), handled_new.load());
}

struct Case { const char* name; void (*run)(); };
#define CASE(name) {#name, name}
const Case cases[] = {
    CASE(actors_go_on_with_the_new_code), CASE(a_restart_right_after_the_switch_loses_nothing),
    CASE(waiting_mail_goes_to_the_new_code_in_order), CASE(an_impatient_upgrade_changes_nothing), CASE(other_tenants_do_not_wait),
    CASE(what_does_not_fit_is_refused), CASE(the_last_kind_can_go), CASE(memory_of_another_size), CASE(parallel_turns_switch_together),
    CASE(main_stays_on_its_code_and_keeps_it_loaded), CASE(services_stay_who_they_are), CASE(a_tenant_can_end_while_an_upgrade_waits),
    CASE(a_listener_cannot_upgrade), CASE(upgrades_under_load)};
} // namespace

int main(int argc, char** argv) {
    if (argc < 4) return 2;
    libraries.assign(argv + 1, argv + 4);
    int ran = 0;
    for (const Case& c : cases) {
        if (argc > 4 && std::strcmp(argv[4], c.name) != 0) continue;
        std::printf("[ RUN  ] %s\n", c.name);
        std::fflush(stdout);
        const int before = failures;
        const auto start = std::chrono::steady_clock::now();
        c.run();
        const long long ms = std::chrono::duration_cast<Ms>(std::chrono::steady_clock::now() - start).count();
        std::printf("[ %s ] %s (%lldms)\n", failures == before ? " OK " : "FAIL", c.name, ms);
        std::fflush(stdout);
        ++ran;
    }
    std::printf("%d cases, %d checks failed\n", ran, failures.load());
    return ran == 0 || failures != 0;
}
