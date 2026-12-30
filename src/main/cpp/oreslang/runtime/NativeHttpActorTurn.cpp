#include "oreslang/runtime/NativeHttpActorTurn.hpp"
#include "oreslang/runtime/NativeStringRegion.h"
#include "oreslang/runtime/NativeStringRegionInternal.h"
#include <algorithm>
#include <array>
#include <charconv>
#include <new>

using oreslang::runtime::NativeHttpExchange;
using oreslang::runtime::NativeHttpResponseHeaders;

namespace {
struct HttpActorTurn {
    OresNativeActorScheduler* scheduler;
    NativeHttpExchange& exchange;
    NativeHttpExchange::Token token;
    std::uint64_t sequence;
    std::string_view ticket;
    oreslang::runtime::NativeHttpRequestView request;
    bool claimed = false;
    bool body_consumed = false;
    bool invalid_body_text = false;
    NativeHttpResponseHeaders headers{};
    std::size_t header_bytes = 0;
    bool accepts_response = false;
    bool unary = false;
    oreslang::runtime::NativeHttpTextResponse response{};
    bool can_suspend = false, resuming = false;
    OresNativeWakeTicket wake{};
    OresNativeRetainedDataTicket retained{};
    std::array<std::int64_t, 32> locals{};
    std::uint32_t initialized = 0;
    std::uint64_t delay_ns = 0;
    std::int64_t resume_pc = 0;
};

thread_local HttpActorTurn* current_turn;

struct HttpActorTurnScope {
    explicit HttpActorTurnScope(HttpActorTurn& turn) { current_turn = &turn; }
    ~HttpActorTurnScope() { current_turn = nullptr; }
};

HttpActorTurn* authenticated_turn() noexcept {
    auto* turn = current_turn;
    if (!turn) return nullptr;
    if (turn->resuming) {
        if (!ores_native_actor_scheduler_is_current_wake(turn->scheduler, turn->wake)
                || !ores_native_actor_scheduler_is_current_retained_data(turn->scheduler, turn->retained))
            return nullptr;
    } else {
        std::uint64_t sequence = 0;
        if (!ores_native_actor_scheduler_current_data_mail_sequence(
                turn->scheduler, turn->token.actor, &sequence) || sequence != turn->sequence)
            return nullptr;
    }
    return turn;
}

bool header_name_byte(unsigned char c) noexcept {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
        (c >= '0' && c <= '9') || std::string_view("!#$%&'*+-.^_`|~").find(c) != std::string_view::npos;
}

bool transport_header(std::string_view name) noexcept {
    constexpr std::array<std::string_view, 8> fields{
        "connection", "content-length", "keep-alive", "proxy-connection",
        "te", "trailer", "transfer-encoding", "upgrade"};
    return std::find(fields.begin(), fields.end(), name) != fields.end();
}

bool valid_header_value(std::string_view value) noexcept {
    return std::none_of(value.begin(), value.end(),
        [](unsigned char c) { return (c < 32 && c != '\t') || c == 127; });
}
} // namespace

static oreslang::runtime::NativeHttpActorResult finish_active(
        HttpActorTurn& active, bool invoked, std::int64_t result, bool owns_region,
        oreslang::runtime::NativeHttpResponseHeaders& headers, std::int64_t* out,
        oreslang::runtime::NativeHttpTextResponse* response,
        std::unique_ptr<oreslang::runtime::NativeHttpSuspension>* pending) {
    using oreslang::runtime::NativeHttpActorResult;
    using oreslang::runtime::NativeHttpSuspension;
    if (active.resume_pc && invoked && active.claimed && !active.invalid_body_text
            && !active.response.status && !result && owns_region && pending) {
        auto suspended = std::unique_ptr<NativeHttpSuspension>(new (std::nothrow) NativeHttpSuspension);
        if (suspended) {
            suspended->strings = ores_string_region_detach(65536, 128);
            if (suspended->strings) {
                suspended->token = active.token;
                suspended->request = active.request;
                suspended->headers = std::move(active.headers);
                suspended->header_bytes = active.header_bytes;
                suspended->body_consumed = active.body_consumed;
                suspended->unary = active.unary;
                suspended->locals = active.locals;
                suspended->initialized = active.initialized;
                suspended->delay_ns = active.delay_ns;
                suspended->resume_pc = active.resume_pc;
                *pending = std::move(suspended);
                *out = 0;
                return NativeHttpActorResult::suspended;
            }
        }
    }
    if (owns_region && ores_string_region_end()) invoked = false;
    if (active.invalid_body_text) return NativeHttpActorResult::invalid_body_text;
    if (!invoked || !active.claimed || active.resume_pc || (active.unary && !active.response.status))
        return NativeHttpActorResult::rejected;
    headers = std::move(active.headers);
    if (response) *response = std::move(active.response);
    *out = result;
    return NativeHttpActorResult::completed;
}

