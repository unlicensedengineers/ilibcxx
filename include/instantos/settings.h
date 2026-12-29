/* The settings store (plans/settings-app.md §9.1): settings-manager keeps
 * every setting as a key and a short text value, on the root disk in
 * /config/settings.conf (in memory only on the live image), and shares them
 * with every program in a page of shared memory that is read directly:
 *
 *     char wallpaper[160];
 *     if (is_get("desktop.wallpaper", wallpaper, sizeof(wallpaper)) > 0) ...
 *     is_set_int("sound.volume", 40);
 *
 * Changes go to settings-manager over IPC and show up for everyone at once;
 * is_sequence() changes with every change and is_wait() sleeps until it does.
 *
 * Keys are lower case, dotted, at most 59 characters ("sound.volume",
 * "start.pins"); values at most 183 bytes of UTF-8 without newlines. A list
 * is a key per item ("recent.files.0" newest ...), kept by is_push().
 *
 * C and C++, raw syscalls only (like <instantos/audio.h>), so mlibc programs
 * can include it too. Each translation unit that uses it connects once. */
#ifndef INSTANTOS_SETTINGS_H
#define INSTANTOS_SETTINGS_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define IS_SERVICE "settings-manager"
#define IS_VERSION 1u
#define IS_KEY_MAX 60u
#define IS_VALUE_MAX 184u
#define IS_REGION_BYTES 65536u
#define IS_REGION_MAGIC 0x474E5453u /* "STNG" */

enum {
    IS_OK = 0,
    IS_ERR_NOT_FOUND = -2,
    IS_ERR_NO_SERVICE = -3,   /* settings-manager is not running */
    IS_ERR_NO_SPACE = -28,
    IS_ERR_INVALID = -22,
    IS_ERR_TOO_LONG = -36,
};

enum {
    IS_OP_HELLO = 1,          /* reply.handle: the shared page, granted to the caller */
    IS_OP_SET = 2,            /* key = value */
    IS_OP_DELETE = 3,         /* key */
    IS_OP_DELETE_PREFIX = 4,  /* every key starting with key */
    IS_OP_PUSH = 5,           /* value as key.0, the others moved down (one copy), at most max */
};

typedef struct is_request {
    uint32_t op;
    uint32_t version;
    uint32_t max;
    char key[IS_KEY_MAX];
    char value[IS_VALUE_MAX];
} is_request;

typedef struct is_reply {
    int32_t status;
    uint32_t reserved;
    uint64_t handle;
} is_reply;

/* The shared page: a header, then "key=value\n" lines sorted by key. */
typedef struct is_region {
    uint32_t magic;
    uint32_t version;
    volatile int32_t seq;     /* odd while settings-manager writes; futex word */
    uint32_t persistent;      /* 1: kept on the disk; 0: in memory only (the live image) */
    volatile uint32_t bytes;  /* of text */
    uint32_t count;
    uint32_t reserved[2];
    char text[IS_REGION_BYTES - 32];
} is_region;

/* ---- raw syscalls ---------------------------------------------------- */

enum {
    IS_SYS_SHARED_MAP = 45,
    IS_SYS_QUEUE_REQUEST = 64,
    IS_SYS_SERVICE_CONNECT = 66,
    IS_SYS_YIELD = 14,
    IS_SYS_FUTEX_WAIT = 168,
};

#ifdef ZANDEX_HOST
/* Another system (host/README.md): the host runtime answers the calls. */
uint64_t _syscall_impl(uint64_t number, uint64_t arg1, uint64_t arg2, uint64_t arg3, uint64_t arg4, uint64_t arg5);
#endif

static inline uint64_t is__syscall(uint64_t nr, uint64_t a, uint64_t b, uint64_t c, uint64_t d, uint64_t e) {
#ifdef ZANDEX_HOST
    return _syscall_impl(nr, a, b, c, d, e);
#else
    uint64_t r;
    register uint64_t rbx __asm__("rbx") = a;
    register uint64_t r10 __asm__("r10") = b;
    register uint64_t rdx __asm__("rdx") = c;
    register uint64_t r8 __asm__("r8") = d;
    register uint64_t r9 __asm__("r9") = e;
    __asm__ volatile("syscall"
                     : "=a"(r)
                     : "a"(nr), "r"(rbx), "r"(r10), "r"(rdx), "r"(r8), "r"(r9)
                     : "rcx", "r11", "memory");
    return r;
#endif
}

#define IS__FAILED(v) ((v) >= (uint64_t)-4095)

typedef struct is__message {
    uint64_t id;
    uint32_t sender_pid;
    uint16_t flags;
    uint16_t reserved;
    uint64_t size;
    uint8_t data[256];
} is__message;

