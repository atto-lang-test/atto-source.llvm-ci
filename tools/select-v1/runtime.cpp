// Internal ABI for trusted compiler output. One owner, no external producers.
#include "oreslang/runtime/NativeDynamicI64ReadPlan.hpp"
#include <iostream>
#include <thread>
#include <map>
#include <functional>

namespace {
using I=std::int64_t;
using Plan=oreslang::runtime::NativeDynamicI64ReadPlan<256,64>;
using Ch=Plan::Channel;
using Source=std::shared_ptr<Ch>;
struct Root;
using Projection=I(*)(Root*,I);
using Table=std::map<I,Projection>;
struct Definition {
    Plan plan;
    std::map<I,Table> versions{{0,{}}};
};
struct Ticket {
    Definition* owner;
    Plan::Handle wait;
    std::optional<I> value;
    const Plan::Result& receipt() const {
        if (!wait->result()) throw std::runtime_error("missing receipt");
        return *wait->result();
    }
};
struct Root {
    std::map<I,Source> channels;
    std::map<I,Definition> plans;
    std::map<I,I> locals;
    std::map<I,Plan::ArmHandle> handles;
    std::vector<Ticket> waits;
    std::size_t outstanding=0;
    std::vector<std::function<void(Plan&,Table&)>> edits;
    // A receive can free capacity for a prior send and conversely. Finish
    // each cascade before the next guest instruction, including cancellation.
    void drain() {
        bool progress;
        do {
            progress=false;
            for (auto& t:waits) if (t.wait->pending() && t.wait->notified()) {
                t.wait->pump();
                progress |= !t.wait->pending();
            }
        } while (progress);
    }
};
}
extern "C" {
I at_load(Root* r,I slot) { return r->locals.at(slot); }
I at_store(Root* r,I slot,I value) { return r->locals[slot]=value; }
I at_channel(Root* r,I slot,I capacity) { r->channels.emplace(slot,std::make_shared<Ch>(capacity)); return slot; }
I at_plan(Root* r,I slot) { r->plans.try_emplace(slot); return slot; }
I at_write(Root* r,I slot,I value) {
    if (!r->channels.at(slot)->try_write(value)) throw std::runtime_error("E_LIVE_WRITE_WOULD_BLOCK");
    r->drain(); return 0;
}
I at_put(Root* r,I k,I slot,Projection project) {
    r->edits.push_back([=](Plan& p,Table& m){p.put(k,r->channels.at(slot)); m[k]=project;});
    return 0;
}
I at_group(Root* r,I k,I q,I n,const I* ids,Projection project) {
    if (!ids || n<2 || n>64 || q<1 || q>n) throw std::logic_error("group shape");
    std::vector<Source> sources;
    sources.reserve(n);
    for (I i=0;i<n;++i) sources.push_back(r->channels.at(ids[i]));
    r->edits.push_back([sources=std::move(sources),k,q,project](Plan& p,Table& m){
        p.put_group(k,sources,q);
        m[k]=project;
    });
    return 0;
}
I at_handle(Root* r,I slot,I plan,I key) {
    auto handle=r->plans.at(plan).plan.arm_handle(key);
    if (!handle) throw std::logic_error("missing arm");
    r->handles.emplace(slot,std::move(handle));
    return slot;
}
I at_remove_arm(Root* r,I slot) {
    r->edits.push_back([handle=r->handles.at(slot)](Plan& p,Table& m){
        if (p.remove_arm(handle)) m.erase(*handle);
    });
    return 0;
}
I at_after(Root* r,I k,I ms) {
    r->edits.push_back([=](Plan& p,Table& m){p.put_after(k,ms); m.erase(k);});
    return 0;
}
I at_send(Root* r,I k,I slot,I value) {
    r->edits.push_back([=](Plan& p,Table& m){p.put_write(k,r->channels.at(slot),value); m.erase(k);});
    return 0;
}
I at_remove(Root* r,I k) {
    r->edits.push_back([=](Plan& p,Table& m){p.remove(k); m.erase(k);}); return 0;
}
I at_clear(Root* r) {
    r->edits.push_back([](Plan& p,Table& m){p.clear(); m.clear();}); return 0;
}
I at_enable(Root* r,I k) {
    r->edits.push_back([=](Plan& p,Table&){p.enable(k);}); return 0;
}
I at_disable(Root* r,I k) {
    r->edits.push_back([=](Plan& p,Table&){p.disable(k);}); return 0;
}
I at_publish(Root* r,I slot) {
    auto& d=r->plans.at(slot);
    // Reserve projection metadata before eager commitment can consume input.
    const auto old=d.plan.version();
    auto [slot_it,fresh]=d.versions.try_emplace(old+1,d.versions.at(old));
    if (!fresh) throw std::logic_error("duplicate projection generation");
    try {
        if (!d.plan.edit([&](Plan& p){for (auto& edit:r->edits) edit(p,slot_it->second);}))
            d.versions.erase(slot_it);
    } catch (...) {
        if (d.plan.version()==old) d.versions.erase(slot_it);
        throw;
    }
    r->edits.clear(); r->drain(); return 0;
}
I at_start(Root* r,I slot,I live) {
    auto& d=r->plans.at(slot);
    // Reserve a continuation before permitting any eager commit.
    if (r->outstanding>=64) throw std::runtime_error("selection continuation capacity");
    ++r->outstanding;
    auto w=live ? d.plan.select_live() : d.plan.select();
    r->waits.push_back({&d,w,{}});
    r->drain(); return r->waits.size()-1;
}
I at_cancel(Root* r,I i) { return r->waits.at(i).wait->cancel(); }
I at_join(Root* r,I i) {
    r->drain();
    auto& t=r->waits.at(i);
    // Only the standalone test driver sleeps. A scheduler can instead
    // arm its next wakeup from delay_ms() and release its worker.
    while (t.wait->pending()) {
        auto delay=t.wait->delay_ms();
        if (!delay) throw std::runtime_error("E_LIVE_SELECT_NO_PRODUCER");
        for (const auto& other:r->waits)
            if (auto d=other.wait->delay_ms(); d && *d<*delay) delay=d;
        std::this_thread::sleep_for(std::chrono::milliseconds(*delay));
        r->drain();
    }
    if (t.wait->exhausted() || t.wait->policy_error()) throw std::runtime_error("selection exhausted");
    if (!t.wait->result()) throw std::runtime_error("E_SELECT_CANCELLED");
    --r->outstanding;
    const auto& result=t.receipt();
    const auto& m=t.owner->versions.at(result.version);
    if (auto it=m.find(result.key); it!=m.end() && it->second) t.value=it->second(r,i);
    return i;
}
I at_key(Root* r,I i) { return r->waits.at(i).receipt().key; }
I at_index(Root* r,I i) { return r->waits.at(i).receipt().index; }
I at_version(Root* r,I i) { return r->waits.at(i).receipt().version; }
I at_value(Root* r,I i) {
    auto& t=r->waits.at(i);
    if (t.value) return *t.value;
    const auto& v=t.receipt().read;
    if (v.status!=Ch::ReadStatus::Value) throw std::runtime_error("E_SELECTION_NO_VALUE");
    return v.value;
}
I at_part(Root* r,I i,I rank,I value) {
    auto& t=r->waits.at(i);
    const auto& v=t.receipt();
    if (t.value || rank<0 || std::size_t(rank)>=v.count) throw std::runtime_error("E_SELECTION_MISSING_PART");
    return value?v.parts[rank].value:I(v.parts[rank].index);
}
I at_selected(Root* r,I i,I ordinal) { return r->waits.at(i).receipt().member(ordinal).has_value(); }
I at_member(Root* r,I i,I ordinal,I boolean) {
    const auto& v=r->waits.at(i).receipt();
    I raw=v.count ? std::get<I>(v.member(ordinal).value()) : at_value(r,i);
    if (boolean && raw!=0 && raw!=1) throw std::runtime_error("invalid bool");
    return raw;
}
I at_add(Root*,I a,I b) {
    I v; if (__builtin_add_overflow(a,b,&v)) throw std::overflow_error("E_I64_OVERFLOW"); return v;
}
I at_sub(Root*,I a,I b) {
    I v; if (__builtin_sub_overflow(a,b,&v)) throw std::overflow_error("E_I64_OVERFLOW"); return v;
}
I at_guest(Root*);
}
int main() {
    try { Root root; root.waits.reserve(256); std::cout<<at_guest(&root)<<'\n'; }
    catch (const std::exception& e) { std::cerr<<e.what()<<'\n'; return 1; }
}