oreslang::runtime::NativeHttpActorResult oreslang::runtime::invoke_native_http_actor(
        OresNativeActorScheduler* scheduler, NativeHttpExchange& exchange,
        NativeHttpExchange::Token token, OresNativeActorLogicalFramesV1* frames,
        OresActorI64Heap* heap, OresActorTurn turn, OresSourceActorMessage receive,
        NativeHttpRequestView request,
        NativeHttpResponseHeaders& headers, std::int64_t* out, NativeHttpTextResponse* response,
        bool unary, std::unique_ptr<NativeHttpSuspension>* pending) {
    std::uint64_t sequence = 0;
    if (!out || (unary && !response) || (pending && *pending) || current_turn || request.method.empty() || request.target.empty() ||
            request.method.size() > ORES_SOURCE_ACTOR_STRING_MAX_BYTES ||
            request.target.size() > ORES_SOURCE_ACTOR_STRING_MAX_BYTES ||
            request.body.size() > ORES_SOURCE_ACTOR_STRING_MAX_BYTES ||
            !ores_native_actor_scheduler_current_data_mail_sequence(scheduler, token.actor, &sequence))
        return NativeHttpActorResult::rejected;

    const std::array<std::uint64_t, 4> identity{
        token.actor.scheduler_domain, token.actor.actor_slot, token.actor.generation, sequence};
    std::array<char, 4 * 16 + 3> ticket{};
    auto* end = ticket.data();
    for (std::size_t i = 0; i < identity.size(); ++i) {
        if (i) *end++ = '.';
        end = std::to_chars(end, ticket.data() + ticket.size(), identity[i], 16).ptr;
    }
    HttpActorTurn active{scheduler, exchange, token, sequence,
        std::string_view(ticket.data(), static_cast<std::size_t>(end - ticket.data())), request};
    active.accepts_response = response != nullptr;
    active.unary = unary;
    active.can_suspend = pending != nullptr;
    const HttpActorTurnScope scope(active);
    std::int64_t result = 0;
    if (!pending) {
        const bool invoked = oreslang_source_actor_frame_invoke_string(scheduler, token.actor, frames,
            heap, turn, receive, active.ticket.data(), active.ticket.size(), &result);
        return finish_active(active, invoked, result, false, headers, out, response, pending);
    }
    if (ores_string_region_begin(0)) return NativeHttpActorResult::rejected;
    const auto handle = ores_string_literal(active.ticket.data(), active.ticket.size());
    const bool invoked = handle && oreslang_source_actor_frame_invoke_string_handle(
        scheduler, token.actor, frames, heap, turn, receive, handle, &result);
    return finish_active(active, invoked, result, true, headers, out, response, pending);
}

