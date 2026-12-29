/*
 * The system's clipboard and its history (the kernel's Clipboard syscall,
 * 185; cpu/clipboard.hpp). Self-contained (raw syscalls, <stdint.h> only), C
 * and C++, so native programs (libinstant) and mlibc ones (Ladybird) both
 * include it.
 *
 * An entry is up to IC_MAX_FORMATS representations of one thing, each a MIME
 * type and its bytes ("text/plain" is UTF-8 without a NUL; "image/png" a PNG
 * file). The newest entry is the clipboard; the others are its history
 * (Super+V shows it), newest first, IC_MAX_HISTORY at most. Copying a text
 * that is in the history already moves it to the top.
 *
 * Calls return a negative errno on failure.
 */
#ifndef INSTANTOS_CLIPBOARD_H
#define INSTANTOS_CLIPBOARD_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define IC_MAX_FORMATS 4
#define IC_MAX_HISTORY 25
#define IC_MAX_ENTRY_BYTES (64ull << 20)

/* One representation to copy (the kernel's ClipboardFormatIn). */
typedef struct ic_format {
    const char* mime;
    const void* data;
    uint64_t size;
} ic_format;

/* An entry as ic_list reports it (the kernel's ClipboardEntryInfo). */
typedef struct ic_entry {
    uint64_t id;
    uint64_t time_ns;          /* Unix time it was copied */
    uint32_t source_pid;
    uint32_t format_count;
    char source[32];           /* the copying program's name */
    char mimes[IC_MAX_FORMATS][48];
    uint64_t sizes[IC_MAX_FORMATS];
    char preview[160];         /* the start of its text/plain (whole characters), or "" */
} ic_entry;

enum {
    IC__SYS_CLIPBOARD = 185,
    IC__SET = 0,
    IC__GET = 1,
    IC__LIST = 2,
    IC__SELECT = 3,
    IC__REMOVE = 4,
    IC__SEQUENCE = 5,
};

#ifdef ZANDEX_HOST
/* Another system (host/README.md): the host runtime answers the calls. */
uint64_t _syscall_impl(uint64_t number, uint64_t arg1, uint64_t arg2, uint64_t arg3, uint64_t arg4, uint64_t arg5);
#endif

static inline int64_t ic__syscall(uint64_t op, uint64_t a, uint64_t b, uint64_t c, uint64_t d) {
#ifdef ZANDEX_HOST
    return (int64_t)_syscall_impl((uint64_t)IC__SYS_CLIPBOARD, op, a, b, c, d);
#else
    uint64_t r;
    register uint64_t rbx __asm__("rbx") = op;
    register uint64_t r10 __asm__("r10") = a;
    register uint64_t rdx __asm__("rdx") = b;
    register uint64_t r8 __asm__("r8") = c;
    register uint64_t r9 __asm__("r9") = d;
    __asm__ volatile("syscall"
                     : "=a"(r)
                     : "a"((uint64_t)IC__SYS_CLIPBOARD), "r"(rbx), "r"(r10), "r"(rdx), "r"(r8), "r"(r9)
                     : "rcx", "r11", "memory");
    return (int64_t)r;
#endif
}

/* A new entry on top of the history, of `count` representations; its id. */
static inline int64_t ic_set(const ic_format* formats, uint32_t count) {
    return ic__syscall(IC__SET, (uint64_t)(uintptr_t)formats, count, 0, 0);
}

/* A text on top (`length` bytes of UTF-8); its id. */
static inline int64_t ic_set_text(const char* text, uint64_t length) {
    ic_format format;
    format.mime = "text/plain";
    format.data = text;
    format.size = length;
    return ic_set(&format, 1);
}

/* Entry `id`'s representation of `mime` (id 0: the clipboard; mime null or
 * "": its first): its size, of which up to `capacity` bytes go to `buffer`
 * (capacity 0: the size alone). -ENOENT (-2) when it has none such. */
static inline int64_t ic_get(uint64_t id, const char* mime, void* buffer, uint64_t capacity) {
    return ic__syscall(IC__GET, id, (uint64_t)(uintptr_t)mime, (uint64_t)(uintptr_t)buffer, capacity);
}

/* Up to `capacity` entries, newest first; how many there are. */
static inline int64_t ic_list(ic_entry* entries, uint32_t capacity) {
    return ic__syscall(IC__LIST, (uint64_t)(uintptr_t)entries, capacity, 0, 0);
}

/* Entry `id` goes on top: it is the clipboard again. */
static inline int64_t ic_select(uint64_t id) {
    return ic__syscall(IC__SELECT, id, 0, 0, 0);
}

/* Forgets entry `id`. */
static inline int64_t ic_remove(uint64_t id) {
    return ic__syscall(IC__REMOVE, id, 0, 0, 0);
}

/* Forgets every entry. */
static inline int64_t ic_clear(void) {
    return ic__syscall(IC__REMOVE, 0, 0, 0, 0);
}

/* A number that changes whenever the clipboard does. */
static inline uint64_t ic_sequence(void) {
    return (uint64_t)ic__syscall(IC__SEQUENCE, 0, 0, 0, 0);
}

/* Whether entry `id` (0: the clipboard) has a representation of `mime`. */
static inline int ic_has(uint64_t id, const char* mime) {
    return ic_get(id, mime, 0, 0) >= 0;
}

#ifdef __cplusplus
}
#endif

#endif
