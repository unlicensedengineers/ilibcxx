/* The accounts: who can sign in (the Accounts syscall, 186; the kernel's
 * cpu/user/user.hpp). C and C++, raw syscalls (like <instantos/audio.h>).
 *
 *     ac_account me;
 *     if (ac_me(&me) == 0) printf("%s (%s)\n", me.display_name, me.name);
 *
 * Every program may list them and change its own name, password (with the
 * old one) and auto sign-in; administrators (root, or AC_ADMIN) add, remove
 * and change anyone. ac_verify is root's (the sign-in screen). */
#ifndef INSTANTOS_ACCOUNTS_H
#define INSTANTOS_ACCOUNTS_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum {
    AC_ADMIN = 1u << 0,        /* may change the system for everyone */
    AC_AUTO_LOGIN = 1u << 1,   /* signs in by itself when the PC starts */
    AC_HIDDEN = 1u << 2,       /* not on the sign-in screen (root without a password of its own) */
    AC_NO_PASSWORD = 1u << 3,  /* signs in without a password */
};

enum {
    AC_PERSISTENT = 1u << 0,   /* kept in /config/users.db */
    AC_NEEDS_SETUP = 1u << 1,  /* installed, no account yet: the first start makes one */
    AC_LIVE = 1u << 2,         /* the live image */
};

enum { AC_MAX = 32 };

typedef struct ac_account {
    uint32_t uid;
    uint32_t gid;
    uint32_t flags;
    uint32_t reserved;
    uint64_t created_unix;
    uint64_t password_changed_unix;
    char name[32];
    char display_name[64];
    char home[128];
} ac_account;

typedef struct ac_request {
    uint32_t uid;
    uint32_t flags;
    char name[32];
    char display_name[64];
    char password[128];
    char old_password[128];
} ac_request;

typedef struct ac_status_info {
    uint32_t flags;
    uint32_t count;
    char forced_auto_login[32];   /* the tests' account (QEMU fw_cfg), or "" */
} ac_status_info;

enum {
    AC__SYS_GETUID = 24,
    AC__SYS_ACCOUNTS = 186,
    AC__LIST = 0, AC__ADD = 1, AC__REMOVE = 2, AC__SET_PASSWORD = 3, AC__SET_NAME = 4,
    AC__SET_FLAGS = 5, AC__VERIFY = 6, AC__STATUS = 7,
};

#ifdef ZANDEX_HOST
/* Another system (host/README.md): the host runtime answers the calls. */
uint64_t _syscall_impl(uint64_t number, uint64_t arg1, uint64_t arg2, uint64_t arg3, uint64_t arg4, uint64_t arg5);
#endif

static inline uint64_t ac__syscall(uint64_t nr, uint64_t a, uint64_t b, uint64_t c, uint64_t d) {
#ifdef ZANDEX_HOST
    return _syscall_impl(nr, a, b, c, d, 0);
#else
    uint64_t r;
    register uint64_t rbx __asm__("rbx") = a;
    register uint64_t r10 __asm__("r10") = b;
    register uint64_t rdx __asm__("rdx") = c;
    register uint64_t r8 __asm__("r8") = d;
    __asm__ volatile("syscall" : "=a"(r) : "a"(nr), "r"(rbx), "r"(r10), "r"(rdx), "r"(r8) : "rcx", "r11", "memory");
    return r;
#endif
}

/* 0, or a negative errno. */
static inline int ac__result(uint64_t r) { return r >= (uint64_t)-4095 ? (int)(int64_t)r : 0; }

static inline void ac__copy(char* out, uint64_t size, const char* text) {
    uint64_t n = 0;
    for (; text && text[n] && n + 1 < size; ++n) out[n] = text[n];
    out[n] = 0;
}

static inline void ac__zero(void* p, uint64_t n) {
    volatile uint8_t* d = (volatile uint8_t*)p;
    while (n--) *d++ = 0;
}

/* Every account (up to capacity) into out; how many there are, or < 0. */
static inline int ac_list(ac_account* out, uint32_t capacity) {
    const uint64_t r = ac__syscall(AC__SYS_ACCOUNTS, AC__LIST, (uint64_t)(uintptr_t)out, capacity, 0);
    return r >= (uint64_t)-4095 ? (int)(int64_t)r : (int)r;
}