oreslang::runtime::NativeHttpActorResult oreslang::runtime::resume_native_http_actor(
        OresNativeActorScheduler* scheduler, NativeHttpExchange& exchange,
        OresNativeWakeTicket wake, OresNativeRetainedDataTicket retained,
        OresNativeActorLogicalFramesV1* frames, OresActorI64Heap* heap,
        OresActorTurn turn, OresSourceActorMessage resume,
        std::unique_ptr<NativeHttpSuspension>& pending,
        NativeHttpResponseHeaders& headers, std::int64_t* out,
        NativeHttpTextResponse* response) {
    if (!pending || !resume || !out || !response || current_turn
            || pending->token.actor.scheduler_domain != retained.actor.scheduler_domain
            || pending->token.actor.actor_slot != retained.actor.actor_slot
            || pending->token.actor.generation != retained.actor.generation
            || !ores_native_actor_scheduler_is_current_wake(scheduler, wake)
            || !ores_native_actor_scheduler_is_current_retained_data(scheduler, retained)
            || !ores_string_region_attach(&pending->strings))
        return NativeHttpActorResult::rejected;
    const auto pc = pending->resume_pc;
    HttpActorTurn active{scheduler, exchange, pending->token, 0, {}, pending->request};
    active.resuming = active.can_suspend = active.accepts_response = active.claimed = true;
    active.wake = wake;
    active.retained = retained;
    active.body_consumed = pending->body_consumed;
    active.unary = pending->unary;
    active.headers = std::move(pending->headers);
    active.header_bytes = pending->header_bytes;
    active.locals = pending->locals;
    active.initialized = pending->initialized;
    const HttpActorTurnScope scope(active);
    std::int64_t result = 0;
    const bool invoked = oreslang_source_actor_frame_invoke_http_resume(
        scheduler, active.token.actor, wake, retained, frames, heap, turn, resume, pc, &result);
    const auto outcome = finish_active(active, invoked, result, true, headers, out, response, &pending);
    if (outcome != NativeHttpActorResult::suspended) pending.reset();
    return outcome;
}

static int claim_request(HttpActorTurn* turn, std::int64_t* method,
                         std::int64_t* target) noexcept {
    if (turn->claimed || !method || !target || method == target)
        return 0;
    const auto method_handle = ores_string_literal(turn->request.method.data(), turn->request.method.size());
    const auto target_handle = ores_string_literal(turn->request.target.data(), turn->request.target.size());
    if (!method_handle || !target_handle || !turn->exchange.claim(turn->token))
        return 0;
    turn->claimed = true;
    *method = method_handle;
    *target = target_handle;
    return 1;
}

extern "C" int oreslang_source_actor_frame_http_claim(
        std::int64_t ticket, std::int64_t* method, std::int64_t* target) noexcept {
    auto* turn = authenticated_turn();
    if (!turn || turn->unary) return 0;
    const char* ticket_bytes = nullptr;
    std::size_t ticket_size = 0;
    if (!ores_string_region_view(ticket, &ticket_bytes, &ticket_size) ||
            ticket_size != turn->ticket.size() ||
            std::string_view(ticket_bytes, ticket_size) != turn->ticket)
        return 0;

    return claim_request(turn, method, target);
}

extern "C" int oreslang_source_actor_frame_http_claim_unary(
        std::int64_t* method, std::int64_t* target) noexcept {
    auto* turn = authenticated_turn();
    return turn && turn->unary ? claim_request(turn, method, target) : 0;
}

extern "C" int oreslang_source_actor_frame_http_body_text(std::int64_t* out) noexcept {
    auto* turn = authenticated_turn();
    if (!turn || !turn->claimed || !out || turn->body_consumed || turn->response.status || turn->resume_pc) return 0;
    turn->body_consumed = true;
    const auto body = turn->request.body;
    if (!ores_source_actor_string_valid_utf8(body.data(), body.size())) {
        turn->invalid_body_text = true;
        return 0;
    }
    // The reactor cannot reuse the request bytes before the DATA callback and
    // its String region retire. Only the region handle reaches the guest.
    const auto handle = ores_string_literal(body.empty() ? "" : body.data(), body.size());
    if (!handle) return 0;
    *out = handle;
    return 1;
}

