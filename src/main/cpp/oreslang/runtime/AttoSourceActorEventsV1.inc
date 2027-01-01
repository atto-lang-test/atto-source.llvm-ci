// What general actors did, for atto-debugger (docs/ACTOR_EVENTS_V1.md).
// Included by NativeSourceRootV1.cpp. Only a runtime that is built with
// ATTO_SOURCE_ACTOR_EVENTS has any of this.
//
// Every actor has one buffer of fixed size, which only its own lane writes.
// Code that runs on no general actor, such as main, shares the root's buffer
// and holds mailbox_mutex. Recording does not allocate, lock, wait or fail; a
// full buffer forgets its oldest event, and the file says how many it forgot.
//
// A guest that was compiled for debugging says which statement is about to
// spawn or send: atto_source_mail_site_v1(SITES, ROW), right before the call.
enum class MailEventKind : uint8_t { spawn, send, receive, panic_notice, restart, stop, cancel, mailbox_pressure };
#if defined(ATTO_SOURCE_ACTOR_EVENTS) && ATTO_SOURCE_ACTOR_EVENTS
#define ATTO_MAIL_SITE_USE() const MailSiteUse mail_site_use
constexpr size_t mail_event_buffer = 256;
// The digest that names the compiler's list of statements.
using MailSitesId = std::array<uint8_t, 32>;
struct MailSite {
    const uint8_t *sites = nullptr;
    uint64_t row = 0;
};
thread_local MailSite mail_site;
// The statement belongs to one call, whatever comes of it.
struct MailSiteUse {
    ~MailSiteUse() { mail_site = {}; }
};
struct MailEvent {
    uint64_t sequence = 0, incarnation = 0, image = 0, value = 0;
    int64_t peer = 0;
    uint64_t site = 0; // one more than the row, 0 for none
    MailEventKind kind = MailEventKind::spawn;
};
class MailEvents {
    std::array<MailEvent, mail_event_buffer> ring_{};
    uint64_t recorded_ = 0;

  public:
    uint64_t incarnation = 1;
    void add(std::atomic<uint64_t> &sequence, uint64_t image, MailEventKind kind, int64_t peer, uint64_t value, uint64_t site) noexcept {
        ring_[recorded_++ % ring_.size()] = {sequence.fetch_add(1, std::memory_order_relaxed), incarnation, image, value, peer, site, kind};
    }
    uint64_t dropped() const { return recorded_ > ring_.size() ? recorded_ - ring_.size() : 0; }
    size_t kept() const { return static_cast<size_t>(recorded_ - dropped()); }
    const MailEvent &at(size_t index) const { return ring_[(dropped() + index) % ring_.size()]; }
};
// All buffers as text. Call it when no lane runs any more.
class MailEventFile {
    std::string images_, actors_;
    std::vector<std::pair<MailEvent, int64_t>> events_;

  public:
    void sites(uint64_t image, const MailSitesId &id) {
        static constexpr char digits[] = "0123456789abcdef";
        images_ += "image\t" + std::to_string(image) + '\t';
        for (const auto byte : id)
            (images_ += digits[byte >> 4]) += digits[byte & 15];
        images_ += '\n';
    }
    void add(int64_t id, std::string_view name, const MailEvents &events) {
        std::string shown(name);
        for (char &c : shown)
            if (static_cast<unsigned char>(c) < ' ' || c == 127)
                c = '?';
        actors_ += "actor\t" + std::to_string(id) + '\t' + shown + '\t' + std::to_string(events.kept()) + '\t' +
            std::to_string(events.dropped()) + '\n';
        for (size_t i = 0; i < events.kept(); ++i)
            events_.emplace_back(events.at(i), id);
    }
    bool write(int fd) {
        static constexpr const char *names[] = {"spawn", "send", "receive", "panic_notice", "restart", "stop", "cancel", "mailbox_pressure"};
        std::sort(events_.begin(), events_.end(), [](const auto &a, const auto &b) { return a.first.sequence < b.first.sequence; });
        std::string text = "atto-actor-events-v2\n" + images_ + actors_;
        for (const auto &[event, actor] : events_) {
            text += "event";
            for (const auto value : {event.sequence, static_cast<uint64_t>(actor), event.incarnation, event.image})
                text += '\t' + std::to_string(value);
            text += std::string("\t") + names[static_cast<size_t>(event.kind)];
            const bool mail = event.kind == MailEventKind::send || event.kind == MailEventKind::receive;
            text += '\t' + (event.peer ? std::to_string(event.peer) : "-") + '\t' + (mail ? std::to_string(event.value) : "-");
            text += '\t' + (event.site ? std::to_string(event.site - 1) : "-") + '\n';
        }
        // A file without this line is not complete.
        text += "end\t" + std::to_string(events_.size()) + '\n';
        for (size_t done = 0; done < text.size();) {
            const auto count = ::write(fd, text.data() + done, text.size() - done);
            if (count < 0 && errno == EINTR)
                continue;
            if (count <= 0)
                return false;
            done += static_cast<size_t>(count);
        }
        return true;
    }
};
#else
#define ATTO_MAIL_SITE_USE() ((void)0)
#endif
