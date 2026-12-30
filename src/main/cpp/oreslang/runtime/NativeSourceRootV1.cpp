#include "NativeSourceRootV1.h"
#include "NativeSourceActorReplyV1.h"
#include "NativeOresVM.h"
#include "NativeRecordRegion.h"
#include "NativeStringRegion.h"
#include "NativeStringRegionInternal.h"
#include "SourceActorStringIngress.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <cerrno>
#include <chrono>
#include <condition_variable>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <limits>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <pthread.h>
#include <set>
#include <sqlite3.h>
#include <stdexcept>
#include <string>
#include <string_view>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include <utility>
#include <vector>

namespace {
constexpr size_t max_line = 65536;
constexpr size_t max_output_record = 1024 * 1024;
constexpr size_t max_local_actors = 128;
constexpr size_t max_initial_bytes = 32 * 1024 * 1024;
constexpr size_t max_handles = 256;
constexpr uint64_t tail_check_ns = 10000000;
constexpr uint64_t output_deadline_ns = 10000000000ull;
constexpr uint64_t string_bytes = 64 * 1024 * 1024;
constexpr size_t string_handles = 65536;
constexpr int error_bad_text = EILSEQ;
constexpr int error_limit = EOVERFLOW;
constexpr int error_changed = ESTALE;
void require(bool condition) {
    if (!condition)
        std::abort();
}
uint64_t now_ns() {
    timespec value{};
    require(clock_gettime(CLOCK_MONOTONIC, &value) == 0);
    return uint64_t(value.tv_sec) * 1000000000ull + uint64_t(value.tv_nsec);
}
struct Failure {
    int code = 0;
    std::string message;
};
Failure io_failure(int code, std::string_view operation) {
    return {code, std::string(operation) + ": " + std::strerror(code)};
}
class Fd {
    int value_ = -1;

  public:
    Fd() = default;
    explicit Fd(int value) : value_(value) {}
    ~Fd() {
        if (value_ >= 0)
            ::close(value_);
    }
    Fd(Fd &&other) noexcept : value_(std::exchange(other.value_, -1)) {}
    Fd &operator=(Fd &&other) noexcept {
        if (this != &other) {
            if (value_ >= 0)
                ::close(value_);
            value_ = std::exchange(other.value_, -1);
        }
        return *this;
    }
    Fd(const Fd &) = delete;
    Fd &operator=(const Fd &) = delete;
    int get() const {
        return value_;
    }
    explicit operator bool() const {
        return value_ >= 0;
    }
};
std::optional<std::string> absolute_path(std::string_view input) {
    if (input.empty() || input.find('\0') != std::string_view::npos || input.size() > 4096)
        return std::nullopt;
    std::string path(input);
    if (path.front() != '/') {
        std::array<char, 4096> current{};
        if (!::getcwd(current.data(), current.size()))
            return std::nullopt;
        path = std::string(current.data()) + "/" + path;
    }
    std::string normalized;
    size_t index = 1;
    while (index <= path.size()) {
        const auto next = path.find('/', index);
        const auto end = next == std::string::npos ? path.size() : next;
        const auto part = std::string_view(path).substr(index, end - index);
        if (part == "..")
            return std::nullopt;
        if (!part.empty() && part != ".") {
            normalized += '/';
            normalized += part;
        }
        if (next == std::string::npos)
            break;
        index = next + 1;
    }
    if (normalized.empty())
        return std::nullopt;
#if defined(__APPLE__)
    // Darwin publishes these two OS-owned aliases at the root. Only they
    // are normalized; further path components remain no-follow.
    if (normalized == "/tmp" || normalized.rfind("/tmp/", 0) == 0 || normalized == "/var" ||
        normalized.rfind("/var/", 0) == 0)
        normalized = "/private" + normalized;
#endif
    return normalized;
}
Fd open_regular(std::string_view path, struct stat &info, Failure &failure) {
    Fd directory(::open("/", O_RDONLY | O_DIRECTORY | O_CLOEXEC));
    if (!directory) {
        failure = io_failure(errno, "open file root");
        return {};
    }
    size_t index = 1;
    while (index < path.size()) {
        const auto next = path.find('/', index);
        const bool final = next == std::string_view::npos;
        const auto part = path.substr(index, final ? path.size() - index : next - index);
        const std::string name(part);
        int flags = O_RDONLY | O_NOFOLLOW | O_CLOEXEC | O_NONBLOCK;
        if (!final)
            flags |= O_DIRECTORY;
        Fd opened(::openat(directory.get(), name.c_str(), flags));
        if (!opened) {
            failure = io_failure(errno, "open authorized file");
            return {};
        }
        if (final) {
            if (::fstat(opened.get(), &info) < 0) {
                failure = io_failure(errno, "stat file");
                return {};
            }
            if (!S_ISREG(info.st_mode)) {
                failure = io_failure(EINVAL, "expected regular file");
                return {};
            }
            return opened;
        }
        directory = std::move(opened);
        index = next + 1;
    }
    failure = io_failure(EINVAL, "invalid file path");
    return {};
}
bool same_file(const struct stat &a, const struct stat &b) {
    return a.st_dev == b.st_dev && a.st_ino == b.st_ino;
}
bool valid_text(std::string_view text) {
    return ores_source_actor_string_valid_utf8(text.data(), text.size());
}
std::optional<std::string> string_value(int64_t handle) {
    const char *data = nullptr;
    size_t size = 0;
    if (!ores_string_region_view(handle, &data, &size))
        return std::nullopt;
    return std::string(data, size);
}
int64_t publish_string(std::string_view text) {
    return ores_string_region_owned_copy(text.data(), text.size());
}
bool publish_failure(const Failure &failure, OresSourceErrorV1 &out) {
    const auto safe =
        valid_text(failure.message) ? std::string_view(failure.message) : std::string_view("host I/O failed");
    const auto message = publish_string(safe);
    if (!message)
        return false;
    out = {failure.code, message};
    return true;
}
struct LineResult {
    int kind = ORES_SOURCE_LINE_VALUE;
    size_t ordinal = 0;
    std::string text;
    Failure error;
};
struct Stream {
    bool stdin_stream = false;
    int process_fd = -1;
    Fd file;
    std::string path;
    struct stat identity{};
    off_t offset = 0;
    off_t observed_size = 0;
    std::string buffer;
    std::vector<std::string> initial;
    bool initial_released = false;
    bool eof = false;
    std::optional<Failure> failed;
    int fd() const {
        return stdin_stream ? process_fd : file.get();
    }
};
struct Plan {
    std::vector<int64_t> streams;
    size_t cursor = 0;
};
struct Database {
    sqlite3 *connection = nullptr;
    uint64_t deadline = 0;
    std::atomic<int> *cancellation = nullptr;
    ~Database() {
        if (connection)
            sqlite3_close_v2(connection);
    }
};
struct Statement {
    sqlite3_stmt *statement = nullptr;
    int64_t connection = 0;
    bool row = false, done = false;
    ~Statement() {
        if (statement)
            sqlite3_finalize(statement);
    }
};
enum class PendingKind { none, read, write, actor_request, actor_done, task_join };
struct Pending {
    PendingKind kind = PendingKind::none;
    int64_t pc = 0, stream = 0, plan = 0, future = 0;
    std::vector<int64_t> inline_streams;
    size_t inline_cursor = 0;
    std::optional<LineResult> line;
    int fd = -1;
    std::string output;
    size_t offset = 0;
    uint64_t deadline = 0;
    bool completed = false;
    std::optional<Failure> write_error;
};
struct ProcessOptions {
    size_t carriers = 4;
    std::vector<std::string> arguments;
    std::set<std::string> allowed_paths;
};
ProcessOptions options(int argc, char **argv) {
    ProcessOptions result;
    int i = 1;
    for (; i < argc; ++i) {
        const std::string_view arg(argv[i]);
        if (arg == "--") {
            ++i;
            break;
        }
        if ((arg == "--allow-read" && i + 1 < argc) || arg.rfind("--allow-read=", 0) == 0) {
            const auto path =
                absolute_path(arg == "--allow-read" ? std::string_view(argv[++i]) : arg.substr(13));
            if (!path || result.allowed_paths.size() == max_handles)
                throw std::runtime_error("invalid --allow-read path");
            result.allowed_paths.insert(*path);
        } else if (arg == "--carriers" && i + 1 < argc) {
            const auto raw = std::string(argv[++i]);
            size_t end = 0;
            const auto n = std::stoul(raw, &end);
            if (end != raw.size() || !n || n > 64)
                throw std::runtime_error("invalid carrier count");
            result.carriers = n;
        } else
            throw std::runtime_error(
                "source launcher expects --allow-read=PATH, --carriers N, then -- guest arguments");
    }
    for (; i < argc; ++i) {
        const auto text = std::string_view(argv[i]);
        if (result.arguments.size() == 1024 || text.size() > max_line || !valid_text(text))
            throw std::runtime_error("invalid guest argument");
        result.arguments.emplace_back(text);
    }
    return result;
}
} // namespace

