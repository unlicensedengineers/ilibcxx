/*
 * Screen capture (the compositor's capture sessions): a program sees the
 * whole screen, or one window, as a stream of frames, for sharing it (a
 * browser's getDisplayMedia), recording it or anything else.
 *
 *     isc_session s;
 *     isc_options o = { 0 };                 // the screen, 30 frames a second, with the pointer
 *     if (isc_open(&s, &o) != ISC_OK) ...    // the first time, the user is asked
 *     isc_frame f;
 *     while (isc_next(&s, &f, 1000) == ISC_OK) {
 *         ... f.pixels: f.width x f.height BGRA (alpha 255), f.stride bytes a row ...
 *         isc_release(&s);
 *     }
 *     isc_close(&s);
 *
 * The compositor copies only what changed on screen, at most max_fps times a
 * second, and nothing while nothing changes, into one of a few frames of
 * memory it shares with the program; isc_next sleeps until there is a newer
 * frame than the one the program had. A frame's damage says what changed
 * since the frame before it (the whole frame when frames were skipped).
 *
 * Asking: the first time a program (by its app: /Apps/<Name>/..., else its
 * file's name) opens a session, the compositor asks the signed-in user
 * "Allow <Name> to see your screen?" and isc_open waits for the answer,
 * which is remembered for the account (the store's
 * user.<name>.capture.allow.<app>, Settings > Privacy > Screen capture).
 * While any session runs the taskbar shows a sharing button; its popup lists
 * them, and Stop ends one (isc_next then returns ISC_ERR_ENDED).
 *
 * C and C++, raw syscalls only (like <instantos/settings.h>), so native and
 * mlibc programs both include it. One session per isc_session; a program
 * may hold several.
 */
#ifndef INSTANTOS_CAPTURE_H
#define INSTANTOS_CAPTURE_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define ISC_SERVICE "graphics.compositor"
#define ISC_PROTOCOL_VERSION 1u   /* the compositor service's message version */
#define ISC_VERSION 1u            /* of the shared header below */
#define ISC_MAGIC 0x50414353u     /* "SCAP" */
#define ISC_MAX_SLOTS 3u

enum {
    ISC_OK = 0,
    ISC_ERR_NO_SERVICE = -3,    /* no compositor */
    ISC_ERR_DENIED = -13,       /* the user said no (or said no before) */
    ISC_ERR_NOT_FOUND = -2,     /* no such window */
    ISC_ERR_BUSY = -16,         /* too many sessions */
    ISC_ERR_NO_MEMORY = -12,
    ISC_ERR_INVALID = -22,
    ISC_ERR_TIMEOUT = -110,     /* isc_next: no newer frame in time */
    ISC_ERR_ENDED = -32,        /* isc_next: stopped from the taskbar, the window went, or closed */
};

/* isc_options.flags */
enum {
    ISC_CURSOR = 1u << 0,       /* draw the pointer into the frames (the default for the screen) */
    ISC_NO_CURSOR = 1u << 1,    /* never */
};

/* What a session follows. */
typedef struct isc_options {
    uint64_t window;            /* a window's id (isc_windows), or 0: the whole screen */
    uint32_t max_fps;           /* 1-60, 0: 30 */
    uint32_t flags;
} isc_options;

/* A window that can be captured (the signed-in user's, not minimized away). */
typedef struct isc_window {
    uint64_t id;
    uint32_t width;             /* its content */
    uint32_t height;
    uint32_t flags;             /* ISC_WINDOW_* */
    uint32_t owner_pid;
    char title[96];
    char app[40];               /* the app's name, as the user is asked about it */
} isc_window;

enum {
    ISC_WINDOW_FOCUSED = 1u << 0,
    ISC_WINDOW_MINIMIZED = 1u << 1,
};

/* ---- the memory a session shares ------------------------------------ */

