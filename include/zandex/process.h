/*
 * Processes and jobs (plans/native-abi.md step 4). C and C++.
 *
 * zdex_process_spawn starts a program with exactly the handles you give it,
 * each with a role; nothing else is inherited (no descriptors, no windows).
 * The handles move to the child. A file, pipe or socket given as
 * ZDEX_ROLE_STDIN/STDOUT/STDERR is also the child's descriptor 0/1/2. The
 * child takes the others with zdex_startup_take(role).
 *
 * The returned Process handle shows ZDEX_SIGNAL_TERMINATED once it has ended
 * (zdex_object_wait_one) and zdex_process_get_info says how; there is no wait()
 * and no SIGCHLD. zdex_task_kill ends a process, or a whole job: every process
 * in it and in the jobs under it. A process spawned without a job runs in its
 * spawner's.
 *
 * Crashes: zdex_task_exception_channel(process or job) gives a channel that
 * gets a zdex_exception_report when a process there (the nearest one
 * listening) faults with nothing to handle it; the process then ends.
 */
#ifndef ZANDEX_PROCESS_H
#define ZANDEX_PROCESS_H

#include <zandex/abi.h>
#include <zandex/wait.h>

#ifdef __cplusplus
extern "C" {
#endif

#define ZDEX_ROLE_STDIN    1u
#define ZDEX_ROLE_STDOUT   2u
#define ZDEX_ROLE_STDERR   3u
#define ZDEX_ROLE_JOB      4u
#define ZDEX_ROLE_SERVICES 5u
#define ZDEX_ROLE_NAMESPACE 6u  /* a directory bound in its namespace at names[i]; any number */
#define ZDEX_ROLE_USER(n)  (0x100u + (n))

typedef struct zdex_startup_handle {
    zdex_handle_t handle;
    uint32_t role;
    uint32_t reserved;
} zdex_startup_handle;

typedef struct zdex_spawn_args {
    const char* path;                     /* absolute, or from the current directory */
    const char* const* argv;              /* ends in NULL */
    const char* const* envp;              /* ends in NULL, or NULL for none */
    const zdex_startup_handle* handles;   /* they move to the child */
    uint32_t handle_count;                /* up to 16 */
    uint32_t flags;                       /* 0 */
    zdex_handle_t job;                    /* or ZDEX_HANDLE_INVALID: the spawner's job */
    const char* const* names;             /* [handle_count]: the namespace path of each
                                             ZDEX_ROLE_NAMESPACE handle, or NULL. With any, the
                                             child's namespace is exactly those; else the default */
    const char* cwd;                      /* a posix child's working directory, or NULL: yours */
} zdex_spawn_args;

typedef struct zdex_process_info {
    uint32_t pid;
    uint32_t ended;        /* 1 once it has ended */
    int32_t exit_code;
    int32_t signal;        /* what it died of (9 when killed), 0 if it exited */
} zdex_process_info;

typedef struct zdex_exception_report {
    uint32_t vector;       /* 14 page fault, 13 general protection, 6 invalid opcode ... */
    uint32_t pid;
    uint64_t rip;
    uint64_t address;      /* a page fault's address */
    uint64_t error_code;
} zdex_exception_report;

enum {
    ZDEX__SYS_PROCESS_SPAWN = 1039,
    ZDEX__SYS_STARTUP_TAKE = 1040,
    ZDEX__SYS_TASK_KILL = 1041,
    ZDEX__SYS_PROCESS_INFO = 1042,
    ZDEX__SYS_PROCESS_SELF = 1043,
    ZDEX__SYS_JOB_CREATE = 1044,
    ZDEX__SYS_TASK_EXCEPTION_CHANNEL = 1045,
    ZDEX__SYS_PROCESS_OPEN = 1056,
};

static inline int64_t zdex_process_spawn(const zdex_spawn_args* args) {
    return zdex__syscall(ZDEX__SYS_PROCESS_SPAWN, (uint64_t)(uintptr_t)args, 0, 0, 0, 0);
}

/* The handle the spawner gave for `role`, once; -ENOENT if none. */
static inline int64_t zdex_startup_take(uint32_t role) {
    return zdex__syscall(ZDEX__SYS_STARTUP_TAKE, role, 0, 0, 0, 0);
}

static inline int64_t zdex_task_kill(zdex_handle_t process_or_job) {
    return zdex__syscall(ZDEX__SYS_TASK_KILL, process_or_job, 0, 0, 0, 0);
}

static inline int64_t zdex_process_get_info(zdex_handle_t process, zdex_process_info* info) {
    return zdex__syscall(ZDEX__SYS_PROCESS_INFO, process, (uint64_t)(uintptr_t)info, 0, 0, 0);
}

static inline int64_t zdex_process_self(void) {
    return zdex__syscall(ZDEX__SYS_PROCESS_SELF, 0, 0, 0, 0, 0);
}

/* A handle to a running process by pid (what kill(pid, ...) was for): it can
   end it (zdex_task_kill) when you are its user or an administrator. */
static inline int64_t zdex_process_open(uint32_t pid) {
    return zdex__syscall(ZDEX__SYS_PROCESS_OPEN, pid, 0, 0, 0, 0);
}

/* Ends process `pid` (as kill(pid, SIGKILL) did): 0 or -errno. */
static inline int64_t zdex_process_end(uint32_t pid) {
    int64_t h = zdex_process_open(pid);
    if (h < 0) return h;
    int64_t r = zdex_task_kill((zdex_handle_t)h);
    zdex_handle_close((zdex_handle_t)h);
    return r;
}

/* Whether process `pid` still runs (as kill(pid, 0) did). */
static inline int zdex_process_alive(uint32_t pid) {
    int64_t h = zdex_process_open(pid);
    if (h < 0) return 0;
    zdex_handle_close((zdex_handle_t)h);
    return 1;
}

/* Waits until `process` has ended; its status as wait() gave it (exit code
   << 8, or the signal it died of in the low 7 bits), or -errno. */
static inline int64_t zdex_process_wait_status(zdex_handle_t process) {
    int64_t r = zdex_object_wait_one(process, ZDEX_SIGNAL_TERMINATED, ZDEX_TIME_INFINITE, 0);
    if (r < 0) return r;
    zdex_process_info info;
    r = zdex_process_get_info(process, &info);
    if (r < 0) return r;
    return info.signal ? (info.signal & 0x7F) : ((int64_t)(info.exit_code & 0xFF) << 8);
}

/* Spawns `path` with these as its stdin, stdout and stderr (any may be
   ZDEX_HANDLE_INVALID, and one handle may stand for several); they move to
   the child. A Process handle, or -errno. */
static inline int64_t zdex_spawn_stdio(const char* path, const char* const* argv, const char* const* envp,
                                       zdex_handle_t in, zdex_handle_t out, zdex_handle_t err,
                                       const char* cwd) {
    zdex_startup_handle handles[3];
    uint32_t n = 0;
    if (in != ZDEX_HANDLE_INVALID) { handles[n].handle = in; handles[n].role = ZDEX_ROLE_STDIN; handles[n].reserved = 0; ++n; }
    if (out != ZDEX_HANDLE_INVALID) { handles[n].handle = out; handles[n].role = ZDEX_ROLE_STDOUT; handles[n].reserved = 0; ++n; }
    if (err != ZDEX_HANDLE_INVALID) { handles[n].handle = err; handles[n].role = ZDEX_ROLE_STDERR; handles[n].reserved = 0; ++n; }
    zdex_spawn_args args;
    args.path = path;
    args.argv = argv;
    args.envp = envp;
    args.handles = handles;
    args.handle_count = n;
    args.flags = 0;
    args.job = ZDEX_HANDLE_INVALID;
    args.names = 0;
    args.cwd = cwd;
    return zdex_process_spawn(&args);
}

/* A job inside `parent` (or a top one for ZDEX_HANDLE_INVALID). */
static inline int64_t zdex_job_create(zdex_handle_t parent) {
    return zdex__syscall(ZDEX__SYS_JOB_CREATE, parent, 0, 0, 0, 0);
}

static inline int64_t zdex_task_exception_channel(zdex_handle_t process_or_job) {
    return zdex__syscall(ZDEX__SYS_TASK_EXCEPTION_CHANNEL, process_or_job, 0, 0, 0, 0);
}

#ifdef __cplusplus
}
#endif

#endif