namespace {
struct TransferValue {
    OresSourceValueShapeV1 shape{};
    std::array<int64_t, 16> fields{};
    std::array<std::string, 16> strings{};
};
struct Request {
    int64_t id = 0, caller_task = 0, actor = 0;
    uint64_t sequence = 0;
    TransferValue payload;
    std::optional<TransferValue> reply;
    std::optional<Failure> error;
    int64_t error_phase = 0;
    bool started = false, completed = false;
    OresNativeWakeTicket waiter{};
};
struct LocalActor {
    OresNativeActorRef ref{};
    const OresSourceGenericActorDescriptorV1 *descriptor = nullptr;
    bool stopped = false;
};
struct TaskCapture {
    int64_t value = 0;
    std::optional<std::string> text;
};
} // namespace
struct OresSourceGenericActorContextV1 {
    OresSourceRootContextV1 *owner = nullptr;
    const LocalActor *actor = nullptr;
    Request *request = nullptr;
};
struct OresSourceTaskContextV1 {
    OresSourceRootContextV1 *owner = nullptr;
    int64_t id = 0;
    OresSourceTaskInitV1 init = nullptr;
    OresSourceTaskResumeV1 resume = nullptr;
    OresSourceTaskRetireV1 retire = nullptr;
    std::vector<TaskCapture> captures;
    OresSourceValueShapeV1 result_shape{};
    std::optional<TransferValue> result;
    std::optional<Failure> error;
    OresDetachedStringRegion *strings = nullptr;
    OresRecordRegionRootHolder *records = nullptr;
    void *storage = nullptr;
    uint64_t storage_size = 0, storage_alignment = 0, generation = 0;
    Pending pending;
    bool started = false, completed = false;
    OresNativeWakeTicket ticket{}, waiter{};
};
struct OresSourceRootContextV1 {
    ProcessOptions config;
    std::array<int, 3> stdio{-1, -1, -1};
    OresNativeVM *vm = nullptr;
    OresNativeActorScheduler *scheduler = nullptr;
    OresNativeActorRef root{};
    OresNativeRetainedDataTicket retained{};
    OresNativeWakeTicket ticket{};
    uint64_t generation = 0;
    OresDetachedStringRegion *strings = nullptr;
    OresRecordRegionRootHolder *records = nullptr;
    void *storage = nullptr;
    uint64_t storage_size = 0, storage_alignment = 0;
    int64_t next_handle = 1;
    int64_t stdin_handle = 0;
    std::map<int64_t, Stream> streams;
    std::map<int64_t, Plan> plans;
    std::map<int64_t, std::unique_ptr<Database>> connections;
    std::map<int64_t, std::unique_ptr<Statement>> statements;
    Pending pending;
    std::mutex mailbox_mutex;
    std::vector<OresSourceGenericActorDescriptorV1> descriptors;
    std::map<int64_t, LocalActor> actors;
    std::map<int64_t, std::unique_ptr<Request>> requests;
    std::map<int64_t, std::unique_ptr<OresSourceTaskContextV1>> tasks;
    size_t next_actor_slot = 1;
    bool retiring = false, exit_set = false, scratch = false;
    int exit_code = 0;
    std::atomic<int> cancellation{0};
    std::mutex wake_mutex, finish_mutex;
    std::condition_variable finished;
    bool done = false;
    uint64_t guest_turns = 0, readiness_wakes = 0;
    explicit OresSourceRootContextV1(ProcessOptions opts) : config(std::move(opts)) {}
    int64_t new_handle() {
        if (next_handle == INT64_MAX)
            throw std::runtime_error("source capability generation exhausted");
        return next_handle++;
    }
};
namespace {
thread_local OresSourceRootContextV1 *active = nullptr;
thread_local OresSourceGenericActorContextV1 *active_actor = nullptr;
thread_local OresSourceTaskContextV1 *active_task = nullptr;
OresSourceRootContextV1 *current(bool retirement = false) {
    if (!active || (!retirement && active->retiring) ||
        !ores_native_actor_scheduler_is_current_actor(active->scheduler, active->root))
        return nullptr;
    return active;
}
int32_t failure(const Failure &value, OresSourceErrorV1 *out) {
    if (!out)
        return ORES_SOURCE_OP_DENIED;
    OresSourceErrorV1 published{};
    if (!publish_failure(value, published))
        return ORES_SOURCE_OP_DENIED;
    *out = published;
    return ORES_SOURCE_OP_ERROR;
}
std::optional<std::string> authorized_path(OresSourceRootContextV1 &context, int64_t value, Failure &error) {
    const auto text = string_value(value);
    const auto path = text ? absolute_path(*text) : std::nullopt;
    if (!path || !context.config.allowed_paths.count(*path)) {
        error = io_failure(EACCES, "file capability not authorized");
        return std::nullopt;
    }
    return path;
}
/* Tail seeding reads backwards to locate the last N complete lines, then
 * forwards over just that bounded region. The unfinished final suffix is
 * retained at the live cursor, where it can become complete later. */
bool seed_tail(Stream &stream, size_t window, Failure &error) {
    constexpr size_t chunk_size = 8192;
    std::array<char, chunk_size> bytes{};
    const off_t end = stream.identity.st_size;
    if (end < 0) {
        error = io_failure(EINVAL, "invalid tail size");
        return false;
    }
    off_t cursor = end, first = 0, complete_end = -1;
    size_t found = 0, scanned = 0, suffix = 0;
    while (cursor > 0 && found <= window) {
        const auto amount = std::min<off_t>(cursor, chunk_size);
        cursor -= amount;
        ssize_t count;
        do {
            count = ::pread(stream.fd(), bytes.data(), static_cast<size_t>(amount), cursor);
        } while (count < 0 && errno == EINTR);
        if (count != amount) {
            error = io_failure(count < 0 ? errno : error_changed, "tail changed during seed");
            return false;
        }
        for (ssize_t i = count; i > 0; --i) {
            if (++scanned > max_initial_bytes + max_line) {
                error = io_failure(error_limit, "tail seed budget");
                return false;
            }
            if (bytes[static_cast<size_t>(i - 1)] == '\n') {
                const off_t position = cursor + i;
                if (complete_end < 0)
                    complete_end = position;
                if (++found > window) {
                    first = position;
                    break;
                }
            } else if (complete_end < 0 && ++suffix > max_line) {
                error = io_failure(error_limit, "tail partial line exceeds limit");
                return false;
            }
        }
    }
    if (complete_end < 0)
        complete_end = 0;
    if (complete_end < first || static_cast<uint64_t>(complete_end - first) > max_initial_bytes) {
        error = io_failure(error_limit, "tail seed budget");
        return false;
    }
    std::string line;
    cursor = first;
    while (cursor < complete_end) {
        const size_t amount = static_cast<size_t>(std::min<off_t>(complete_end - cursor, chunk_size));
        ssize_t count;
        do {
            count = ::pread(stream.fd(), bytes.data(), amount, cursor);
        } while (count < 0 && errno == EINTR);
        if (count != static_cast<ssize_t>(amount)) {
            error = io_failure(count < 0 ? errno : error_changed, "tail seed short read");
            return false;
        }
        cursor += count;
        for (size_t i = 0; i < amount; ++i) {
            if (bytes[i] == '\n') {
                if (!valid_text(line)) {
                    error = io_failure(error_bad_text, "invalid UTF-8 log line");
                    return false;
                }
                stream.initial.push_back(std::move(line));
                line.clear();
            } else {
                if (line.size() == max_line) {
                    error = io_failure(error_limit, "tail line exceeds limit");
                    return false;
                }
                line += bytes[i];
            }
        }
    }
    if (!line.empty() || stream.initial.size() > window) {
        error = io_failure(error_changed, "tail seed boundary changed");
        return false;
    }
    struct stat after{};
    if (::fstat(stream.fd(), &after) < 0 || !same_file(after, stream.identity) || after.st_size < end) {
        error = io_failure(error_changed, "tail file truncated during seed");
        return false;
    }
    stream.offset = complete_end;
    stream.observed_size = end;
    return true;
}
LineResult line_error(Stream &stream, Failure error) {
    stream.failed = std::move(error);
    return {ORES_SOURCE_LINE_ERROR, 0, {}, *stream.failed};
}
std::optional<LineResult> poll_line(Stream &stream) {
    if (stream.failed)
        return LineResult{ORES_SOURCE_LINE_ERROR, 0, {}, *stream.failed};
    constexpr size_t chunk_size = 8192;
    for (unsigned attempts = 0; attempts < (max_line / chunk_size) + 2; ++attempts) {
        if (const auto newline = stream.buffer.find('\n'); newline != std::string::npos) {
            if (newline > max_line)
                return line_error(stream, io_failure(error_limit, "line exceeds limit"));
            std::string text = stream.buffer.substr(0, newline);
            stream.buffer.erase(0, newline + 1);
            if (!valid_text(text))
                return line_error(stream, io_failure(error_bad_text, "invalid UTF-8 line"));
            return LineResult{ORES_SOURCE_LINE_VALUE, 0, std::move(text), {}};
        }
        if (stream.buffer.size() > max_line)
            return line_error(stream, io_failure(error_limit, "line exceeds limit"));
        if (stream.eof) {
            if (!stream.buffer.empty()) {
                std::string text = std::move(stream.buffer);
                stream.buffer.clear();
                if (!valid_text(text))
                    return line_error(stream, io_failure(error_bad_text, "invalid UTF-8 final line"));
                return LineResult{ORES_SOURCE_LINE_VALUE, 0, std::move(text), {}};
            }
            return LineResult{ORES_SOURCE_LINE_EOF, 0, {}, {}};
        }
        std::array<char, chunk_size> bytes{};
        ssize_t count;
        if (stream.stdin_stream)
            count = ::read(stream.fd(), bytes.data(), bytes.size());
        else {
            struct stat current_info{}, path_info{};
            Failure error;
            auto reopened = open_regular(stream.path, path_info, error);
            if (!reopened || !same_file(path_info, stream.identity) ||
                ::fstat(stream.fd(), &current_info) < 0 || current_info.st_size < stream.observed_size ||
                current_info.st_size < stream.offset)
                return line_error(stream, io_failure(error_changed, "tail rotated or truncated"));
            stream.observed_size = current_info.st_size;
            if (stream.offset == current_info.st_size)
                return std::nullopt;
            count = ::pread(stream.fd(), bytes.data(), bytes.size(), stream.offset);
        }
        if (count < 0) {
            if (errno == EINTR)
                continue;
            if (errno == EAGAIN || errno == EWOULDBLOCK)
                return std::nullopt;
            return line_error(stream, io_failure(errno, "read line"));
        }
        if (!count) {
            if (!stream.stdin_stream)
                return std::nullopt;
            stream.eof = true;
            continue;
        }
        if (!stream.stdin_stream)
            stream.offset += count;
        stream.buffer.append(bytes.data(), static_cast<size_t>(count));
    }
    return std::nullopt;
}
bool valid_shape(const OresSourceValueShapeV1 &shape) {
    if (shape.reserved || shape.kind < ORES_SOURCE_VALUE_INT || shape.kind > ORES_SOURCE_VALUE_VOID)
        return false;
    if (shape.kind != ORES_SOURCE_VALUE_RECORD)
        return !shape.schema && !shape.fields && !shape.text_mask && !shape.bool_mask;
    if (shape.schema <= 0 || shape.fields > 16 || (shape.text_mask & shape.bool_mask))
        return false;
    const auto admitted = (UINT64_C(1) << shape.fields) - 1;
    return !((shape.text_mask | shape.bool_mask) & ~admitted);
}
bool snapshot(const OresSourceValueShapeV1 &shape, int64_t raw, TransferValue &out) {
    if (!valid_shape(shape))
        return false;
    TransferValue copy;
    copy.shape = shape;
    const bool record = shape.kind == ORES_SOURCE_VALUE_RECORD;
    if (record && ores_record_check_shape(raw, shape.schema, shape.fields))
        return false;
    const auto fields = record ? shape.fields : uint64_t(1);
    const auto texts = record ? shape.text_mask : uint64_t(shape.kind == ORES_SOURCE_VALUE_STRING);
    const auto bools = record ? shape.bool_mask : uint64_t(shape.kind == ORES_SOURCE_VALUE_BOOL);
    size_t total_bytes = 0;
    for (uint64_t i = 0; i < fields; ++i) {
        const auto value = record ? ores_record_get(raw, shape.schema, i) : raw;
        if (texts & (UINT64_C(1) << i)) {
            auto text = string_value(value);
            if (!text || text->size() > max_output_record - total_bytes || !valid_text(*text))
                return false;
            total_bytes += text->size();
            copy.strings[i] = std::move(*text);
        } else {
            if ((bools & (UINT64_C(1) << i)) && value != 0 && value != 1)
                return false;
            if (shape.kind == ORES_SOURCE_VALUE_VOID && value != 0)
                return false;
            copy.fields[i] = value;
        }
    }
    out = std::move(copy);
    return true;
}
bool materialize(const TransferValue &value, int64_t &out) {
    const bool record = value.shape.kind == ORES_SOURCE_VALUE_RECORD;
    const auto fields = record ? value.shape.fields : uint64_t(1);
    const auto texts = record ? value.shape.text_mask : uint64_t(value.shape.kind == ORES_SOURCE_VALUE_STRING);
    auto restored = value.fields;
    for (uint64_t i = 0; i < fields; ++i) {
        if (texts & (UINT64_C(1) << i)) {
            restored[i] = publish_string(value.strings[i]);
            if (!restored[i])
                return false;
        }
    }
    out = record ? ores_record_new(value.shape.schema, fields, restored.data()) : restored[0];
    return !record || out != 0;
}
bool load_descriptors(OresSourceRootContextV1 &context) {
#if !defined(ORES_SOURCE_HAS_GENERIC_ACTORS) || !ORES_SOURCE_HAS_GENERIC_ACTORS
    (void)context;
    return true;
#else
    const auto count = oreslang_source_actor_count_v1();
    if (count > max_local_actors)
        return false;
    std::set<std::string> names;
    for (uint64_t i = 0; i < count; ++i) {
        OresSourceGenericActorDescriptorV1 descriptor{};
        if (!oreslang_source_actor_descriptor_v1(i, sizeof descriptor, &descriptor) ||
            descriptor.abi_version != ORES_SOURCE_ACTOR_ABI_V1 || descriptor.struct_size != sizeof descriptor ||
            !descriptor.name_utf8 || !descriptor.name_bytes || descriptor.name_bytes > 1024 ||
            !valid_shape(descriptor.payload) || !valid_shape(descriptor.reply) ||
            descriptor.unary > 1 || descriptor.serial > 1 || !descriptor.receive ||
            descriptor.init_arity || descriptor.init || descriptor.resume || descriptor.retire)
            return false;
        std::string name(descriptor.name_utf8, descriptor.name_bytes);
        if (!valid_text(name) || !names.insert(std::move(name)).second)
            return false;
        context.descriptors.push_back(descriptor);
    }
    return true;
#endif
}
void publish_waiter(OresSourceRootContextV1 &context, OresNativeWakeTicket &ticket,
                    OresNativeWakeOutcome outcome = ORES_NATIVE_WAKE_READY) {
    if (!ticket.slot_generation)
        return;
    const auto issued = ticket;
    ticket = {};
    const auto status = ores_native_actor_scheduler_publish_wake(context.scheduler, issued, outcome);
    require(status == ORES_NATIVE_WAKE_PUBLISHED || status == ORES_NATIVE_WAKE_PRODUCER_RETIRED ||
            status == ORES_NATIVE_WAKE_TARGET_RETIRED || context.cancellation.load(std::memory_order_acquire));
}
void fail_request(OresSourceRootContextV1 &context, Request &request, int64_t phase, Failure error) {
    request.reply.reset();
    request.error = std::move(error);
    request.error_phase = phase;
    request.completed = true;
    request.payload = {};
    publish_waiter(context, request.waiter);
}
bool complete_local_pending_locked(OresSourceRootContextV1 &context, Pending &pending) {
    if (pending.completed)
        return true;
    switch (pending.kind) {
    case PendingKind::actor_request: {
        auto &request = *context.requests.at(pending.future);
        if (!request.completed) {
            const auto &actor = context.actors.at(request.actor);
            if (actor.stopped && ores_native_actor_scheduler_poll_done(context.scheduler, actor.ref))
                fail_request(context, request, ORES_SOURCE_REQUEST_REPLY_ERROR, io_failure(ECANCELED, "actor stopped"));
        }
        pending.completed = request.completed;
        break;
    }
    case PendingKind::actor_done:
        pending.completed = ores_native_actor_scheduler_poll_done(context.scheduler, context.actors.at(pending.future).ref);
        break;
    case PendingKind::task_join:
        pending.completed = context.tasks.at(pending.future)->completed;
        break;
    default:
        break;
    }
    return pending.completed;
}
bool local_pending(PendingKind kind) {
    return kind == PendingKind::actor_request || kind == PendingKind::actor_done || kind == PendingKind::task_join;
}
void arm_local_pending_locked(OresSourceRootContextV1 &context, Pending &pending, OresNativeWakeTicket ticket) {
    if (complete_local_pending_locked(context, pending)) {
        publish_waiter(context, ticket);
        return;
    }
    if (pending.kind == PendingKind::actor_request) {
        auto &request = *context.requests.at(pending.future);
        const auto &actor = context.actors.at(request.actor);
        if (!actor.stopped) {
            require(!request.waiter.slot_generation);
            request.waiter = ticket;
            return;
        }
    } else if (pending.kind == PendingKind::task_join) {
        auto &task = *context.tasks.at(pending.future);
        require(!task.waiter.slot_generation);
        task.waiter = ticket;
        return;
    }
    // DONE has no external arrival callback; observe actual terminal accounting
    // through a bounded scheduler timer instead of spinning on a carrier.
    require(ores_native_actor_scheduler_arm_wake_timer(context.scheduler, ticket, tail_check_ns));
}
void actor_turn(OresSourceRootContextV1 &context, size_t slot, uint64_t payload) {
    Request *request = nullptr;
    const LocalActor *actor = nullptr;
    {
        std::lock_guard<std::mutex> guard(context.mailbox_mutex);
        auto found = context.requests.find(static_cast<int64_t>(payload));
        require(found != context.requests.end());
        request = found->second.get();
        actor = &context.actors.at(request->actor);
        uint64_t sequence = 0;
        require(actor->ref.actor_slot == slot && !request->started && !request->completed &&
                ores_native_actor_scheduler_current_data_mail_sequence(context.scheduler, actor->ref, &sequence) &&
                sequence == request->sequence);
        request->started = true;
    }
    require(!active && !active_actor && !active_task);
    require(ores_string_region_begin(0) == 0 && ores_record_region_begin() == 0);
    OresSourceGenericActorContextV1 invocation{&context, actor, request};
    active_actor = &invocation;
    int64_t payload_value = 0, reply_value = 0;
    int64_t status = ORES_SOURCE_ROOT_FAILED;
    try {
        if (materialize(request->payload, payload_value)) {
            status = actor->descriptor->receive(&invocation, request->id, payload_value, &reply_value);
            if (status == ORES_SOURCE_ROOT_COMPLETED && actor->descriptor->unary) {
                TransferValue reply;
                if (snapshot(actor->descriptor->reply, reply_value, reply))
                    request->reply = std::move(reply);
                else
                    status = ORES_SOURCE_ROOT_FAILED;
            }
        }
    } catch (const std::exception &) {
        status = ORES_SOURCE_ROOT_FAILED;
    }
    active_actor = nullptr;
    const bool records_healthy = ores_record_region_end() == 0;
    const bool strings_healthy = ores_string_region_end() == 0;
    {
        std::lock_guard<std::mutex> guard(context.mailbox_mutex);
        if (status != ORES_SOURCE_ROOT_COMPLETED || !records_healthy || !strings_healthy || !request->reply) {
            fail_request(context, *request, ORES_SOURCE_REQUEST_REPLY_ERROR,
                         io_failure(EIO, "actor receive failed or omitted reply"));
        } else {
            request->completed = true;
            request->payload = {};
            publish_waiter(context, request->waiter);
        }
    }
}
void child_failure(void *raw, size_t slot, OresNativeActorTerminalFailure terminal) {
    auto &context = *static_cast<OresSourceRootContextV1 *>(raw);
    require(slot == 0);
    std::lock_guard<std::mutex> guard(context.mailbox_mutex);
    for (auto &[handle, actor] : context.actors) {
        if (actor.ref.actor_slot != terminal.child.actor_slot || actor.ref.generation != terminal.child.generation)
            continue;
        actor.stopped = true;
        for (auto &[id, request] : context.requests) {
            (void)id;
            if (request->actor == handle && !request->started && !request->completed)
                fail_request(context, *request, ORES_SOURCE_REQUEST_REPLY_ERROR, io_failure(EIO, "actor failure"));
        }
        break;
    }
}
bool complete_pending(OresSourceRootContextV1 &context) {
    auto &pending = context.pending;
    if (pending.completed)
        return true;
    if (local_pending(pending.kind)) {
        std::lock_guard<std::mutex> guard(context.mailbox_mutex);
        return complete_local_pending_locked(context, pending);
    }
    if (pending.kind == PendingKind::read) {
        if (pending.plan || !pending.inline_streams.empty()) {
            auto &streams = pending.plan ? context.plans.at(pending.plan).streams : pending.inline_streams;
            auto &cursor = pending.plan ? context.plans.at(pending.plan).cursor : pending.inline_cursor;
            for (size_t i = 0; i < streams.size(); ++i) {
                const size_t ordinal = (cursor + i) % streams.size();
                auto line = poll_line(context.streams.at(streams[ordinal]));
                if (!line)
                    continue;
                line->ordinal = ordinal;
                cursor = (ordinal + 1) % streams.size();
                pending.line = std::move(line);
                pending.completed = true;
                return true;
            }
        } else {
            pending.line = poll_line(context.streams.at(pending.stream));
            if (pending.line)
                pending.completed = true;
        }
        return pending.completed;
    }
    if (pending.kind == PendingKind::write) {
        for (unsigned attempt = 0; attempt < 16; ++attempt) {
            if (pending.offset == pending.output.size()) {
                pending.completed = true;
                return true;
            }
            if (now_ns() >= pending.deadline) {
                pending.write_error = io_failure(ETIMEDOUT, "write endpoint deadline");
                pending.completed = true;
                return true;
            }
            const auto count = ::write(pending.fd, pending.output.data() + pending.offset,
                                       pending.output.size() - pending.offset);
            if (count < 0) {
                if (errno == EINTR)
                    continue;
                if (errno == EAGAIN || errno == EWOULDBLOCK)
                    return false;
                pending.write_error = io_failure(errno, "write endpoint");
                pending.completed = true;
                return true;
            }
            if (!count) {
                pending.write_error = io_failure(EIO, "write endpoint made no progress");
                pending.completed = true;
                return true;
            }
            pending.offset += static_cast<size_t>(count);
        }
    }
    return false;
}
void arm_pending(OresSourceRootContextV1 &context) {
    require(context.pending.kind != PendingKind::none && !context.pending.completed &&
            context.generation != UINT64_MAX);
    OresNativeWakeTicket ticket{};
    ++context.generation;
    require(ores_native_actor_scheduler_reserve_wake(context.scheduler, context.root, context.root, 1,
                                                     context.generation, 1, context.generation, &ticket));
    require(ores_native_actor_scheduler_transfer_wake(context.scheduler, ticket));
    if (!context.retained.execution_id)
        require(ores_native_actor_scheduler_retain_current_data(context.scheduler, &context.retained));
    {
        std::lock_guard<std::mutex> lock(context.wake_mutex);
        context.ticket = ticket;
        if (context.cancellation.load(std::memory_order_acquire)) {
            require(ores_native_actor_scheduler_publish_wake(
                        context.scheduler, ticket, ORES_NATIVE_WAKE_CANCELLED) == ORES_NATIVE_WAKE_PUBLISHED);
            return;
        }
        if (local_pending(context.pending.kind)) {
            std::lock_guard<std::mutex> guard(context.mailbox_mutex);
            arm_local_pending_locked(context, context.pending, ticket);
        } else if (context.pending.kind == PendingKind::write) {
            const uint64_t now = now_ns();
            const auto remaining = context.pending.deadline > now ? context.pending.deadline - now : 1;
            require(ores_native_actor_scheduler_arm_wake_io_timeout(
                context.scheduler, ticket, context.pending.fd, ORES_NATIVE_IO_WRITABLE, remaining));
        } else {
            bool stdin_watch = false, tail_watch = false;
            const auto inspect = [&](int64_t stream) {
                if (context.streams.at(stream).stdin_stream)
                    stdin_watch = true;
                else
                    tail_watch = true;
            };
            if (context.pending.plan)
                for (auto stream : context.plans.at(context.pending.plan).streams)
                    inspect(stream);
            else if (!context.pending.inline_streams.empty())
                for (auto stream : context.pending.inline_streams)
                    inspect(stream);
            else
                inspect(context.pending.stream);
            if (stdin_watch && tail_watch)
                require(ores_native_actor_scheduler_arm_wake_io_timeout(
                    context.scheduler, ticket, context.stdio[0], ORES_NATIVE_IO_READABLE, tail_check_ns));
            else if (stdin_watch)
                require(ores_native_actor_scheduler_arm_wake_io(context.scheduler, ticket, context.stdio[0],
                                                                ORES_NATIVE_IO_READABLE));
            else
                require(ores_native_actor_scheduler_arm_wake_timer(context.scheduler, ticket, tail_check_ns));
        }
    }
}
OresSourceRootContextV1 *request_caller(int64_t &task_id, Pending *&pending) {
    if (auto *context = current()) {
        task_id = 0;
        pending = &context->pending;
        return context;
    }
    if (active_task && !active_task->completed && !active_task->owner->retiring &&
        ores_native_actor_scheduler_is_current_actor(active_task->owner->scheduler, active_task->owner->root)) {
        task_id = active_task->id;
        pending = &active_task->pending;
        return active_task->owner;
    }
    return nullptr;
}
void task_attach(OresSourceTaskContextV1 &task, bool first) {
    if (first) {
        require(ores_string_region_begin(0) == 0);
        require(ores_record_region_root_create(&task.records));
    } else
        require(ores_string_region_attach(&task.strings));
    require(ores_record_region_root_attach(task.records));
}
void task_detach(OresSourceTaskContextV1 &task) {
    require(ores_record_region_root_detach(task.records));
    task.strings = ores_string_region_detach(string_bytes, string_handles);
    require(task.strings != nullptr);
}
void task_arm(OresSourceTaskContextV1 &task) {
    auto &context = *task.owner;
    require(task.generation != UINT64_MAX);
    OresNativeWakeTicket ticket{};
    const auto generation = ++task.generation;
    require(ores_native_actor_scheduler_reserve_wake(context.scheduler, context.root, context.root,
                static_cast<uint64_t>(task.id) + 2, generation, 1, generation, &ticket));
    require(ores_native_actor_scheduler_transfer_wake(context.scheduler, ticket));
    std::lock_guard<std::mutex> guard(context.mailbox_mutex);
    task.ticket = ticket;
    arm_local_pending_locked(context, task.pending, ticket);
}
void task_finish(OresSourceTaskContextV1 &task, bool success, int64_t result) {
    auto &context = *task.owner;
    std::optional<TransferValue> snapshot_value;
    if (success) {
        TransferValue value;
        if (snapshot(task.result_shape, result, value))
            snapshot_value = std::move(value);
    }
    if (task.retire)
        task.retire(&task);
    require(ores_record_region_root_detach(task.records));
    require(ores_record_region_root_drop(task.records));
    task.records = nullptr;
    const bool healthy = ores_string_region_end() == 0;
    std::free(task.storage);
    task.storage = nullptr;
    task.captures.clear();
    std::lock_guard<std::mutex> guard(context.mailbox_mutex);
    if (snapshot_value && healthy)
        task.result = std::move(snapshot_value);
    else
        task.error = io_failure(ECANCELED, "task failed or cancelled");
    task.completed = true;
    if (task.pending.kind == PendingKind::actor_request) {
        const auto pending_request = context.requests.find(task.pending.future);
        if (pending_request != context.requests.end())
            pending_request->second->waiter = {};
    }
    task.pending = {};
    publish_waiter(context, task.waiter);
}
void task_turn(OresSourceTaskContextV1 &task, bool resume, bool cancelled) {
    require(!active && !active_actor && !active_task);
    active_task = &task;
    task_attach(task, !task.started);
    task.started = true;
    auto &context = *task.owner;
    int64_t status = ORES_SOURCE_ROOT_FAILED, value = 0;
    if (!cancelled && !context.retiring && !context.cancellation.load(std::memory_order_acquire)) {
        try {
            status = resume ? task.resume(&task, task.pending.pc, &value) : task.init(&task, &value);
        } catch (const std::exception &) {
            status = ORES_SOURCE_ROOT_FAILED;
        }
    }
    if (status == ORES_SOURCE_ROOT_SUSPENDED && task.pending.kind == PendingKind::actor_request &&
        !task.pending.completed) {
        task_detach(task);
        task_arm(task);
    } else
        task_finish(task, status == ORES_SOURCE_ROOT_COMPLETED && task.pending.kind == PendingKind::none, value);
    active_task = nullptr;
}
void scheduled_task(void *raw, size_t slot, uint64_t handle) {
    auto &context = *static_cast<OresSourceRootContextV1 *>(raw);
    require(slot == 0);
    auto &task = *context.tasks.at(static_cast<int64_t>(handle));
    task_turn(task, false, false);
}
void cancelled_task(void *raw, size_t slot, uint64_t handle) {
    auto &context = *static_cast<OresSourceRootContextV1 *>(raw);
    require(slot == 0);
    auto &task = *context.tasks.at(static_cast<int64_t>(handle));
    task_turn(task, false, true);
}
void task_wake(OresSourceRootContextV1 &context, OresNativeWakeTicket ticket, OresNativeWakeOutcome outcome) {
    const auto handle = static_cast<int64_t>(ticket.continuation_slot - 2);
    auto &task = *context.tasks.at(handle);
    require(task.ticket.slot_generation == ticket.slot_generation && task.generation == ticket.continuation_generation);
    task.ticket = {};
    if (outcome != ORES_NATIVE_WAKE_READY || context.retiring || context.cancellation.load(std::memory_order_acquire)) {
        task_turn(task, true, true);
        return;
    }
    bool ready;
    {
        std::lock_guard<std::mutex> guard(context.mailbox_mutex);
        ready = complete_local_pending_locked(context, task.pending);
    }
    if (ready)
        task_turn(task, true, false);
    else
        task_arm(task);
}
void attach(OresSourceRootContextV1 &context) {
    require(ores_string_region_attach(&context.strings));
    require(ores_record_region_root_attach(context.records));
}
void detach(OresSourceRootContextV1 &context) {
    require(ores_record_region_root_detach(context.records));
    context.strings = ores_string_region_detach(string_bytes, string_handles);
    require(context.strings != nullptr);
}
void retire(OresSourceRootContextV1 &context, bool success) {
    context.retiring = true;
    {
        std::lock_guard<std::mutex> guard(context.mailbox_mutex);
        for (auto &[id, actor] : context.actors) {
            (void)id;
            if (!actor.stopped) {
                actor.stopped = true;
                require(ores_native_actor_scheduler_stop_sealed(context.scheduler, actor.ref));
                success = false;
            }
        }
        if (context.pending.kind == PendingKind::actor_request) {
            const auto request = context.requests.find(context.pending.future);
            if (request != context.requests.end())
                request->second->waiter = {};
        } else if (context.pending.kind == PendingKind::task_join) {
            const auto task = context.tasks.find(context.pending.future);
            if (task != context.tasks.end())
                task->second->waiter = {};
        }
        for (auto &[id, task] : context.tasks) {
            (void)id;
            if (!task->completed) {
                success = false;
                if (task->pending.kind == PendingKind::actor_request) {
                    const auto request = context.requests.find(task->pending.future);
                    if (request != context.requests.end())
                        request->second->waiter = {};
                }
                if (task->ticket.slot_generation) {
                    // A request may already have published this ticket.
                    (void)ores_native_actor_scheduler_publish_wake(context.scheduler, task->ticket,
                                                                     ORES_NATIVE_WAKE_CANCELLED);
                }
            }
        }
    }
    oreslang_source_main_retire(&context);
    if (context.scratch) {
        (void)ores_record_region_scratch_end();
        (void)ores_string_region_scratch_end();
        context.scratch = false;
    }
    context.plans.clear();
    context.streams.clear();
    context.statements.clear();
    context.connections.clear();
    require(ores_record_region_root_detach(context.records));
    require(ores_record_region_root_drop(context.records));
    context.records = nullptr;
    const bool healthy = ores_string_region_end() == 0;
    std::free(context.storage);
    context.storage = nullptr;
    if (context.retained.execution_id)
        require(ores_native_actor_scheduler_complete_retained_data(context.scheduler, context.retained));
    context.retained = {};
    const int signal = context.cancellation.load(std::memory_order_acquire);
    if (signal)
        context.exit_code = 128 + signal;
    else if (!success || !healthy)
        context.exit_code = 1;
    {
        std::lock_guard<std::mutex> lock(context.finish_mutex);
        context.done = true;
    }
    context.finished.notify_all();
}
void guest_turn(OresSourceRootContextV1 &context, bool resume) {
    require(!active);
    active = &context;
    if (resume)
        attach(context);
    else {
        require(ores_string_region_begin(0) == 0);
        require(ores_record_region_root_create(&context.records));
        require(ores_record_region_root_attach(context.records));
    }
    if (context.cancellation.load(std::memory_order_acquire))
        retire(context, false);
    else {
        ++context.guest_turns;
        int64_t status = ORES_SOURCE_ROOT_FAILED;
        try {
            status = resume ? oreslang_source_main_resume(&context, context.pending.pc)
                            : oreslang_source_main_init(&context);
        } catch (const std::exception &) {
            // A trusted host allocation failure cannot become a guest value.
            status = ORES_SOURCE_ROOT_FAILED;
        }
        if (status == ORES_SOURCE_ROOT_SUSPENDED && context.pending.kind != PendingKind::none &&
            !context.pending.completed) {
            detach(context);
            arm_pending(context);
        } else
            retire(context,
                   status == ORES_SOURCE_ROOT_COMPLETED && context.pending.kind == PendingKind::none);
    }
    active = nullptr;
}
void data(void *raw, size_t slot, uint64_t payload) {
    auto &context = *static_cast<OresSourceRootContextV1 *>(raw);
    if (slot) {
        actor_turn(context, slot, payload);
        return;
    }
    require(payload == 0);
    guest_turn(context, false);
}
void wake(void *raw, size_t slot, OresNativeWakeTicket ticket, OresNativeWakeOutcome outcome) {
    auto &context = *static_cast<OresSourceRootContextV1 *>(raw);
    require(slot == 0 && ores_native_actor_scheduler_is_current_wake(context.scheduler, ticket));
    if (ticket.continuation_slot != 1) {
        require(ticket.continuation_slot > 2);
        task_wake(context, ticket, outcome);
        return;
    }
    {
        std::lock_guard<std::mutex> lock(context.wake_mutex);
        context.ticket = {};
    }
    ++context.readiness_wakes;
    if (outcome == ORES_NATIVE_WAKE_CANCELLED || context.cancellation.load(std::memory_order_acquire)) {
        require(!active);
        active = &context;
        attach(context);
        retire(context, false);
        active = nullptr;
        return;
    }
    if (outcome != ORES_NATIVE_WAKE_READY && local_pending(context.pending.kind)) {
        require(!active);
        active = &context;
        attach(context);
        retire(context, false);
        active = nullptr;
        return;
    }
    if (outcome != ORES_NATIVE_WAKE_READY) {
        // Native readiness failure is delivered as a checked typed I/O error.
        auto &pending = context.pending;
        if (pending.kind == PendingKind::read) {
            size_t ordinal = 0;
            if (pending.plan || !pending.inline_streams.empty()) {
                const auto &streams =
                    pending.plan ? context.plans.at(pending.plan).streams : pending.inline_streams;
                const auto cursor =
                    pending.plan ? context.plans.at(pending.plan).cursor : pending.inline_cursor;
                const auto stdin = std::find(streams.begin(), streams.end(), context.stdin_handle);
                ordinal = stdin == streams.end() ? cursor : static_cast<size_t>(stdin - streams.begin());
            }
            pending.line =
                LineResult{ORES_SOURCE_LINE_ERROR, ordinal, {}, io_failure(EIO, "read readiness failed")};
        } else
            pending.write_error = io_failure(EIO, "write readiness failed");
        pending.completed = true;
    }
    if (complete_pending(context))
        guest_turn(context, true);
    else
        arm_pending(context);
}
int retained_cleanup(void *, size_t, OresNativeRetainedDataTicket) {
    // The trusted process root always retires its retained DATA in its own
    // wake continuation. An asynchronous STOP is not an alternate consumer.
    return 0;
}
class Nonblocking {
    std::array<int, 3> saved_{-1, -1, -1};