static inline uint32_t is__length(const char* s) {
    uint32_t n = 0;
    while (s && s[n]) ++n;
    return n;
}

static inline void is__copy(void* dst, const void* src, uint64_t n) {
    uint8_t* d = (uint8_t*)dst;
    const uint8_t* s = (const uint8_t*)src;
    while (n--) *d++ = *s++;
}

/* The connection (once per translation unit). */
typedef struct is__state {
    uint64_t queue;
    is_region* region;
    int tried;
} is__state;

static is__state is__the;

static inline int is__request(is_request* request, is_reply* reply) {
    is__message message;
    uint8_t* z = (uint8_t*)&message;
    for (uint64_t i = 0; i < sizeof(message); ++i) z[i] = 0;
    message.flags = 1; /* IPC_MESSAGE_REQUEST */
    request->version = IS_VERSION;
    message.size = sizeof(*request);
    is__copy(message.data, request, sizeof(*request));
    uint64_t size = 0;
    reply->status = IS_ERR_NO_SERVICE;
    const uint64_t r = is__syscall(IS_SYS_QUEUE_REQUEST, is__the.queue, (uint64_t)(uintptr_t)&message,
                                   (uint64_t)(uintptr_t)reply, sizeof(*reply), (uint64_t)(uintptr_t)&size);
    if (IS__FAILED(r) || size < sizeof(int32_t)) return IS_ERR_NO_SERVICE;
    return reply->status;
}

/* Connects and maps the shared page; waits up to about 2 s for
 * settings-manager at a program's start. Null when it is not there. */
static inline const is_region* is_region_get(void) {
    if (is__the.region) return is__the.region;
    if (is__the.tried) return 0;
    is__the.tried = 1;
    for (int attempt = 0; attempt < 200; ++attempt) {
        const uint64_t q = is__syscall(IS_SYS_SERVICE_CONNECT, (uint64_t)(uintptr_t)IS_SERVICE, 0, 0, 0, 0);
        if (!IS__FAILED(q)) {
            is__the.queue = q;
            break;
        }
        /* 10 ms (a futex wait on a word that never changes) */
        static volatile int32_t never = 0;
        is__syscall(IS_SYS_FUTEX_WAIT, (uint64_t)(uintptr_t)&never, 0, 10000000ull, 0, 0);
        if (attempt == 199) return 0;
    }
    is_request request;
    uint8_t* z = (uint8_t*)&request;
    for (uint64_t i = 0; i < sizeof(request); ++i) z[i] = 0;
    request.op = IS_OP_HELLO;
    is_reply reply;
    if (is__request(&request, &reply) != IS_OK) return 0;
    const uint64_t address = is__syscall(IS_SYS_SHARED_MAP, reply.handle, 0, 0, 0, 0);
    if (IS__FAILED(address) || address == 0) return 0;
    is_region* region = (is_region*)(uintptr_t)address;
    if (region->magic != IS_REGION_MAGIC) return 0;
    is__the.region = region;
    return region;
}

/* Copies the value of `key` into out (capacity bytes, ended with 0); its
 * length, or IS_ERR_NOT_FOUND / IS_ERR_NO_SERVICE. */
static inline int is_get(const char* key, char* out, uint32_t capacity) {
    const is_region* region = is_region_get();
    if (capacity) out[0] = 0;
    if (!region) return IS_ERR_NO_SERVICE;
    const uint32_t klen = is__length(key);
    for (int attempt = 0; attempt < 1000; ++attempt) {
        const int32_t before = region->seq;
        if (before & 1) {
            is__syscall(IS_SYS_YIELD, 0, 0, 0, 0, 0);
            continue;
        }
        __asm__ volatile("" ::: "memory");
        int found = IS_ERR_NOT_FOUND;
        uint32_t bytes = region->bytes;
        if (bytes > sizeof(region->text)) bytes = sizeof(region->text);
        uint32_t at = 0;
        while (at < bytes) {
            uint32_t end = at;
            while (end < bytes && region->text[end] != '\n') ++end;
            uint32_t k = 0;
            while (k < klen && at + k < end && region->text[at + k] == key[k]) ++k;
            if (k == klen && at + k < end && region->text[at + k] == '=') {
                const uint32_t from = at + k + 1;
                uint32_t n = end - from;
                if (capacity) {
                    if (n > capacity - 1) n = capacity - 1;
                    is__copy(out, region->text + from, n);
                    out[n] = 0;
                }
                found = (int)(end - from);
                break;
            }
            at = end + 1;
        }
        __asm__ volatile("" ::: "memory");
        if (region->seq == before) return found;
    }
    return IS_ERR_NO_SERVICE;
}