typedef struct isc_slot {
    volatile uint32_t busy;     /* the program reads it (isc_next .. isc_release) */
    uint32_t width;
    uint32_t height;
    uint32_t flags;             /* ISC_FRAME_* */
    uint64_t frame;             /* its number, from 1 */
    uint64_t time_ns;           /* when it was made (the kernel's GetTimeNs) */
    int32_t damage_x, damage_y, damage_w, damage_h;
    int32_t cursor_x, cursor_y; /* the pointer, in the frame (screen) */
} isc_slot;

enum {
    ISC_FRAME_CURSOR_DRAWN = 1u << 0,
};

enum {
    ISC_STATE_RUNNING = 0,
    ISC_STATE_STOPPED = 1,      /* the user pressed Stop */
    ISC_STATE_GONE = 2,         /* the window closed, or the compositor ended the session */
};

typedef struct isc_header {
    uint32_t magic;
    uint32_t version;
    volatile uint32_t seq;      /* moves with every frame and state change: the futex word */
    volatile uint32_t latest;   /* the slot of the newest frame, ISC_MAX_SLOTS before the first */
    volatile uint32_t state;    /* ISC_STATE_* */
    uint32_t slot_count;
    uint32_t max_width;         /* every slot holds max_width x max_height */
    uint32_t max_height;
    uint32_t stride;            /* bytes a row, max_width * 4 */
    uint32_t max_fps;
    uint64_t frames;            /* made so far */
    uint64_t bytes_copied;      /* by the compositor, for the curious (and the checks) */
    uint64_t copy_ns;           /* the compositor's time making the frames */
    uint64_t reserved[3];
    isc_slot slots[ISC_MAX_SLOTS];
} isc_header;

typedef struct isc_session {
    uint64_t id;
    isc_header* header;
    uint8_t* pixels[ISC_MAX_SLOTS];
    uint32_t held;              /* the slot isc_next handed out, or ISC_MAX_SLOTS */
    uint64_t last_frame;
    uint64_t handles[1 + ISC_MAX_SLOTS];   /* the header's and the slots' (SharedFree at close) */
} isc_session;

typedef struct isc_frame {
    const uint8_t* pixels;      /* BGRA, alpha 255 */
    uint32_t width;
    uint32_t height;
    uint32_t stride;
    uint32_t flags;             /* ISC_FRAME_* */
    uint64_t frame;
    uint64_t time_ns;
    int32_t damage_x, damage_y, damage_w, damage_h;  /* changed since the frame before */
    int32_t cursor_x, cursor_y;
    uint32_t skipped;           /* frames made in between that the program never saw */
} isc_frame;

/* ---- the protocol (graphics.compositor requests) --------------------- */

enum {
    ISC_OP_WINDOW_AT = 3,       /* index -> one isc_window; ISC_ERR_NOT_FOUND past the end */
    ISC_OP_OPEN = 4,            /* isc_options -> session id, header + slot handles (granted) */
    ISC_OP_CLOSE = 5,           /* session id */
};

typedef struct isc_request {
    uint16_t version;           /* the service's MessageHeader */
    uint16_t opcode;
    uint32_t reserved;
    uint32_t index;
    uint32_t pad;
    uint64_t session;
    isc_options options;
} isc_request;

typedef struct isc_reply {
    int32_t status;
    uint32_t reserved;
    uint64_t session;
    uint64_t header;            /* handles in the caller's table */
    uint64_t slots[ISC_MAX_SLOTS];
    isc_window window;
} isc_reply;

/* ---- raw syscalls ---------------------------------------------------- */

enum {
    ISC__SYS_SHARED_MAP = 45,
    ISC__SYS_SHARED_FREE = 46,
    ISC__SYS_QUEUE_REQUEST = 64,
    ISC__SYS_SERVICE_CONNECT = 66,
    ISC__SYS_TIME_NS = 145,
    ISC__SYS_FUTEX_WAIT = 168,
};

static inline uint64_t isc__syscall(uint64_t nr, uint64_t a, uint64_t b, uint64_t c, uint64_t d, uint64_t e) {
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
}

#define ISC__FAILED(v) ((v) >= (uint64_t)-4095)