  public:
    explicit Nonblocking(std::array<int, 3> &endpoints) {
        for (int fd = 0; fd < 3; ++fd) {
            saved_[fd] = fcntl(fd, F_GETFL);
            if (saved_[fd] < 0 && errno == EBADF) {
                endpoints[fd] = -1;
                continue;
            }
            if (saved_[fd] < 0 || fcntl(fd, F_SETFL, saved_[fd] | O_NONBLOCK) < 0) {
                for (int prior = 0; prior < fd; ++prior)
                    if (saved_[prior] >= 0)
                        (void)fcntl(prior, F_SETFL, saved_[prior]);
                throw std::runtime_error("stdio endpoint descriptor unavailable");
            }
            endpoints[fd] = fd;
        }
    }
    ~Nonblocking() {
        for (int fd = 0; fd < 3; ++fd)
            if (saved_[fd] >= 0)
                (void)fcntl(fd, F_SETFL, saved_[fd]);
    }
};
int run(OresSourceRootContextV1 &context) {
    Nonblocking endpoints(context.stdio);
    require(::signal(SIGPIPE, SIG_IGN) != SIG_ERR);
    sigset_t signals;
    require(sigemptyset(&signals) == 0 && sigaddset(&signals, SIGINT) == 0 &&
            sigaddset(&signals, SIGTERM) == 0);
    require(pthread_sigmask(SIG_BLOCK, &signals, nullptr) == 0);
    OresNativeVMConfig config{};
    OresNativeVMWakeConfig wakes{};
    OresNativeVMTaskConfig tasks{};
    require(load_descriptors(context));
    for (auto &domain : config.domains) {
        domain.actor_slots = 1;
        domain.mailbox_capacity = 1;
        domain.carrier_workers = 1;
        domain.on_message = data;
        domain.context = &context;
    }
    auto &main = config.domains[ORES_NATIVE_VM_MAIN];
    main.carrier_workers = context.config.carriers;
    if (!context.descriptors.empty()) {
        main.actor_slots = max_local_actors + 1;
        main.mailbox_capacity = max_handles;
        main.on_failure = child_failure;
    }
    wakes.domains[ORES_NATIVE_VM_MAIN] = wake;
    tasks.on_task[ORES_NATIVE_VM_MAIN] = scheduled_task;
    tasks.on_task_cancel[ORES_NATIVE_VM_MAIN] = cancelled_task;
    context.vm = ores_native_vm_open_with_wakes_and_tasks(&config, &wakes, &tasks);
    require(context.vm);
    context.scheduler = ores_native_vm_host_scheduler(context.vm, ORES_NATIVE_VM_MAIN);
    require(context.scheduler &&
            ores_native_actor_scheduler_configure_retained_cleanup(context.scheduler, retained_cleanup));
    require(ores_native_actor_scheduler_configure_timers(context.scheduler, 8));
    require(ores_native_actor_scheduler_configure_io(context.scheduler, 8));
    context.root = ores_native_actor_scheduler_spawn(context.scheduler, 0);
    require(context.root.scheduler_domain &&
            ores_native_actor_scheduler_try_send(context.scheduler, context.root, 0) ==
                ORES_NATIVE_SEND_ACCEPTED);
    std::unique_lock<std::mutex> lock(context.finish_mutex);
    while (!context.done) {
        context.finished.wait_for(lock, std::chrono::milliseconds(10));
        sigset_t pending;
        require(sigpending(&pending) == 0);
        if (!context.cancellation.load(std::memory_order_acquire) &&
            (sigismember(&pending, SIGINT) || sigismember(&pending, SIGTERM))) {
            int signal;
            require(sigwait(&signals, &signal) == 0);
            context.cancellation.store(signal, std::memory_order_release);
            std::lock_guard<std::mutex> wake_lock(context.wake_mutex);
            if (context.ticket.slot_generation)
                (void)ores_native_actor_scheduler_publish_wake(context.scheduler, context.ticket,
                                                               ORES_NATIVE_WAKE_CANCELLED);
        }
    }
    lock.unlock();
    require(ores_native_actor_scheduler_drain(context.scheduler));
    require(ores_native_actor_scheduler_pending_io_watches(context.scheduler) == 0);
    require(ores_native_actor_scheduler_pending_timers(context.scheduler) == 0);
    ores_native_vm_retire(context.vm);
    require(ores_native_vm_close(context.vm));
    context.vm = nullptr;
    return context.exit_code;
}
} // namespace

