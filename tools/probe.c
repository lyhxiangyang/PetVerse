// macOS local measurement only. No command lines, window contents or unrelated PIDs are exported.
#include <dlfcn.h>
#include <errno.h>
#include <libproc.h>
#include <mach/mach_time.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <time.h>
#include <unistd.h>

// XNU bsd/sys/proc_info_private.h. Detect API changes instead of guessing a group.
enum { PID_COALITION_INFO = 20 };
struct coalitions { uint64_t resource, jetsam, reserved[3]; };
typedef pid_t (*responsible_fn)(pid_t);
static responsible_fn responsible;
static mach_timebase_info_data_t clock_ratio;

static uint64_t coalition(pid_t pid) {
    struct coalitions ids = {0};
    int n = proc_pidinfo(pid, PID_COALITION_INFO, 0, &ids, sizeof(ids));
    return n == sizeof(ids) ? ids.resource : 0;
}

static int usage(pid_t pid, struct rusage_info_v0 *r) {
    return proc_pid_rusage(pid, RUSAGE_INFO_V0, (rusage_info_t *)r);
}

// Validate the Mach tick conversion against POSIX process CPU time on this host.
static int calibrate(void) {
    struct rusage_info_v0 lo, hi;
    if (usage(getpid(), &lo)) return 2;
    uint64_t start = clock_gettime_nsec_np(CLOCK_PROCESS_CPUTIME_ID);
    volatile uint64_t counter = 0;
    do {
        for (int j = 0; j < 4096; ++j) counter += j;
    } while (clock_gettime_nsec_np(CLOCK_PROCESS_CPUTIME_ID) - start < 250000000);
    uint64_t elapsed = clock_gettime_nsec_np(CLOCK_PROCESS_CPUTIME_ID) - start;
    if (usage(getpid(), &hi)) return 2;
    uint64_t ticks = hi.ri_user_time + hi.ri_system_time - lo.ri_user_time - lo.ri_system_time;
    double ns = (double)ticks * clock_ratio.numer / clock_ratio.denom;
    printf("{\"numer\":%u,\"denom\":%u,\"posix_ns\":%llu,\"rusage_ticks\":%llu,"
           "\"ratio\":%.9f,\"coalition_available\":%s,\"responsibility_available\":%s}\n",
           clock_ratio.numer, clock_ratio.denom, elapsed, ticks, ns / elapsed,
           coalition(getpid()) ? "true" : "false", responsible ? "true" : "false");
    return fabs(ns / elapsed - 1) > 0.01;
}

static const char *role(const char *name) {
    if (strstr(name, "MTLCompilerService")) return "MetalCompiler";
    if (strstr(name, "com.apple.audio.SandboxHelper")) return "AudioSandbox";
    if (strstr(name, "WebKit.WebContent")) return "WebContent";
    if (strstr(name, "WebKit.Networking")) return "Networking";
    if (strstr(name, "WebKit.GPU")) return "GPU";
    return strstr(name, "WebKit.") ? "WebKitOther" : "Other";
}

static int sample(pid_t app, pid_t *pids, int n) {
    uint64_t group = coalition(app);
    if (!group || group == coalition(getpid())) {
        fputs("Missing or non-isolated resource coalition. Launch the bundle via open -gn.\n", stderr);
        return 2;
    }
    int found = 0, excluded = 0;
    printf("{\"epoch_ns\":%llu,\"wall_ticks\":%llu,\"group\":%llu,\"processes\":[",
           clock_gettime_nsec_np(CLOCK_REALTIME), mach_absolute_time(), group);
    for (int j = 0; j < n; ++j) {
        pid_t pid = pids[j];
        if (pid <= 0) continue;
        char name[128] = {0};
        proc_name(pid, name, sizeof(name));
        uint64_t member = coalition(pid);
        if (member != group && !strstr(name, "WebKit")) continue;
        pid_t owner = responsible ? responsible(pid) : -1;
        if (member != group && owner != app) { ++excluded; continue; }
        char path[PROC_PIDPATHINFO_MAXSIZE] = {0};
        proc_pidpath(pid, path, sizeof(path));
        char *base = strrchr(path, '/');
        struct proc_bsdshortinfo bsd = {0};
        int len = proc_pidinfo(pid, PROC_PIDT_SHORTBSDINFO, 0, &bsd, sizeof(bsd));
        struct rusage_info_v0 r;
        uint64_t when = mach_absolute_time();
        int err = usage(pid, &r) ? errno : 0;
        const char *kind = pid == app ? "main" : role(base ? base + 1 : name);
        printf("%s{\"pid\":%d,\"ppid\":%d,\"role\":\"%s\",\"responsible\":%d,"
               "\"group\":%llu,\"at_ticks\":%llu", found++ ? "," : "", pid,
               len == sizeof(bsd) ? (int)bsd.pbsi_ppid : -1, kind, owner, member, when);
        if (err) printf(",\"errno\":%d}", err);
        else printf(",\"start_ticks\":%llu,\"user_ticks\":%llu,\"system_ticks\":%llu,"
                    "\"footprint_bytes\":%llu,\"rss_bytes\":%llu}",
                    r.ri_proc_start_abstime, r.ri_user_time, r.ri_system_time,
                    r.ri_phys_footprint, r.ri_resident_size);
    }
    printf("],\"unrelated_webkit\":%d,\"end_ticks\":%llu}\n", excluded, mach_absolute_time());
    return found == 0;
}

int main(int argc, char **argv) {
    mach_timebase_info(&clock_ratio);
    responsible = (responsible_fn)dlsym(RTLD_DEFAULT, "responsibility_get_pid_responsible_for_pid");
    if (argc == 2 && !strcmp(argv[1], "calibrate")) return calibrate();
    if (argc != 3) return 2;
    int capacity = proc_listallpids(NULL, 0) + 256;
    pid_t *pids = calloc(capacity, sizeof(pid_t));
    if (!pids) return 2;
    int n = proc_listallpids(pids, (int)(capacity * sizeof(pid_t)));
    if (n <= 0 || n >= capacity) return 2;
    if (!strcmp(argv[1], "pending")) {
        uint64_t group = strtoull(argv[2], NULL, 10);
        if (!group) return 2;
        int pending = 0;
        for (int j = 0; j < n; ++j)
            if (pids[j] > 0 && coalition(pids[j]) == group) ++pending;
        printf("%d\n", pending);
        return 0;
    }
    if (!strcmp(argv[1], "find")) {
        char path[PROC_PIDPATHINFO_MAXSIZE];
        for (int j = 0; j < n; ++j)
            if (proc_pidpath(pids[j], path, sizeof(path)) > 0 && !strcmp(path, argv[2]))
                printf("%d\n", pids[j]);
        return 0;
    }
    if (!strcmp(argv[1], "read") && atoi(argv[2]) > 1) return sample(atoi(argv[2]), pids, n);
    return 2;
}
