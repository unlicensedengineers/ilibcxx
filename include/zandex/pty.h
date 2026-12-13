/*
 * Pseudo-terminals for native programs (plans/native-abi.md step 6). C and C++.
 *
 * zdex_pty_create gives a master (the terminal's side) and a slave (the
 * program's: hand it to the child as ZDEX_ROLE_STDIN, STDOUT and STDERR with
 * zdex_process_spawn). Read and write both as files. The master sets the
 * size (the program gets SIGWINCH), the foreground process (a shell with job
 * control waits until it is), and hangs up (SIGHUP, as closing a terminal).
 */
#ifndef ZANDEX_PTY_H
#define ZANDEX_PTY_H

#include <zandex/abi.h>

#ifdef __cplusplus
extern "C" {
#endif

enum {
    ZDEX__SYS_PTY_CREATE = 1057,
    ZDEX__SYS_PTY_CONTROL = 1058,
};

static inline int64_t zdex_pty_create(zdex_handle_t* master, zdex_handle_t* slave) {
    uint64_t both[2] = {0, 0};
    int64_t r = zdex__syscall(ZDEX__SYS_PTY_CREATE, (uint64_t)(uintptr_t)both, 0, 0, 0, 0);
    if (r == 0) {
        *master = both[0];
        *slave = both[1];
    }
    return r;
}

static inline int64_t zdex_pty_set_size(zdex_handle_t master, uint32_t rows, uint32_t cols) {
    return zdex__syscall(ZDEX__SYS_PTY_CONTROL, master, 1, rows, cols, 0);
}

static inline int64_t zdex_pty_set_foreground(zdex_handle_t master, zdex_handle_t process) {
    return zdex__syscall(ZDEX__SYS_PTY_CONTROL, master, 2, process, 0, 0);
}

static inline int64_t zdex_pty_hang_up(zdex_handle_t master) {
    return zdex__syscall(ZDEX__SYS_PTY_CONTROL, master, 3, 0, 0, 0);
}

/* N of the slave's /dev/pts/N (what posix programs see). */
static inline int64_t zdex_pty_number(zdex_handle_t master) {
    return zdex__syscall(ZDEX__SYS_PTY_CONTROL, master, 4, 0, 0, 0);
}

#ifdef __cplusplus
}
#endif

#endif
