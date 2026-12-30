// Private ABI for tools/reactive_llvm.rs. One stack-owned graph per invocation.
#include "oreslang/runtime/StaticReactiveGraph.hpp"
#include <cstdio>
#include <cstdlib>

namespace {
using Graph = atto::reactive::StaticGraph<128, 128>;
using V = Graph::Value;
using Slot = std::uint32_t;
// Each of the 64 local slots needs at most one hidden factor and two edges.
struct Choice { Slot dst, flag, yes, no; };
struct Observer { Slot src, sink; std::uint64_t seen; };
struct Frame {
    Graph graph;
    Graph::Read reads[64];
    Graph::Write writes[64];
    Choice choices[64];
    Observer observers[64];
    Slot choice_count = 0, observer_count = 0;
};
[[noreturn]] void fail() {
    std::fputs("E_REACTIVE_NATIVE\n", stderr);
    std::exit(70);
}
void check(Graph::Status status) {
    if (status != Graph::Status::ok) fail();
}
V read_slot(Frame* f, Slot slot) {
    if (slot >= 64) fail();
    V result{};
    std::uint64_t version{};
    check(f->graph.read(f->reads[slot], result, version));
    return result;
}
// Read only the selected arm. Version equality suppresses redundant effects.
V selected(Frame* f, const Choice& c) {
    return read_slot(f, read_slot(f, c.flag) ? c.yes : c.no);
}
void notify(Frame* f, Observer& o, bool initial) {
    V current{};
    std::uint64_t version{};
    check(f->graph.read(f->reads[o.src], current, version));
    if (!initial && version == o.seen) return;
    check(f->graph.commit(std::array{Graph::Change{f->writes[o.sink], current}}));
    o.seen = version;
}
void publish(Frame* f) {
    // All selectors settle before any observer can publish. The frontend
    // excludes feedback and ensures each sink has exactly one writer effect.
    for (Slot i = 0; i < f->choice_count; ++i) {
        const auto& c = f->choices[i];
        check(f->graph.commit(std::array{Graph::Change{f->writes[c.dst], selected(f, c)}}));
    }
    for (Slot i = 0; i < f->observer_count; ++i)
        notify(f, f->observers[i], false);
}
bool multiply(V a, V b, V& out) noexcept {
    return !__builtin_mul_overflow(a,b,&out);
}
}
extern "C" {
V atto_guest(Frame*);
void cell(Frame* f, Slot dst, V initial) {
    if (dst >= 64) fail();
    check(f->graph.source(initial, f->reads[dst], f->writes[dst]));
}
void choose_cell(Frame* f, Slot dst, Slot flag, Slot yes, Slot no) {
    if (dst >= 64 || flag >= 64 || yes >= 64 || no >= 64 || f->choice_count >= 64) fail();
    auto& c = f->choices[f->choice_count++];
    c = {dst, flag, yes, no};
    cell(f, dst, selected(f, c));
}
void product(Frame* f, Slot dst, Slot source, V factor) {
    if (dst >= 64 || source >= 64) fail();
    Graph::Read constant;
    Graph::Write unused;
    check(f->graph.source(factor, constant, unused));
    check(f->graph.derive(f->reads[source], constant, multiply, f->reads[dst]));
}
void observe(Frame* f, Slot src, Slot dst) {
    if (src >= 64 || dst >= 64 || f->observer_count >= 64) fail();
    auto& o = f->observers[f->observer_count++];
    o = {src, dst, 0};
    notify(f, o, true);
}
V value(Frame* f, Slot src) { return read_slot(f,src); }
void assign(Frame* f, Slot dst, V next) {
    if (dst >= 64) fail();
    check(f->graph.commit(std::array{Graph::Change{f->writes[dst], next}}));
    publish(f);
}
void increase(Frame* f, Slot dst, V amount) {
    V next{};
    if (__builtin_add_overflow(value(f,dst),amount,&next)) fail();
    assign(f,dst,next);
}
}
int main() {
    Frame frame{};
    auto result = atto_guest(&frame);
    std::printf("%lld\n", static_cast<long long>(result));
    return static_cast<unsigned char>(result);
}