extern "C" int32_t ores_source_root_storage(OresSourceRootContextV1 *ctx, uint64_t bytes, uint64_t alignment,
                                            void **out) {
    auto *context = current(true);
    if (!context || context != ctx || !out || !bytes || bytes > 64u * 1024 * 1024 ||
        alignment < sizeof(void *) || alignment > 4096 || (alignment & (alignment - 1)))
        return ORES_SOURCE_OP_DENIED;
    if (!context->storage) {
        if (context->retiring || posix_memalign(&context->storage, alignment, bytes))
            return ORES_SOURCE_OP_DENIED;
        std::memset(context->storage, 0, bytes);
        context->storage_size = bytes;
        context->storage_alignment = alignment;
    }
    if (bytes != context->storage_size || alignment != context->storage_alignment)
        return ORES_SOURCE_OP_DENIED;
    *out = context->storage;
    return ORES_SOURCE_OP_OK;
}
extern "C" int32_t ores_source_root_set_exit_code(int64_t code) {
    auto *ctx = current();
    if (!ctx || ctx->exit_set || ctx->pending.kind != PendingKind::none)
        return ORES_SOURCE_OP_DENIED;
    ctx->exit_code = static_cast<int>(static_cast<uint64_t>(code) & UINT64_C(255));
    ctx->exit_set = true;
    return ORES_SOURCE_OP_OK;
}
extern "C" int32_t ores_source_root_scratch_begin(OresSourceRootContextV1 *ctx) {
    auto *context = current();
    if (!context || context != ctx || context->scratch)
        return ORES_SOURCE_OP_DENIED;
    if (!ores_record_region_scratch_begin_exclusive())
        return ORES_SOURCE_OP_DENIED;
    if (!ores_string_region_scratch_begin()) {
        (void)ores_record_region_scratch_end();
        return ORES_SOURCE_OP_DENIED;
    }
    context->scratch = true;
    return ORES_SOURCE_OP_OK;
}
extern "C" int32_t ores_source_root_scratch_end(OresSourceRootContextV1 *ctx) {
    auto *context = current(true);
    if (!context || context != ctx || !context->scratch)
        return ORES_SOURCE_OP_DENIED;
    const bool record_ok = ores_record_region_scratch_end() != 0;
    const bool text_ok = ores_string_region_scratch_end() != 0;
    context->scratch = false;
    return record_ok && text_ok ? ORES_SOURCE_OP_OK : ORES_SOURCE_OP_DENIED;
}
extern "C" int32_t ores_source_cli_args_count(int64_t *out) {
    auto *ctx = current();
    if (!ctx || !out)
        return ORES_SOURCE_OP_DENIED;
    *out = static_cast<int64_t>(ctx->config.arguments.size());
    return ORES_SOURCE_OP_OK;
}
extern "C" int32_t ores_source_cli_arg(int64_t index, int64_t *out) {
    auto *ctx = current();
    if (!ctx || !out || index < 0 || static_cast<uint64_t>(index) >= ctx->config.arguments.size())
        return ORES_SOURCE_OP_DENIED;
    auto value = publish_string(ctx->config.arguments[static_cast<size_t>(index)]);
    if (!value)
        return ORES_SOURCE_OP_DENIED;
    *out = value;
    return ORES_SOURCE_OP_OK;
}
extern "C" int32_t ores_source_cli_stdin(int64_t *out) {
    auto *ctx = current();
    if (!ctx || !out)
        return ORES_SOURCE_OP_DENIED;
    if (!ctx->stdin_handle) {
        ctx->stdin_handle = ctx->new_handle();
        Stream stream;
        stream.stdin_stream = true;
        stream.process_fd = ctx->stdio[0];
        ctx->streams.emplace(ctx->stdin_handle, std::move(stream));
    }
    *out = ctx->stdin_handle;
    return ORES_SOURCE_OP_OK;
}
extern "C" int32_t ores_source_cli_tail_open(int64_t path, int64_t window, int64_t *out,
                                             OresSourceErrorV1 *error) {
    auto *ctx = current();
    if (!ctx || !out || !error)
        return ORES_SOURCE_OP_DENIED;
    if (window < 1 || window > 10000 || ctx->streams.size() >= max_handles)
        return failure(io_failure(error_limit, "tail window or resource limit"), error);
    Failure reason;
    auto granted = authorized_path(*ctx, path, reason);
    if (!granted)
        return failure(reason, error);
    Stream stream;
    stream.path = *granted;
    stream.file = open_regular(stream.path, stream.identity, reason);
    if (!stream.file || !seed_tail(stream, static_cast<size_t>(window), reason))
        return failure(reason, error);
    const auto handle = ctx->new_handle();
    ctx->streams.emplace(handle, std::move(stream));
    *out = handle;
    return ORES_SOURCE_OP_OK;
}
extern "C" int32_t ores_source_cli_tail_initial_count(int64_t tail, int64_t *out) {
    auto *ctx = current();
    if (!ctx || !out)
        return ORES_SOURCE_OP_DENIED;
    auto i = ctx->streams.find(tail);
    if (i == ctx->streams.end() || i->second.stdin_stream || i->second.initial_released)
        return ORES_SOURCE_OP_DENIED;
    *out = static_cast<int64_t>(i->second.initial.size());
    return ORES_SOURCE_OP_OK;
}
extern "C" int32_t ores_source_cli_tail_initial_at(int64_t tail, int64_t index, int64_t *out) {
    auto *ctx = current();
    if (!ctx || !out || index < 0)
        return ORES_SOURCE_OP_DENIED;
    auto i = ctx->streams.find(tail);
    if (i == ctx->streams.end() || i->second.stdin_stream || i->second.initial_released ||
        static_cast<uint64_t>(index) >= i->second.initial.size())
        return ORES_SOURCE_OP_DENIED;
    auto value = publish_string(i->second.initial[static_cast<size_t>(index)]);
    if (!value)
        return ORES_SOURCE_OP_DENIED;
    *out = value;
    return ORES_SOURCE_OP_OK;
}
extern "C" int32_t ores_source_cli_tail_initial_release(int64_t tail) {
    auto *ctx = current();
    if (!ctx)
        return ORES_SOURCE_OP_DENIED;
    auto i = ctx->streams.find(tail);
    if (i == ctx->streams.end() || i->second.stdin_stream || i->second.initial_released)
        return ORES_SOURCE_OP_DENIED;
    std::vector<std::string>().swap(i->second.initial);
    i->second.initial_released = true;
    return ORES_SOURCE_OP_OK;
}
extern "C" int32_t ores_source_cli_tail_close(int64_t tail, OresSourceErrorV1 *error) {
    auto *ctx = current(true);
    if (!ctx || !error)
        return ORES_SOURCE_OP_DENIED;
    auto i = ctx->streams.find(tail);
    if (i == ctx->streams.end() || i->second.stdin_stream)
        return ORES_SOURCE_OP_DENIED;
    for (const auto &plan : ctx->plans)
        if (std::find(plan.second.streams.begin(), plan.second.streams.end(), tail) !=
            plan.second.streams.end())
            return ORES_SOURCE_OP_DENIED;
    ctx->streams.erase(i);
    return ORES_SOURCE_OP_OK;
}
extern "C" int32_t ores_source_cli_select_plan(const int64_t *streams, uint64_t count, int64_t *out) {
    auto *ctx = current();
    if (!ctx || !streams || !out || !count || count > 32 || ctx->plans.size() >= max_handles)
        return ORES_SOURCE_OP_DENIED;
    std::set<int64_t> unique;
    for (uint64_t i = 0; i < count; ++i) {
        auto stream = ctx->streams.find(streams[i]);
        if (stream == ctx->streams.end() ||
            (!stream->second.stdin_stream && !stream->second.initial_released) ||
            !unique.insert(streams[i]).second)
            return ORES_SOURCE_OP_DENIED;
    }
    const auto handle = ctx->new_handle();
    ctx->plans.emplace(handle, Plan{{streams, streams + count}, 0});
    *out = handle;
    return ORES_SOURCE_OP_OK;
}
extern "C" int32_t ores_source_cli_select_plan_close(int64_t plan) {
    auto *ctx = current(true);
    if (!ctx || (ctx->pending.plan == plan && ctx->pending.kind == PendingKind::read))
        return ORES_SOURCE_OP_DENIED;
    return ctx->plans.erase(plan) == 1 ? ORES_SOURCE_OP_OK : ORES_SOURCE_OP_DENIED;
}
extern "C" int32_t ores_source_cli_read_line(int64_t stream, int64_t pc) {
    auto *ctx = current();
    if (!ctx || !ctx->streams.count(stream) || pc <= 0 || ctx->pending.kind != PendingKind::none)
        return ORES_SOURCE_AWAIT_DENIED;
    const auto &endpoint = ctx->streams.at(stream);
    if (!endpoint.stdin_stream && !endpoint.initial_released)
        return ORES_SOURCE_AWAIT_DENIED;
    ctx->pending.kind = PendingKind::read;
    ctx->pending.stream = stream;
    ctx->pending.pc = pc;
    return complete_pending(*ctx) ? ORES_SOURCE_AWAIT_READY : ORES_SOURCE_AWAIT_PARKED;
}
extern "C" int32_t ores_source_cli_select_line(int64_t plan, int64_t pc) {
    auto *ctx = current();
    if (!ctx || !ctx->plans.count(plan) || pc <= 0 || ctx->pending.kind != PendingKind::none)
        return ORES_SOURCE_AWAIT_DENIED;
    ctx->pending.kind = PendingKind::read;
    ctx->pending.plan = plan;
    ctx->pending.pc = pc;
    return complete_pending(*ctx) ? ORES_SOURCE_AWAIT_READY : ORES_SOURCE_AWAIT_PARKED;
}
extern "C" int32_t ores_source_cli_select_once(const int64_t *streams, uint64_t count, int64_t cursor,
                                               int64_t pc) {
    auto *ctx = current();
    if (!ctx || !streams || !count || count > 32 || cursor < 0 || pc <= 0 ||
        ctx->pending.kind != PendingKind::none)
        return ORES_SOURCE_AWAIT_DENIED;
    std::set<int64_t> unique;
    for (uint64_t i = 0; i < count; ++i) {
        auto stream = ctx->streams.find(streams[i]);
        if (stream == ctx->streams.end() ||
            (!stream->second.stdin_stream && !stream->second.initial_released) ||
            !unique.insert(streams[i]).second)
            return ORES_SOURCE_AWAIT_DENIED;
    }
    ctx->pending.kind = PendingKind::read;
    ctx->pending.inline_streams.assign(streams, streams + count);
    ctx->pending.inline_cursor = static_cast<size_t>(static_cast<uint64_t>(cursor) % count);
    ctx->pending.pc = pc;
    return complete_pending(*ctx) ? ORES_SOURCE_AWAIT_READY : ORES_SOURCE_AWAIT_PARKED;
}
extern "C" int32_t ores_source_cli_line_result(OresSourceLineReceiptV1 *out) {
    auto *ctx = current();
    if (!ctx || !out || ctx->pending.kind != PendingKind::read || !ctx->pending.completed ||
        !ctx->pending.line)
        return ORES_SOURCE_OP_DENIED;
    auto &line = *ctx->pending.line;
    OresSourceLineReceiptV1 value{};
    value.ordinal = static_cast<int64_t>(line.ordinal);
    value.kind = line.kind;
    if (line.kind == ORES_SOURCE_LINE_VALUE) {
        value.text = publish_string(line.text);
        if (!value.text)
            return ORES_SOURCE_OP_DENIED;
    } else if (line.kind == ORES_SOURCE_LINE_ERROR && !publish_failure(line.error, value.error))
        return ORES_SOURCE_OP_DENIED;
    *out = value;
    ctx->pending = {};
    return ORES_SOURCE_OP_OK;
}
extern "C" int32_t ores_source_cli_write(int64_t channel, int64_t text, int64_t newline, int64_t pc) {
    auto *ctx = current();
    if (!ctx || channel < 1 || channel > 3 || (newline != 0 && newline != 1) || pc <= 0 ||
        ctx->pending.kind != PendingKind::none)
        return ORES_SOURCE_AWAIT_DENIED;
    auto string = string_value(text);
    if (!string || string->size() > max_output_record)
        return ORES_SOURCE_AWAIT_DENIED;
    ctx->pending.kind = PendingKind::write;
    ctx->pending.pc = pc;
    ctx->pending.fd = channel == 1 ? ctx->stdio[1] : ctx->stdio[2];
    ctx->pending.output = std::move(*string);
    if (newline)
        ctx->pending.output += '\n';
    ctx->pending.deadline = now_ns() + output_deadline_ns;
    return complete_pending(*ctx) ? ORES_SOURCE_AWAIT_READY : ORES_SOURCE_AWAIT_PARKED;
}
extern "C" int32_t ores_source_cli_write_result(OresSourceErrorV1 *error) {
    auto *ctx = current();
    if (!ctx || !error || ctx->pending.kind != PendingKind::write || !ctx->pending.completed)
        return ORES_SOURCE_OP_DENIED;
    const int32_t result =
        ctx->pending.write_error ? failure(*ctx->pending.write_error, error) : ORES_SOURCE_OP_OK;
    ctx->pending = {};
    return result;
}