typedef struct isc__message {
    uint64_t id;
    uint32_t sender_pid;
    uint16_t flags;
    uint16_t reserved;
    uint64_t size;
    uint8_t data[256];
} isc__message;

static inline void isc__zero(void* p, uint64_t n) {
    uint8_t* d = (uint8_t*)p;
    while (n--) *d++ = 0;
}

/* The compositor's queue, connected once per translation unit. */
static uint64_t isc__queue __attribute__((unused)) = (uint64_t)-1;

static inline int isc__request(isc_request* request, isc_reply* reply) {
    if (isc__queue == (uint64_t)-1) {
        const uint64_t q = isc__syscall(ISC__SYS_SERVICE_CONNECT, (uint64_t)(uintptr_t)ISC_SERVICE, 0, 0, 0, 0);
        if (ISC__FAILED(q)) return ISC_ERR_NO_SERVICE;
        isc__queue = q;
    }
    isc__message message;
    isc__zero(&message, sizeof(message));
    message.flags = 1; /* IPC_MESSAGE_REQUEST */
    request->version = ISC_PROTOCOL_VERSION;
    message.size = sizeof(*request);
    const uint8_t* s = (const uint8_t*)request;
    for (uint64_t i = 0; i < sizeof(*request); ++i) message.data[i] = s[i];
    isc__zero(reply, sizeof(*reply));
    uint64_t size = 0;
    const uint64_t r = isc__syscall(ISC__SYS_QUEUE_REQUEST, isc__queue, (uint64_t)(uintptr_t)&message,
                                    (uint64_t)(uintptr_t)reply, sizeof(*reply), (uint64_t)(uintptr_t)&size);
    if (ISC__FAILED(r) || size < sizeof(int32_t)) return ISC_ERR_NO_SERVICE;
    return reply->status;
}

/* Up to `capacity` windows into out; how many there are (or an error). */
static inline int isc_windows(isc_window* out, int capacity) {
    int n = 0;
    for (uint32_t i = 0; i < 64; ++i) {
        isc_request request;
        isc__zero(&request, sizeof(request));
        request.opcode = ISC_OP_WINDOW_AT;
        request.index = i;
        isc_reply reply;
        const int status = isc__request(&request, &reply);
        if (status == ISC_ERR_NOT_FOUND) break;
        if (status != ISC_OK) return n ? n : status;
        if (n < capacity && out) out[n] = reply.window;
        ++n;
    }
    return n;
}

/* Opens a session (asking the user the first time); ISC_OK and s filled. */
static inline int isc_open(isc_session* s, const isc_options* options) {
    isc__zero(s, sizeof(*s));
    s->held = ISC_MAX_SLOTS;
    isc_request request;
    isc__zero(&request, sizeof(request));
    request.opcode = ISC_OP_OPEN;
    if (options) request.options = *options;
    isc_reply reply;
    const int status = isc__request(&request, &reply);
    if (status != ISC_OK) return status;
    const uint64_t header = isc__syscall(ISC__SYS_SHARED_MAP, reply.header, 0, 0, 0, 0);
    if (ISC__FAILED(header) || header == 0) return ISC_ERR_NO_MEMORY;
    s->handles[0] = reply.header;
    for (uint32_t i = 0; i < ISC_MAX_SLOTS; ++i) s->handles[1 + i] = reply.slots[i];
    s->header = (isc_header*)(uintptr_t)header;
    if (s->header->magic != ISC_MAGIC || s->header->version != ISC_VERSION) return ISC_ERR_INVALID;
    for (uint32_t i = 0; i < s->header->slot_count && i < ISC_MAX_SLOTS; ++i) {
        const uint64_t p = isc__syscall(ISC__SYS_SHARED_MAP, reply.slots[i], 0, 0, 0, 0);
        if (ISC__FAILED(p) || p == 0) return ISC_ERR_NO_MEMORY;
        s->pixels[i] = (uint8_t*)(uintptr_t)p;
    }
    s->id = reply.session;
    return ISC_OK;
}

