/*
 * Linux code ranges (plans/widevine.md). C and C++, raw syscalls.
 *
 * A posix process may name up to 8 ranges of its own code whose syscalls are
 * Linux's: a syscall instruction inside one takes Linux's numbers, argument
 * registers (rdi, rsi, rdx, r10, r8, r9) and structures, as an unmodified
 * Linux program's do (the kernel's Linux personality), while the rest of the
 * process keeps Zandex's. That lets a glibc library (the Widevine CDM) run in
 * an mlibc program: register its executable segments after loading it.
 *
 * The range's calls have a descriptor table of their own (0-2 at first; what
 * they open stays theirs) and see the system's paths as they are. Exec
 * clears every range. Native and Linux processes get -EINVAL.
 */
#ifndef ZANDEX_LINUX_RANGE_H
#define ZANDEX_LINUX_RANGE_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum {
    ZDEX__SYS_LINUX_RANGE = 1061,
    ZDEX_LINUX_RANGE_ADD = 1,      /* -EEXIST if it overlaps one, -ENOSPC when all 8 are used */
    ZDEX_LINUX_RANGE_REMOVE = 2,   /* the one starting at start; -ENOENT if none */
    ZDEX_LINUX_RANGE_CLEAR = 3,
    ZDEX_LINUX_RANGE_COUNT = 4,
};

static inline int64_t zdex__linux_range(uint64_t op, uint64_t start, uint64_t length) {
    uint64_t r;
    register uint64_t rbx __asm__("rbx") = op;
    register uint64_t r10 __asm__("r10") = start;
    register uint64_t rdx __asm__("rdx") = length;
    __asm__ volatile("syscall"
                     : "=a"(r)
                     : "a"((uint64_t)ZDEX__SYS_LINUX_RANGE), "r"(rbx), "r"(r10), "r"(rdx)
                     : "rcx", "r11", "memory");
    return (int64_t)r;
}

static inline int64_t zdex_linux_range_add(const void* start, uint64_t length) {
    return zdex__linux_range(ZDEX_LINUX_RANGE_ADD, (uint64_t)(uintptr_t)start, length);
}

static inline int64_t zdex_linux_range_remove(const void* start) {
    return zdex__linux_range(ZDEX_LINUX_RANGE_REMOVE, (uint64_t)(uintptr_t)start, 0);
}

static inline int64_t zdex_linux_range_clear(void) {
    return zdex__linux_range(ZDEX_LINUX_RANGE_CLEAR, 0, 0);
}

static inline int64_t zdex_linux_range_count(void) {
    return zdex__linux_range(ZDEX_LINUX_RANGE_COUNT, 0, 0);
}

#ifdef __cplusplus
}
#endif

#endif