namespace {
Failure db_failure(sqlite3 *db, int code, std::string_view operation) {
    const char *message = db ? sqlite3_errmsg(db) : sqlite3_errstr(code);
    return {code, std::string(operation) + ": " + (message ? message : "SQLite error")};
}
int readonly_query(void *, int operation, const char *, const char *second, const char *, const char *) {
    switch (operation) {
    case SQLITE_SELECT:
    case SQLITE_READ:
    case SQLITE_RECURSIVE:
        return SQLITE_OK;
    case SQLITE_FUNCTION: {
        if (!second)
            return SQLITE_DENY;
        const std::string_view name(second);
        if (name == "load_extension" || name == "readfile" || name == "writefile" || name == "fts3_tokenizer")
            return SQLITE_DENY;
        return SQLITE_OK;
    }
    default:
        return SQLITE_DENY;
    }
}
int query_progress(void *raw) {
    auto &db = *static_cast<Database *>(raw);
    return (db.cancellation && db.cancellation->load(std::memory_order_acquire)) ||
           (db.deadline && now_ns() >= db.deadline);
}
constexpr uint64_t query_deadline_ns = 1000000000ull;
} // namespace
extern "C" int32_t ores_source_cli_sqlite_open_readonly(int64_t path, int64_t *out,
                                                        OresSourceErrorV1 *error) {
    auto *ctx = current();
    if (!ctx || !out || !error)
        return ORES_SOURCE_OP_DENIED;
    if (ctx->connections.size() >= max_handles)
        return failure(db_failure(nullptr, SQLITE_FULL, "SQLite connection quota"), error);
    Failure denied;
    auto granted = authorized_path(*ctx, path, denied);
    if (!granted)
        return failure(denied, error);
    struct stat before{}, after{};
    auto admitted = open_regular(*granted, before, denied);
    if (!admitted)
        return failure(denied, error);
    auto connection = std::make_unique<Database>();
    int flags = SQLITE_OPEN_READONLY | SQLITE_OPEN_NOMUTEX;
#ifdef SQLITE_OPEN_NOFOLLOW
    flags |= SQLITE_OPEN_NOFOLLOW;
#endif
    const int status = sqlite3_open_v2(granted->c_str(), &connection->connection, flags, nullptr);
    if (status != SQLITE_OK)
        return failure(db_failure(connection->connection, status, "open read-only database"), error);
    auto verified = open_regular(*granted, after, denied);
    if (!verified || !same_file(before, after) || sqlite3_db_readonly(connection->connection, "main") != 1)
        return failure(io_failure(EACCES, "database path or read-only capability changed"), error);
    sqlite3_extended_result_codes(connection->connection, 1);
    sqlite3_busy_timeout(connection->connection, 0);
    sqlite3_limit(connection->connection, SQLITE_LIMIT_LENGTH, 1024 * 1024);
    sqlite3_limit(connection->connection, SQLITE_LIMIT_SQL_LENGTH, 65536);
    sqlite3_limit(connection->connection, SQLITE_LIMIT_COLUMN, 128);
    sqlite3_limit(connection->connection, SQLITE_LIMIT_VARIABLE_NUMBER, 128);
    sqlite3_limit(connection->connection, SQLITE_LIMIT_ATTACHED, 0);
    sqlite3_limit(connection->connection, SQLITE_LIMIT_VDBE_OP, 100000);
#ifdef SQLITE_DBCONFIG_DEFENSIVE
    if (sqlite3_db_config(connection->connection, SQLITE_DBCONFIG_DEFENSIVE, 1, nullptr) != SQLITE_OK)
        return failure(db_failure(connection->connection, SQLITE_ERROR, "configure SQLite defensive mode"),
                       error);
#endif
#ifdef SQLITE_DBCONFIG_TRUSTED_SCHEMA
    if (sqlite3_db_config(connection->connection, SQLITE_DBCONFIG_TRUSTED_SCHEMA, 0, nullptr) != SQLITE_OK)
        return failure(db_failure(connection->connection, SQLITE_ERROR, "configure SQLite schema trust"),
                       error);
#endif
    if (sqlite3_set_authorizer(connection->connection, readonly_query, nullptr) != SQLITE_OK)
        return failure(db_failure(connection->connection, SQLITE_ERROR, "configure SQLite read authority"),
                       error);
    connection->cancellation = &ctx->cancellation;
    sqlite3_progress_handler(connection->connection, 1000, query_progress, connection.get());
    const auto handle = ctx->new_handle();
    ctx->connections.emplace(handle, std::move(connection));
    *out = handle;
    return ORES_SOURCE_OP_OK;
}
extern "C" int32_t ores_source_cli_sqlite_prepare(int64_t connection, int64_t sql, int64_t *out,
                                                  OresSourceErrorV1 *error) {
    auto *ctx = current();
    if (!ctx || !out || !error)
        return ORES_SOURCE_OP_DENIED;
    auto found = ctx->connections.find(connection);
    if (found == ctx->connections.end())
        return ORES_SOURCE_OP_DENIED;
    auto text = string_value(sql);
    if (!text)
        return ORES_SOURCE_OP_DENIED;
    auto &db = *found->second;
    if (text->empty() || text->size() > max_line || text->find('\0') != std::string::npos ||
        ctx->statements.size() >= max_handles)
        return failure(db_failure(nullptr, SQLITE_TOOBIG, "SQLite statement bounds"), error);
    auto stmt = std::make_unique<Statement>();
    const char *tail = nullptr;
    db.deadline = now_ns() + query_deadline_ns;
    const int status = sqlite3_prepare_v2(db.connection, text->data(), static_cast<int>(text->size()),
                                          &stmt->statement, &tail);
    db.deadline = 0;
    if (status != SQLITE_OK)
        return failure(db_failure(db.connection, status, "prepare read-only statement"), error);
    if (!stmt->statement || !tail || !sqlite3_stmt_readonly(stmt->statement) ||
        std::any_of(tail, static_cast<const char *>(text->data()) + text->size(),
                    [](char ch) { return ch != ' ' && ch != '\t' && ch != '\r' && ch != '\n'; }))
        return failure(db_failure(nullptr, SQLITE_AUTH, "expected one read-only SQL statement"), error);
    const auto handle = ctx->new_handle();
    stmt->connection = connection;
    ctx->statements.emplace(handle, std::move(stmt));
    *out = handle;
    return ORES_SOURCE_OP_OK;
}
extern "C" int32_t ores_source_cli_sqlite_bind_text(int64_t statement, int64_t index, int64_t value,
                                                    OresSourceErrorV1 *error) {
    auto *ctx = current();
    if (!ctx || !error)
        return ORES_SOURCE_OP_DENIED;
    auto found = ctx->statements.find(statement);
    if (found == ctx->statements.end())
        return ORES_SOURCE_OP_DENIED;
    auto &slot = *found->second;
    if (slot.row || slot.done)
        return ORES_SOURCE_OP_DENIED;
    auto text = string_value(value);
    if (!text)
        return ORES_SOURCE_OP_DENIED;
    if (index <= 0 || index > sqlite3_bind_parameter_count(slot.statement) || text->size() > max_line)
        return failure(db_failure(nullptr, SQLITE_RANGE, "SQLite text binding bounds"), error);
    const auto status = sqlite3_bind_text(slot.statement, static_cast<int>(index), text->data(),
                                          static_cast<int>(text->size()), SQLITE_TRANSIENT);
    if (status != SQLITE_OK)
        return failure(db_failure(sqlite3_db_handle(slot.statement), status, "SQLite text binding"), error);
    return ORES_SOURCE_OP_OK;
}
extern "C" int32_t ores_source_cli_sqlite_step(int64_t statement, int64_t *row, OresSourceErrorV1 *error) {
    auto *ctx = current();
    if (!ctx || !row || !error)
        return ORES_SOURCE_OP_DENIED;
    auto found = ctx->statements.find(statement);
    if (found == ctx->statements.end())
        return ORES_SOURCE_OP_DENIED;
    auto &slot = *found->second;
    if (slot.done)
        return ORES_SOURCE_OP_DENIED;
    auto &db = *ctx->connections.at(slot.connection);
    db.deadline = now_ns() + query_deadline_ns;
    const auto status = sqlite3_step(slot.statement);
    db.deadline = 0;
    slot.row = status == SQLITE_ROW;
    slot.done = status != SQLITE_ROW;
    if (status != SQLITE_ROW && status != SQLITE_DONE)
        return failure(db_failure(db.connection, status, "SQLite step failed"), error);
    *row = slot.row ? 1 : 0;
    return ORES_SOURCE_OP_OK;
}
extern "C" int32_t ores_source_cli_sqlite_column_text(int64_t statement, int64_t index, int64_t *out,
                                                      OresSourceErrorV1 *error) {
    auto *ctx = current();
    if (!ctx || !out || !error)
        return ORES_SOURCE_OP_DENIED;
    auto found = ctx->statements.find(statement);
    if (found == ctx->statements.end())
        return ORES_SOURCE_OP_DENIED;
    auto &slot = *found->second;
    if (!slot.row || index < 0 || index >= sqlite3_column_count(slot.statement))
        return ORES_SOURCE_OP_DENIED;
    const auto column = static_cast<int>(index);
    if (sqlite3_column_type(slot.statement, column) != SQLITE_TEXT)
        return failure(db_failure(nullptr, SQLITE_MISMATCH, "SQLite column is not text"), error);
    const auto *text = reinterpret_cast<const char *>(sqlite3_column_text(slot.statement, column));
    const int size = sqlite3_column_bytes(slot.statement, column);
    if (size < 0 || static_cast<size_t>(size) > max_line)
        return failure(db_failure(nullptr, SQLITE_TOOBIG, "SQLite text field exceeds limit"), error);
    if (!text && size)
        return failure(db_failure(nullptr, SQLITE_NOMEM, "SQLite text field allocation"), error);
    const std::string_view value(text ? text : "", static_cast<size_t>(size));
    if (!valid_text(value))
        return failure(db_failure(nullptr, SQLITE_MISMATCH, "SQLite text field is invalid UTF-8"), error);
    const auto handle = publish_string(value);
    if (!handle)
        return ORES_SOURCE_OP_DENIED;
    *out = handle;
    return ORES_SOURCE_OP_OK;
}
extern "C" int32_t ores_source_cli_sqlite_statement_close(int64_t statement, OresSourceErrorV1 *error) {
    auto *ctx = current(true);
    if (!ctx || !error)
        return ORES_SOURCE_OP_DENIED;
    auto found = ctx->statements.find(statement);
    if (found == ctx->statements.end())
        return ORES_SOURCE_OP_DENIED;
    auto &slot = *found->second;
    auto *db = sqlite3_db_handle(slot.statement);
    const auto status = sqlite3_finalize(std::exchange(slot.statement, nullptr));
    ctx->statements.erase(found);
    if (status != SQLITE_OK)
        return failure(db_failure(db, status, "SQLite statement close"), error);
    return ORES_SOURCE_OP_OK;
}
extern "C" int32_t ores_source_cli_sqlite_connection_close(int64_t connection, OresSourceErrorV1 *error) {
    auto *ctx = current(true);
    if (!ctx || !error)
        return ORES_SOURCE_OP_DENIED;
    auto found = ctx->connections.find(connection);
    if (found == ctx->connections.end())
        return ORES_SOURCE_OP_DENIED;
    for (const auto &stmt : ctx->statements)
        if (stmt.second->connection == connection)
            return ORES_SOURCE_OP_DENIED;
    auto &value = *found->second;
    const auto status = sqlite3_close(value.connection);
    if (status != SQLITE_OK)
        return failure(db_failure(value.connection, status, "SQLite connection close"), error);
    value.connection = nullptr;
    ctx->connections.erase(found);
    return ORES_SOURCE_OP_OK;
}
int main(int argc, char **argv) {
    try {
        OresSourceRootContextV1 context(options(argc, argv));
        return run(context);
    } catch (const std::exception &error) {
        std::fprintf(stderr, "Atto native source launcher: %s\n", error.what());
        return 1;
    }
}
extern "C" int32_t ores_source_cli_actor_spawn(uint64_t descriptor, const int64_t *arguments,
                                                uint64_t count, int64_t *out) {
    auto *context = current();
    (void)arguments;
    if (!context || !out || descriptor >= context->descriptors.size() || count ||
        context->next_actor_slot > max_local_actors)
        return ORES_SOURCE_OP_DENIED;
    std::lock_guard<std::mutex> guard(context->mailbox_mutex);
    const auto id = context->new_handle();
    const auto actor = ores_native_actor_scheduler_spawn(context->scheduler, context->next_actor_slot);
    if (!actor.scheduler_domain)
        return ORES_SOURCE_OP_DENIED;
    ++context->next_actor_slot;
    if (!ores_native_actor_scheduler_bind_supervisor(context->scheduler, context->root, actor)) {
        require(ores_native_actor_scheduler_stop_sealed(context->scheduler, actor));
        return ORES_SOURCE_OP_DENIED;
    }
    context->actors.emplace(id, LocalActor{actor, &context->descriptors[descriptor], false});
    *out = id;
    return ORES_SOURCE_OP_OK;
}
extern "C" int32_t ores_source_cli_actor_request(int64_t actor, int64_t payload, int64_t *out_future) {
    int64_t task_id = 0;
    Pending *pending = nullptr;
    auto *context = request_caller(task_id, pending);
    if (!context || !out_future || pending->kind != PendingKind::none)
        return ORES_SOURCE_OP_DENIED;
    std::lock_guard<std::mutex> guard(context->mailbox_mutex);
    const auto found = context->actors.find(actor);
    if (found == context->actors.end() || context->requests.size() >= max_handles)
        return ORES_SOURCE_OP_DENIED;
    auto request = std::make_unique<Request>();
    request->id = context->new_handle();
    request->caller_task = task_id;
    request->actor = actor;
    if (!snapshot(found->second.descriptor->payload, payload, request->payload))
        return ORES_SOURCE_OP_DENIED;
    const auto id = request->id;
    auto *bound = request.get();
    context->requests.emplace(id, std::move(request));
    const auto admitted = ores_native_actor_scheduler_try_send_receipted(context->scheduler, found->second.ref,
                                                                      static_cast<uint64_t>(id), &bound->sequence);
    if (admitted != ORES_NATIVE_SEND_ACCEPTED)
        fail_request(*context, *bound, ORES_SOURCE_REQUEST_SEND_ERROR, io_failure(ECANCELED, "actor admission denied"));
    *out_future = id;
    return ORES_SOURCE_OP_OK;
}
extern "C" int32_t ores_source_cli_actor_stage_reply(int64_t mail, int64_t reply, OresSourceErrorV1 *error) {
    if (!active_actor || !error || active_actor->request->id != mail || active_actor->actor->descriptor->unary)
        return ORES_SOURCE_OP_DENIED;
    auto &invocation = *active_actor;
    uint64_t sequence = 0;
    if (!ores_native_actor_scheduler_current_data_mail_sequence(invocation.owner->scheduler, invocation.actor->ref,
                                                                &sequence) || sequence != invocation.request->sequence)
        return ORES_SOURCE_OP_DENIED;
    if (invocation.request->reply)
        return failure(io_failure(EALREADY, "reply already staged"), error);
    TransferValue value;
    if (!snapshot(invocation.actor->descriptor->reply, reply, value))
        return ORES_SOURCE_OP_DENIED;
    invocation.request->reply = std::move(value);
    return ORES_SOURCE_OP_OK;
}
extern "C" int32_t ores_source_cli_actor_await_request(int64_t future, int64_t pc) {
    int64_t task_id = 0;
    Pending *pending = nullptr;
    auto *context = request_caller(task_id, pending);
    if (!context || pc <= 0 || pending->kind != PendingKind::none)
        return ORES_SOURCE_AWAIT_DENIED;
    std::lock_guard<std::mutex> guard(context->mailbox_mutex);
    const auto found = context->requests.find(future);
    if (found == context->requests.end() || found->second->caller_task != task_id)
        return ORES_SOURCE_AWAIT_DENIED;
    pending->kind = PendingKind::actor_request;
    pending->pc = pc;
    pending->future = future;
    return complete_local_pending_locked(*context, *pending) ? ORES_SOURCE_AWAIT_READY : ORES_SOURCE_AWAIT_PARKED;
}
extern "C" int32_t ores_source_cli_actor_request_result(OresSourceRequestReceiptV1 *out) {
    int64_t task_id = 0;
    Pending *pending = nullptr;
    auto *context = request_caller(task_id, pending);
    if (!context || !out || pending->kind != PendingKind::actor_request || !pending->completed)
        return ORES_SOURCE_OP_DENIED;
    std::lock_guard<std::mutex> guard(context->mailbox_mutex);
    const auto found = context->requests.find(pending->future);
    if (found == context->requests.end() || found->second->caller_task != task_id || !found->second->completed)
        return ORES_SOURCE_OP_DENIED;
    auto &request = *found->second;
    OresSourceRequestReceiptV1 receipt{};
    if (request.reply) {
        receipt.kind = ORES_SOURCE_REQUEST_OK;
        if (!materialize(*request.reply, receipt.value))
            return ORES_SOURCE_OP_DENIED;
    } else {
        receipt.kind = ORES_SOURCE_REQUEST_ERR;
        receipt.error_phase = request.error_phase;
        if (!request.error || !publish_failure(*request.error, receipt.error))
            return ORES_SOURCE_OP_DENIED;
    }
    *out = receipt;
    context->requests.erase(found);
    *pending = {};
    return ORES_SOURCE_OP_OK;
}
extern "C" int32_t ores_source_cli_actor_stop(int64_t actor) {
    auto *context = current();
    if (!context)
        return ORES_SOURCE_OP_DENIED;
    std::lock_guard<std::mutex> guard(context->mailbox_mutex);
    const auto found = context->actors.find(actor);
    if (found == context->actors.end() || found->second.stopped ||
        !ores_native_actor_scheduler_stop_sealed(context->scheduler, found->second.ref))
        return ORES_SOURCE_OP_DENIED;
    found->second.stopped = true;
    for (auto &[id, request] : context->requests) {
        (void)id;
        if (request->actor == actor && !request->completed)
            publish_waiter(*context, request->waiter);
    }
    return ORES_SOURCE_OP_OK;
}
extern "C" int32_t ores_source_cli_actor_await_done(int64_t actor, int64_t pc) {
    auto *context = current();
    if (!context || pc <= 0 || context->pending.kind != PendingKind::none)
        return ORES_SOURCE_AWAIT_DENIED;
    std::lock_guard<std::mutex> guard(context->mailbox_mutex);
    const auto found = context->actors.find(actor);
    if (found == context->actors.end() || !found->second.stopped)
        return ORES_SOURCE_AWAIT_DENIED;
    context->pending.kind = PendingKind::actor_done;
    context->pending.future = actor;
    context->pending.pc = pc;
    return complete_local_pending_locked(*context, context->pending) ? ORES_SOURCE_AWAIT_READY : ORES_SOURCE_AWAIT_PARKED;
}
extern "C" int32_t ores_source_cli_actor_done_result(void) {
    auto *context = current();
    if (!context || context->pending.kind != PendingKind::actor_done || !context->pending.completed)
        return ORES_SOURCE_OP_DENIED;
    context->pending = {};
    return ORES_SOURCE_OP_OK;
}
extern "C" int32_t ores_source_cli_task_spawn(OresSourceTaskInitV1 init, OresSourceTaskResumeV1 resume,
    OresSourceTaskRetireV1 retire, const int64_t *captures, uint64_t count, uint64_t actor_mask,
    uint64_t text_mask, const OresSourceValueShapeV1 *shape, int64_t *out_future) {
    auto *context = current();
    if (!context || !init || !resume || !shape || !out_future || (count && !captures) || count > 16 ||
        (actor_mask & text_mask) || ((actor_mask | text_mask) >> count) || !valid_shape(*shape) ||
        context->tasks.size() >= ORES_NATIVE_TASK_SLOTS_PER_ACTOR)
        return ORES_SOURCE_OP_DENIED;
    auto task = std::make_unique<OresSourceTaskContextV1>();
    task->owner = context;
    task->id = context->new_handle();
    task->init = init;
    task->resume = resume;
    task->retire = retire;
    task->result_shape = *shape;
    std::lock_guard<std::mutex> guard(context->mailbox_mutex);
    for (uint64_t i = 0; i < count; ++i) {
        TaskCapture capture;
        capture.value = captures[i];
        if (actor_mask & (UINT64_C(1) << i)) {
            const auto actor = context->actors.find(capture.value);
            if (actor == context->actors.end() || actor->second.stopped)
                return ORES_SOURCE_OP_DENIED;
        } else if (text_mask & (UINT64_C(1) << i)) {
            capture.text = string_value(capture.value);
            if (!capture.text || capture.text->size() > max_output_record || !valid_text(*capture.text))
                return ORES_SOURCE_OP_DENIED;
        }
        task->captures.push_back(std::move(capture));
    }
    const auto id = task->id;
    context->tasks.emplace(id, std::move(task));
    if (ores_native_actor_scheduler_try_schedule_task(context->scheduler, context->root, id) != ORES_NATIVE_TASK_ACCEPTED) {
        context->tasks.erase(id);
        return ORES_SOURCE_OP_DENIED;
    }
    *out_future = id;
    return ORES_SOURCE_OP_OK;
}
extern "C" int32_t ores_source_cli_task_storage(OresSourceTaskContextV1 *task, uint64_t bytes,
                                                 uint64_t alignment, void **out) {
    if (!task || active_task != task || !out || !bytes || bytes > 64u * 1024 * 1024 ||
        alignment < sizeof(void *) || alignment > 4096 || (alignment & (alignment - 1)))
        return ORES_SOURCE_OP_DENIED;
    if (!task->storage) {
        if (posix_memalign(&task->storage, alignment, bytes))
            return ORES_SOURCE_OP_DENIED;
        std::memset(task->storage, 0, bytes);
        task->storage_size = bytes;
        task->storage_alignment = alignment;
    }
    if (bytes != task->storage_size || alignment != task->storage_alignment)
        return ORES_SOURCE_OP_DENIED;
    *out = task->storage;
    return ORES_SOURCE_OP_OK;
}
extern "C" int32_t ores_source_cli_task_capture(OresSourceTaskContextV1 *task, uint64_t index, int64_t *out) {
    if (!task || active_task != task || !out || index >= task->captures.size())
        return ORES_SOURCE_OP_DENIED;
    const auto &capture = task->captures[index];
    const auto restored = capture.text ? publish_string(*capture.text) : capture.value;
    if (capture.text && !restored)
        return ORES_SOURCE_OP_DENIED;
    *out = restored;
    return ORES_SOURCE_OP_OK;
}
extern "C" int32_t ores_source_cli_task_await(int64_t future, int64_t pc) {
    auto *context = current();
    if (!context || pc <= 0 || context->pending.kind != PendingKind::none || !context->tasks.count(future))
        return ORES_SOURCE_AWAIT_DENIED;
    std::lock_guard<std::mutex> guard(context->mailbox_mutex);
    context->pending.kind = PendingKind::task_join;
    context->pending.future = future;
    context->pending.pc = pc;
    return complete_local_pending_locked(*context, context->pending) ? ORES_SOURCE_AWAIT_READY : ORES_SOURCE_AWAIT_PARKED;
}
extern "C" int32_t ores_source_cli_task_result(int64_t *out, OresSourceErrorV1 *error) {
    auto *context = current();
    if (!context || !out || !error || context->pending.kind != PendingKind::task_join || !context->pending.completed)
        return ORES_SOURCE_OP_DENIED;
    std::lock_guard<std::mutex> guard(context->mailbox_mutex);
    const auto found = context->tasks.find(context->pending.future);
    if (found == context->tasks.end() || !found->second->completed)
        return ORES_SOURCE_OP_DENIED;
    const auto &task = *found->second;
    int32_t status = ORES_SOURCE_OP_OK;
    if (task.result) {
        if (!materialize(*task.result, *out))
            return ORES_SOURCE_OP_DENIED;
    } else if (task.error && publish_failure(*task.error, *error))
        status = ORES_SOURCE_OP_ERROR;
    else
        return ORES_SOURCE_OP_DENIED;
    context->tasks.erase(found);
    context->pending = {};
    return status;
}