/* Copies every "key=value" line whose key starts with `prefix` into out
 * (capacity bytes, each line ended with '\n', the whole with 0); how many,
 * or IS_ERR_NO_SERVICE. Lines that do not fit whole are left out. */
static inline int is_list(const char* prefix, char* out, uint32_t capacity) {
    const is_region* region = is_region_get();
    if (capacity) out[0] = 0;
    if (!region) return IS_ERR_NO_SERVICE;
    const uint32_t plen = is__length(prefix);
    for (int attempt = 0; attempt < 1000; ++attempt) {
        const int32_t before = region->seq;
        if (before & 1) {
            is__syscall(IS_SYS_YIELD, 0, 0, 0, 0, 0);
            continue;
        }
        __asm__ volatile("" ::: "memory");
        int count = 0;
        uint32_t used = 0;
        uint32_t bytes = region->bytes;
        if (bytes > sizeof(region->text)) bytes = sizeof(region->text);
        uint32_t at = 0;
        while (at < bytes) {
            uint32_t end = at;
            while (end < bytes && region->text[end] != '\n') ++end;
            uint32_t k = 0;
            while (k < plen && at + k < end && region->text[at + k] == prefix[k]) ++k;
            if (k == plen && used + (end - at) + 2 <= capacity) {
                is__copy(out + used, region->text + at, end - at);
                used += end - at;
                out[used++] = '\n';
                ++count;
            }
            at = end + 1;
        }
        if (capacity) out[used < capacity ? used : capacity - 1] = 0;
        __asm__ volatile("" ::: "memory");
        if (region->seq == before) return count;
    }
    return IS_ERR_NO_SERVICE;
}

static inline long is_get_int(const char* key, long fallback) {
    char text[32];
    if (is_get(key, text, sizeof(text)) <= 0) return fallback;
    long value = 0;
    int negative = 0;
    const char* p = text;
    if (*p == '-') {
        negative = 1;
        ++p;
    }
    if (*p < '0' || *p > '9') return fallback;
    while (*p >= '0' && *p <= '9') value = value * 10 + (*p++ - '0');
    return negative ? -value : value;
}

static inline int is__op(uint32_t op, const char* key, const char* value, uint32_t max) {
    if (!is_region_get()) return IS_ERR_NO_SERVICE;
    const uint32_t klen = is__length(key);
    const uint32_t vlen = is__length(value);
    if (klen == 0 || klen >= IS_KEY_MAX || vlen >= IS_VALUE_MAX) return IS_ERR_TOO_LONG;
    is_request request;
    uint8_t* z = (uint8_t*)&request;
    for (uint64_t i = 0; i < sizeof(request); ++i) z[i] = 0;
    request.op = op;
    request.max = max;
    is__copy(request.key, key, klen);
    if (value) is__copy(request.value, value, vlen);
    is_reply reply;
    return is__request(&request, &reply);
}

static inline int is_set(const char* key, const char* value) { return is__op(IS_OP_SET, key, value, 0); }

static inline int is_set_int(const char* key, long value) {
    char text[24];
    char digits[24];
    int n = 0, i = 0;
    unsigned long v = value < 0 ? (unsigned long)(-value) : (unsigned long)value;
    do {
        digits[n++] = (char)('0' + v % 10);
        v /= 10;
    } while (v && n < 22);
    if (value < 0) text[i++] = '-';
    while (n) text[i++] = digits[--n];
    text[i] = 0;
    return is_set(key, text);
}

static inline int is_delete(const char* key) { return is__op(IS_OP_DELETE, key, "", 0); }
static inline int is_delete_prefix(const char* prefix) { return is__op(IS_OP_DELETE_PREFIX, prefix, "", 0); }

/* A list newest first: value becomes key.0, an older copy of it goes, and
 * at most `max` are kept (key.0 ... key.max-1). */
static inline int is_push(const char* key, const char* value, uint32_t max) {
    return is__op(IS_OP_PUSH, key, value, max);
}

/* Changes with every change (even numbers; 0 without the service). */
static inline int32_t is_sequence(void) {
    const is_region* region = is_region_get();
    return region ? region->seq : 0;
}

/* Sleeps until the sequence moves past `seen`, at most timeout_ms. */
static inline void is_wait(int32_t seen, uint64_t timeout_ms) {
    const is_region* region = is_region_get();
    if (!region) return;
    is__syscall(IS_SYS_FUTEX_WAIT, (uint64_t)(uintptr_t)&region->seq, (uint64_t)(uint32_t)seen,
                timeout_ms * 1000000ull, 0, 0);
}

/* 1: the settings are kept on the disk; 0: until the restart only. */
static inline int is_persistent(void) {
    const is_region* region = is_region_get();
    return region ? (int)region->persistent : 0;
}

#ifdef __cplusplus
}
#endif

#endif