/* Lets the compositor write the slot the last isc_next handed out again. */
static inline void isc_release(isc_session* s) {
    if (s->header && s->held < ISC_MAX_SLOTS) {
        __atomic_store_n(&s->header->slots[s->held].busy, 0u, __ATOMIC_SEQ_CST);
    }
    s->held = ISC_MAX_SLOTS;
}

/* The newest frame newer than the last one returned; waits up to
 * timeout_ms (0: does not wait). The frame stays valid until isc_release
 * or the next isc_next. */
static inline int isc_next(isc_session* s, isc_frame* f, uint32_t timeout_ms) {
    if (!s->header) return ISC_ERR_INVALID;
    isc_release(s);
    isc_header* h = s->header;
    const uint64_t deadline = isc__syscall(ISC__SYS_TIME_NS, 0, 0, 0, 0, 0) + (uint64_t)timeout_ms * 1000000ull;
    for (;;) {
        if (h->state != ISC_STATE_RUNNING) return ISC_ERR_ENDED;
        const uint32_t seen = __atomic_load_n(&h->seq, __ATOMIC_SEQ_CST);
        const uint32_t latest = __atomic_load_n(&h->latest, __ATOMIC_SEQ_CST);
        if (latest < ISC_MAX_SLOTS && h->slots[latest].frame > s->last_frame) {
            __atomic_store_n(&h->slots[latest].busy, 1u, __ATOMIC_SEQ_CST);
            /* Still the newest: the compositor never writes the newest slot or
             * one marked busy, so it is ours until released. */
            if (__atomic_load_n(&h->latest, __ATOMIC_SEQ_CST) == latest) {
                const isc_slot* slot = &h->slots[latest];
                s->held = latest;
                f->pixels = s->pixels[latest];
                f->width = slot->width;
                f->height = slot->height;
                f->stride = h->stride;
                f->flags = slot->flags;
                f->frame = slot->frame;
                f->time_ns = slot->time_ns;
                f->cursor_x = slot->cursor_x;
                f->cursor_y = slot->cursor_y;
                f->skipped = s->last_frame && slot->frame > s->last_frame + 1
                                 ? (uint32_t)(slot->frame - s->last_frame - 1) : 0;
                if (f->skipped || !s->last_frame) {
                    f->damage_x = 0;
                    f->damage_y = 0;
                    f->damage_w = (int32_t)slot->width;
                    f->damage_h = (int32_t)slot->height;
                } else {
                    f->damage_x = slot->damage_x;
                    f->damage_y = slot->damage_y;
                    f->damage_w = slot->damage_w;
                    f->damage_h = slot->damage_h;
                }
                s->last_frame = slot->frame;
                return ISC_OK;
            }
            __atomic_store_n(&h->slots[latest].busy, 0u, __ATOMIC_SEQ_CST);
            continue;
        }
        const uint64_t now = isc__syscall(ISC__SYS_TIME_NS, 0, 0, 0, 0, 0);
        if (now >= deadline) return ISC_ERR_TIMEOUT;
        /* Sleep until seq moves (the compositor wakes it with each frame). */
        isc__syscall(ISC__SYS_FUTEX_WAIT, (uint64_t)(uintptr_t)&h->seq, seen, deadline - now, 0, 0);
    }
}

/* Ends the session and unmaps its memory. */
static inline int isc_close(isc_session* s) {
    if (!s->header) return ISC_ERR_INVALID;
    isc_release(s);
    isc_request request;
    isc__zero(&request, sizeof(request));
    request.opcode = ISC_OP_CLOSE;
    request.session = s->id;
    isc_reply reply;
    const int status = isc__request(&request, &reply);
    for (uint32_t i = 0; i < 1 + ISC_MAX_SLOTS; ++i) {
        if (s->handles[i]) isc__syscall(ISC__SYS_SHARED_FREE, s->handles[i], 0, 0, 0, 0);
        s->handles[i] = 0;
    }
    s->header = 0;
    return status;
}

#ifdef __cplusplus
}
#endif

#endif