static inline int ac_find_uid(uint32_t uid, ac_account* out) {
    ac_account all[AC_MAX];
    const int n = ac_list(all, AC_MAX);
    for (int i = 0; i < n && i < AC_MAX; ++i) {
        if (all[i].uid == uid) {
            *out = all[i];
            return 0;
        }
    }
    return -2;
}

static inline int ac_find_name(const char* name, ac_account* out) {
    ac_account all[AC_MAX];
    const int n = ac_list(all, AC_MAX);
    for (int i = 0; i < n && i < AC_MAX; ++i) {
        uint32_t k = 0;
        while (name[k] && name[k] == all[i].name[k]) ++k;
        if (!name[k] && !all[i].name[k]) {
            *out = all[i];
            return 0;
        }
    }
    return -2;
}

static inline uint32_t ac_uid(void) { return (uint32_t)ac__syscall(AC__SYS_GETUID, 0, 0, 0, 0); }

/* The account this program runs as. */
static inline int ac_me(ac_account* out) { return ac_find_uid(ac_uid(), out); }

static inline int ac_status(ac_status_info* out) {
    return ac__result(ac__syscall(AC__SYS_ACCOUNTS, AC__STATUS, (uint64_t)(uintptr_t)out, 0, 0));
}

/* A new account (an administrator's call); its uid, or < 0 (-17: the name
 * is taken, -22: not a-z 0-9 - _ starting with a letter). */
static inline int ac_add(const char* name, const char* display_name, const char* password, uint32_t flags) {
    ac_request r;
    ac__zero(&r, sizeof(r));
    ac__copy(r.name, sizeof(r.name), name);
    ac__copy(r.display_name, sizeof(r.display_name), display_name);
    ac__copy(r.password, sizeof(r.password), password);
    r.flags = flags;
    const uint64_t v = ac__syscall(AC__SYS_ACCOUNTS, AC__ADD, (uint64_t)(uintptr_t)&r, 0, 0);
    ac__zero(&r, sizeof(r));
    return v >= (uint64_t)-4095 ? (int)(int64_t)v : (int)v;
}

static inline int ac_remove(uint32_t uid) {
    return ac__result(ac__syscall(AC__SYS_ACCOUNTS, AC__REMOVE, uid, 0, 0));
}

/* Your own with the old one; anyone's as an administrator. "" is none. */
static inline int ac_set_password(uint32_t uid, const char* old_password, const char* password) {
    ac_request r;
    ac__zero(&r, sizeof(r));
    r.uid = uid;
    ac__copy(r.old_password, sizeof(r.old_password), old_password);
    ac__copy(r.password, sizeof(r.password), password);
    const int v = ac__result(ac__syscall(AC__SYS_ACCOUNTS, AC__SET_PASSWORD, (uint64_t)(uintptr_t)&r, 0, 0));
    ac__zero(&r, sizeof(r));
    return v;
}

static inline int ac_set_display_name(uint32_t uid, const char* display_name) {
    ac_request r;
    ac__zero(&r, sizeof(r));
    r.uid = uid;
    ac__copy(r.display_name, sizeof(r.display_name), display_name);
    return ac__result(ac__syscall(AC__SYS_ACCOUNTS, AC__SET_NAME, (uint64_t)(uintptr_t)&r, 0, 0));
}

/* flags within mask (AC_ADMIN, AC_AUTO_LOGIN, AC_HIDDEN). */
static inline int ac_set_flags(uint32_t uid, uint32_t flags, uint32_t mask) {
    return ac__result(ac__syscall(AC__SYS_ACCOUNTS, AC__SET_FLAGS, uid, flags, mask));
}

/* root's: whether `password` is name's. */
static inline int ac_verify(const char* name, const char* password) {
    ac_request r;
    ac__zero(&r, sizeof(r));
    ac__copy(r.name, sizeof(r.name), name);
    ac__copy(r.password, sizeof(r.password), password);
    const int v = ac__result(ac__syscall(AC__SYS_ACCOUNTS, AC__VERIFY, (uint64_t)(uintptr_t)&r, 0, 0));
    ac__zero(&r, sizeof(r));
    return v;
}

/* The first letter of the display name, in upper case (avatars). */
static inline char ac_initial(const ac_account* a) {
    char c = a->display_name[0] ? a->display_name[0] : a->name[0];
    return c >= 'a' && c <= 'z' ? (char)(c - 'a' + 'A') : c;
}

#ifdef __cplusplus
}
#endif

#endif
