/*
 * Zandex's own ABI (plans/native-abi.md): typed handles with rights, spawn
 * rather than fork, no Unix signals. C and C++, raw syscalls.
 *
 * A program is native when it carries the ABI note (ZDEX_NATIVE_NOTE; every
 * C++ program built on libinstant has it, from its start-up code; C programs
 * built against libinstant, by TinyCC or the OS's gcc, do not). Others run in
 * the posix personality. Native calls are numbered from ZDEX_SYS_BASE.
 *
 * A native program may not make the posix-only calls (fork, exec, kill,
 * signals, dup/dup2, fcntl, ioctl, chdir/getcwd, epoll, eventfd): they fail
 * with -ENOSYS and the kernel logs "[abi] ... refused". Use spawn
 * (<zandex/process.h>), process handles, <zandex/pty.h> and directory
 * handles instead; ZDEX_POSIX_NOTE keeps a program posix.
 *
 * A handle's value holds its type in bits 48-63 (zdex_handle_type), so a
 * wrong handle is refused by type. Every call returns -errno on failure.
 */
#ifndef ZANDEX_ABI_H
#define ZANDEX_ABI_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef uint64_t zdex_handle_t;
#define ZDEX_HANDLE_INVALID ((zdex_handle_t)0)

/* Handle types (the kernel's HandleType). */
enum {
    ZDEX_TYPE_NONE = 0,
    ZDEX_TYPE_FILE = 1,
    ZDEX_TYPE_PROCESS = 2,
    ZDEX_TYPE_THREAD = 3,
    ZDEX_TYPE_WINDOW = 4,
    ZDEX_TYPE_SURFACE = 5,
    ZDEX_TYPE_EVENT_QUEUE = 6,
    ZDEX_TYPE_SERVICE = 7,
    ZDEX_TYPE_TIMER = 8,
    ZDEX_TYPE_SHARED_MEMORY = 9,
    ZDEX_TYPE_GPU_CONTEXT = 10,
    ZDEX_TYPE_FONT = 11,
    ZDEX_TYPE_PIPE = 12,
    ZDEX_TYPE_SOCKET = 13,
    ZDEX_TYPE_AUDIO = 14,
    ZDEX_TYPE_VMO = 15,
    ZDEX_TYPE_PORT = 16,
    ZDEX_TYPE_EVENT = 17,
    ZDEX_TYPE_CHANNEL = 18,
    ZDEX_TYPE_JOB = 19,
    ZDEX_TYPE_DIRECTORY = 20,
};

/* Rights (the kernel's HandleRights). They only ever shrink. */
#define ZDEX_RIGHT_READ      (1u << 0)
#define ZDEX_RIGHT_WRITE     (1u << 1)
#define ZDEX_RIGHT_MAP       (1u << 2)
#define ZDEX_RIGHT_SIGNAL    (1u << 3)
#define ZDEX_RIGHT_WAIT      (1u << 4)
#define ZDEX_RIGHT_CONTROL   (1u << 5)
#define ZDEX_RIGHT_DUPLICATE (1u << 6)
#define ZDEX_RIGHT_TRANSFER  (1u << 7)
#define ZDEX_RIGHT_EXECUTE   (1u << 8)
#define ZDEX_RIGHT_RESIZE    (1u << 9)
#define ZDEX_RIGHT_SAME      0xFFFFFFFFu

#define ZDEX_KIND_POSIX  0u
#define ZDEX_KIND_NATIVE 1u

#define ZDEX_SYS_BASE     1024u
#define ZDEX_SYS_ABI_INFO 1024u

typedef struct zdex_abi_info {
    uint32_t version;   /* the native ABI's version */
    uint32_t kind;      /* ZDEX_KIND_POSIX or ZDEX_KIND_NATIVE: the caller's personality */
} zdex_abi_info;

typedef struct zdex_handle_info {
    uint32_t type;      /* ZDEX_TYPE_* */
    uint32_t rights;
    uint64_t id;        /* the object's id: equal for handles to one object; 0 if it has none yet */
} zdex_handle_info;

/* The note that makes a program native: put it in one translation unit of
   the program (libinstant's start-up code does). */
#define ZDEX_NATIVE_NOTE                                                     \
    __asm__(".pushsection .note.zandex.abi,\"a\",@note\n"                    \
            ".balign 4\n"                                                    \
            ".long 7\n"         /* name size: "Zandex" and its NUL */       \
            ".long 4\n"         /* desc size */                             \
            ".long 1\n"         /* type: the ABI */                         \
            ".asciz \"Zandex\"\n"                                            \
            ".balign 4\n"                                                    \
            ".long 1\n"         /* native */                                \
            ".popsection\n")

/* The note that keeps a program built on libinstant posix (fork, signals,
   ioctl ...): it wins over the start-up code's native note. */
#define ZDEX_POSIX_NOTE                                                      \
    __asm__(".pushsection .note.zandex.abi,\"a\",@note\n"                   \
            ".balign 4\n"                                                   \
            ".long 7\n"                                                     \
            ".long 4\n"                                                     \
            ".long 1\n"                                                     \
            ".asciz \"Zandex\"\n"                                           \
            ".balign 4\n"                                                   \
            ".long 0\n"         /* posix */                                \
            ".popsection\n")

#ifdef ZANDEX_HOST
/* Another system (host/README.md): the host runtime answers the calls. */
uint64_t _syscall_impl(uint64_t number, uint64_t arg1, uint64_t arg2, uint64_t arg3, uint64_t arg4, uint64_t arg5);
#endif

static inline int64_t zdex__syscall(uint64_t number, uint64_t a1, uint64_t a2, uint64_t a3, uint64_t a4, uint64_t a5) {
#ifdef ZANDEX_HOST
    return (int64_t)_syscall_impl(number, a1, a2, a3, a4, a5);
#else
    uint64_t r;
    register uint64_t rbx __asm__("rbx") = a1;
    register uint64_t r10 __asm__("r10") = a2;
    register uint64_t rdx __asm__("rdx") = a3;
    register uint64_t r8 __asm__("r8") = a4;
    register uint64_t r9 __asm__("r9") = a5;
    __asm__ volatile("syscall"
                     : "=a"(r)
                     : "a"(number), "r"(rbx), "r"(r10), "r"(rdx), "r"(r8), "r"(r9)
                     : "rcx", "r11", "memory");
    return (int64_t)r;
#endif
}

static inline uint32_t zdex_handle_type(zdex_handle_t handle) {
    return (uint32_t)(handle >> 48);
}

static inline int64_t zdex_abi_get_info(zdex_abi_info* info) {
    return zdex__syscall(ZDEX_SYS_ABI_INFO, (uint64_t)(uintptr_t)info, 0, 0, 0, 0);
}

/* A second handle to the same object with `rights` (a subset, or
   ZDEX_RIGHT_SAME); needs Duplicate. */
static inline int64_t zdex_handle_duplicate(zdex_handle_t handle, uint32_t rights) {
    return zdex__syscall(194, 0, handle, rights, 0, 0);
}

/* The same, with this handle closed; needs no right. */
static inline int64_t zdex_handle_replace(zdex_handle_t handle, uint32_t rights) {
    return zdex__syscall(194, 1, handle, rights, 0, 0);
}

static inline int64_t zdex_handle_get_info(zdex_handle_t handle, zdex_handle_info* info) {
    return zdex__syscall(194, 3, handle, (uint64_t)(uintptr_t)info, 0, 0);
}

static inline int64_t zdex_handle_close(zdex_handle_t handle) {
    return zdex__syscall(6, handle, 0, 0, 0, 0);
}

#ifdef __cplusplus
}
#endif

#endif