extern "C" int oreslang_source_actor_frame_http_set_header(
        std::int64_t name, std::int64_t value) noexcept {
    auto* turn = authenticated_turn();
    if (!turn || turn->unary || !turn->claimed || turn->response.status || turn->resume_pc) return 0;

    const char* name_bytes = nullptr;
    const char* value_bytes = nullptr;
    std::size_t name_size = 0;
    std::size_t value_size = 0;
    if (!ores_string_region_view(name, &name_bytes, &name_size) ||
            !ores_string_region_view(value, &value_bytes, &value_size) ||
            !name_size || name_size > 128 || value_size > 4096)
        return 0;
    std::string_view raw_name(name_bytes, name_size);
    std::string_view raw_value(value_bytes, value_size);
    if (!std::all_of(raw_name.begin(), raw_name.end(), header_name_byte) ||
            !valid_header_value(raw_value))
        return 0;

    try {
        std::string key(raw_name);
        for (auto& c : key) if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
        if (transport_header(key)) return 0;
        auto existing = std::find_if(turn->headers.begin(), turn->headers.end(),
            [&](const auto& field) { return field.first == key; });
        const bool replacing = existing != turn->headers.end();
        const std::size_t old_size = replacing ? existing->second.size() : 0;
        const std::size_t added_size = replacing ? value_size : name_size + value_size + 4;
        const std::size_t new_total = turn->header_bytes - old_size + added_size;
        if (new_total > 8192 || (!replacing && turn->headers.size() == 32)) return 0;
        std::string text(raw_value);
        if (replacing) existing->second = std::move(text);
        else turn->headers.emplace_back(std::move(key), std::move(text));
        turn->header_bytes = new_total;
        return 1;
    } catch (const std::bad_alloc&) {
        return 0;
    }
}

static int stage_response(HttpActorTurn* turn, std::int64_t status,
                          std::int64_t content_type, std::int64_t body) noexcept {
    if (!turn->claimed || !turn->accepts_response || turn->response.status || turn->resume_pc ||
            status < 200 || status > 599)
        return 0;
    const char* type_data = nullptr;
    const char* body_data = nullptr;
    std::size_t type_size = 0;
    std::size_t body_size = 0;
    if (!ores_string_region_view(content_type, &type_data, &type_size) ||
            !ores_string_region_view(body, &body_data, &body_size) ||
            !type_size || type_size > 4096 || body_size > ORES_SOURCE_ACTOR_STRING_MAX_BYTES)
        return 0;
    const std::string_view type(type_data, type_size);
    if (!valid_header_value(type)) return 0;
    try {
        turn->response = {static_cast<int>(status), std::string(type), std::string(body_data, body_size)};
        return 1;
    } catch (const std::bad_alloc&) {
        return 0;
    }
}

extern "C" int oreslang_source_actor_frame_http_respond(
        std::int64_t status, std::int64_t content_type, std::int64_t body) noexcept {
    auto* turn = authenticated_turn();
    return turn && !turn->unary ? stage_response(turn, status, content_type, body) : 0;
}

extern "C" int oreslang_source_actor_frame_http_return(
        std::int64_t status, std::int64_t content_type, std::int64_t body) noexcept {
    auto* turn = authenticated_turn();
    return turn && turn->unary ? stage_response(turn, status, content_type, body) : 0;
}

extern "C" int oreslang_source_actor_frame_http_end_after_response() noexcept {
    auto* turn = authenticated_turn();
    if (!turn || turn->unary || !turn->claimed || !turn->response.status || turn->response.end_actor_after_response)
        return 0;
    turn->response.end_actor_after_response = true;
    return 1;
}

extern "C" int oreslang_source_actor_frame_http_store_local(
        std::uint64_t index, std::int64_t value) noexcept {
    auto* turn = authenticated_turn();
    if (!turn || !turn->can_suspend || turn->resume_pc || index >= turn->locals.size()) return 0;
    turn->locals[index] = value;
    turn->initialized |= (1u << index);
    return 1;
}

extern "C" int oreslang_source_actor_frame_http_load_local(
        std::uint64_t index, std::int64_t* out) noexcept {
    auto* turn = authenticated_turn();
    if (!turn || !turn->resuming || !out || turn->resume_pc || index >= turn->locals.size()
            || !(turn->initialized & (1u << index))) return 0;
    *out = turn->locals[index];
    return 1;
}

extern "C" int oreslang_source_actor_frame_http_suspend_timer(
        std::uint64_t delay_ns, std::int64_t resume_pc) noexcept {
    auto* turn = authenticated_turn();
    if (!turn || !turn->can_suspend || !turn->claimed || turn->response.status
            || turn->resume_pc || resume_pc <= 0 || resume_pc > INT32_MAX
            || delay_ns > 30000000000ull) return 0;
    turn->delay_ns = delay_ns;
    turn->resume_pc = resume_pc;
    return 1;
}
