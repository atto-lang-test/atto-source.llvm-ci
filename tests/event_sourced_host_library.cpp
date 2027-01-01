// EventSourcedHostV1.cpp with faults that a test can order, for event_sourced_c_host.cpp
// and for the hosts of other compilers.
#include <sqlite3.h>

#include <string>

static int failures = 0;
static bool hidden = false;
static std::string hold;
static int failing_exec(sqlite3* db, const char* sql, int (*row)(void*, int, char**, char**), void* data, char** error) {
    if (std::string(sql) != "COMMIT" || failures == 0) return sqlite3_exec(db, sql, row, data, error);
    --failures;
    if (hidden) (void)sqlite3_exec(db, sql, row, data, error);
    return SQLITE_IOERR;
}
#define sqlite3_exec failing_exec
#include "EventSourcedActorV1.hpp"
#undef sqlite3_exec

#include <unistd.h>

static void probe(const char* when, const std::string&) {
    if (hold != when) return;
    if (write(1, "holding\n", 8) != 8) _exit(1);
    for (;;) pause();
}
#define ATTO_EVENT_SOURCED_PROBE probe
#include "EventSourcedHostV1.cpp"

/// The next commits report a failure. They store nothing, or all if they are hidden.
extern "C" ATTO_EVENT_SOURCED_API void atto_event_sourced_test_fail(std::int32_t count, std::int32_t hide) { failures = count; hidden = hide != 0; }
/// Stops for good at "before-append" or "after-commit" of the next command. Empty for never.
extern "C" ATTO_EVENT_SOURCED_API void atto_event_sourced_test_hold(const char* when) { hold = when; }
