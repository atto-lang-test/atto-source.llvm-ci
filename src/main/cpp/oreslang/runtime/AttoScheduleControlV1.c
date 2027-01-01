/* See AttoScheduleControlV1.h. Compiled only into programs under test. */
#include "AttoScheduleControlV1.h"
#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <poll.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

enum { MAX_PICKS = 4096, MAX_TRACE = 256 * 1024 * 1024 };
typedef struct { uint64_t step; int64_t lane; } Pick;
static struct {
    int active, trace, random;
    Pick *picks;
    size_t pick_count, next_pick, bytes;
    uint64_t seed, step, turns, clock;
    void (*idle)(void *);
    void *idle_context;
} control;
static pthread_mutex_t writing = PTHREAD_MUTEX_INITIALIZER;

static int read_plan(const char *path) {
    FILE *file = fopen(path, "r");
    if (!file) return 0;
    control.picks = calloc(MAX_PICKS, sizeof(*control.picks));
    control.turns = 20000;
    char line[128];
    int ok = control.picks != NULL;
    while (ok && fgets(line, sizeof line, file)) {
        Pick pick;
        uint64_t value;
        char rest;
        if (sscanf(line, "pick %" SCNu64 " %" SCNd64 " %c", &pick.step, &pick.lane, &rest) == 2) {
            ok = control.pick_count < MAX_PICKS
                && (!control.pick_count || control.picks[control.pick_count - 1].step < pick.step);
            if (ok) control.picks[control.pick_count++] = pick;
        } else if (sscanf(line, "random %" SCNu64 " %c", &value, &rest) == 1) {
            control.random = 1;
            control.seed = value;
        } else if (sscanf(line, "turns %" SCNu64 " %c", &value, &rest) == 1 && value) {
            control.turns = value;
        } else ok = 0;
    }
    if (ferror(file)) ok = 0;
    fclose(file);
    return ok;
}
int atto_schedule_open(const char *plan, const char *trace) {
    if (control.active) return 0;
    if (!plan && !trace) return 1;
    if (!plan || !trace || !read_plan(plan)) return 0;
    control.trace = open(trace, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
    if (control.trace < 0) return 0;
    /* A fixed start keeps deadlines, and so the trace, the same in every run. */
    control.clock = UINT64_C(1000000000000);
    control.active = 1;
    atto_schedule_record("atto-schedule 1");
    return 1;
}
/* Fills a pipe with a file, so that all input is there when the run starts. */
static int filled_pipe(const char *path) {
    static char data[65536];
    int ends[2];
    const int file = open(path, O_RDONLY | O_CLOEXEC);
    if (file < 0 || pipe(ends) != 0) return -1;
    size_t size = 0;
    ssize_t count;
    while (size < sizeof data && (count = read(file, data + size, sizeof data - size)) > 0) size += (size_t)count;
    close(file);
    if (fcntl(ends[1], F_SETFL, O_NONBLOCK) != 0 || (size && write(ends[1], data, size) != (ssize_t)size)) return -1;
    close(ends[1]);
    return ends[0];
}
/* Copies what a run prints until it ends. The rest of a very long output is
 * dropped, but still read, so that the run is not held up. */
static void collect(const int from[2], char *const paths[2]) {
    enum { MOST = 1 << 20 };
    static char data[65536];
    struct pollfd ends[2] = { { from[0], POLLIN, 0 }, { from[1], POLLIN, 0 } };
    int files[2];
    size_t kept[2] = { 0, 0 };
    for (int i = 0; i < 2; ++i) files[i] = open(paths[i], O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
    while (ends[0].fd >= 0 || ends[1].fd >= 0) {
        if (poll(ends, 2, -1) < 0 && errno != EINTR) abort();
        for (int i = 0; i < 2; ++i) {
            if (ends[i].fd < 0 || !ends[i].revents) continue;
            const ssize_t count = read(ends[i].fd, data, sizeof data);
            if (count > 0) {
                if (kept[i] < MOST && write(files[i], data, (size_t)count) != count) abort();
                kept[i] += (size_t)count;
            } else if (count == 0 || errno != EINTR) {
                close(ends[i].fd);
                ends[i].fd = -1;
            }
        }
    }
    for (int i = 0; i < 2; ++i) close(files[i]);
}
AttoScheduleFiles atto_schedule_serve(void) {
    static char line[8192];
    /* Without a buffer a run cannot inherit a part of the next request. */
    setvbuf(stdin, NULL, _IONBF, 0);
    while (fgets(line, sizeof line, stdin)) {
        char *paths[5], *rest = line;
        line[strcspn(line, "\n")] = 0;
        for (int i = 0; i < 5; ++i) if (!(paths[i] = strsep(&rest, "\t"))) exit(2);
        int out[2], err[2];
        const int in = filled_pipe(paths[2]);
        if (in < 0 || pipe(out) != 0 || pipe(err) != 0) exit(2);
        const pid_t pid = fork();
        if (pid < 0) exit(2);
        if (!pid) {
            if (dup2(in, 0) < 0 || dup2(out[1], 1) < 0 || dup2(err[1], 2) < 0) _exit(2);
            for (int i = 0; i < 2; ++i) { close(out[i]); close(err[i]); }
            close(in);
            return (AttoScheduleFiles){ paths[0], paths[1] };
        }
        close(in);
        close(out[1]);
        close(err[1]);
        printf("%ld\n", (long)pid);
        fflush(stdout);
        collect((int[]){ out[0], err[0] }, paths + 3);
        int status;
        while (waitpid(pid, &status, 0) < 0) if (errno != EINTR) exit(2);
        if (WIFSIGNALED(status)) printf("signal %d\n", WTERMSIG(status));
        else printf("exit %d\n", WEXITSTATUS(status));
        fflush(stdout);
    }
    exit(0);
}
int atto_schedule_active(void) { return control.active; }
uint64_t atto_schedule_clock_ns(void) { return __atomic_load_n(&control.clock, __ATOMIC_RELAXED); }
void atto_schedule_clock_advance(uint64_t ns) {
    __atomic_fetch_add(&control.clock, ns, __ATOMIC_RELAXED);
}
void atto_schedule_record(const char *format, ...) {
    char fixed[512], *line = fixed;
    va_list values, again;
    va_start(values, format);
    va_copy(again, values);
    const int length = vsnprintf(fixed, sizeof fixed, format, values);
    va_end(values);
    if (length < 0) abort();
    if ((size_t)length >= sizeof fixed) {
        line = malloc((size_t)length + 1);
        if (!line || vsnprintf(line, (size_t)length + 1, format, again) != length) abort();
    }
    va_end(again);
    line[length] = '\n'; /* over the terminator */
    if (pthread_mutex_lock(&writing) != 0) abort();
    /* Written through, so that a run that aborts keeps its last record. */
    size_t done = 0;
    const size_t size = (size_t)length + 1;
    if (size > MAX_TRACE - control.bytes) abort();
    control.bytes += size;
    while (done < size) {
        const ssize_t count = write(control.trace, line + done, size - done);
        if (count < 0 && errno == EINTR) continue;
        if (count <= 0) abort();
        done += (size_t)count;
    }
    if (pthread_mutex_unlock(&writing) != 0) abort();
    if (line != fixed) free(line);
}
uint64_t atto_schedule_digest(const void *data, size_t bytes) {
    const unsigned char *at = data;
    uint64_t value = UINT64_C(14695981039346656037);
    for (size_t i = 0; i < bytes; ++i) value = (value ^ at[i]) * UINT64_C(1099511628211);
    return value;
}
static uint64_t next_random(void) { /* splitmix64 */
    uint64_t z = control.seed += UINT64_C(0x9e3779b97f4a7c15);
    z = (z ^ (z >> 30)) * UINT64_C(0xbf58476d1ce4e5b9);
    z = (z ^ (z >> 27)) * UINT64_C(0x94d049bb133111eb);
    return z ^ (z >> 31);
}
size_t atto_schedule_pick(const int64_t *lanes, size_t count, size_t preferred) {
    if (control.step >= control.turns) {
        atto_schedule_record("F turns");
        _exit(ATTO_SCHEDULE_EXIT_TURNS);
    }
    size_t chosen = preferred;
    if (control.next_pick < control.pick_count && control.picks[control.next_pick].step == control.step) {
        const int64_t wanted = control.picks[control.next_pick++].lane;
        size_t at = 0;
        while (at < count && lanes[at] != wanted) ++at;
        if (at < count) chosen = at;
        else atto_schedule_record("V %" PRIu64 " %" PRId64, control.step, wanted);
    } else if (control.random && count > 1)
        chosen = (size_t)(next_random() % count);
    ++control.step;
    return chosen;
}
void atto_schedule_on_idle(void (*idle)(void *), void *context) {
    control.idle_context = context;
    control.idle = idle;
}
void atto_schedule_idle(void) {
    if (control.idle) control.idle(control.idle_context);
}
