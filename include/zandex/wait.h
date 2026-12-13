/*
 * Signals, events and ports (plans/native-abi.md step 2). C and C++.
 *
 * Every object a program waits for has signal bits. Files, pipes, sockets and
 * message queues: READABLE, WRITABLE, PEER_CLOSED, ERROR (what poll says). An
 * event: SIGNALED and USER0-7, which its holders set and clear. A port:
 * READABLE while a packet is ready.
 *
 * Wait for one object (zdex_object_wait_one) or up to 64 (zdex_object_wait_many)
 * until a deadline, or ask a port for a packet whenever an object's signals
 * come up (zdex_object_wait_async: once, or each time again) and read packets
 * with zdex_port_wait; zdex_port_queue puts a packet of your own on it (to wake
 * a loop from another thread). A port and its waits stay in the process that
 * made them.
 *
 * Deadlines are zdex_clock_monotonic() nanoseconds; ZDEX_TIME_INFINITE waits
 * for ever, 0 only looks. Errors: -ETIMEDOUT (110), -ECANCELED (125: the
 * handle was closed while waiting), -EINTR, -EBADF, -EACCES, -EINVAL,
 * -EOPNOTSUPP (the object has no signals).
 */
#ifndef ZANDEX_WAIT_H
#define ZANDEX_WAIT_H

#include <zandex/abi.h>

#ifdef __cplusplus
extern "C" {
#endif

#define ZDEX_SIGNAL_READABLE    (1u << 0)
#define ZDEX_SIGNAL_WRITABLE    (1u << 1)
#define ZDEX_SIGNAL_PEER_CLOSED (1u << 2)
#define ZDEX_SIGNAL_ERROR       (1u << 3)
#define ZDEX_SIGNAL_SIGNALED    (1u << 4)
#define ZDEX_SIGNAL_TERMINATED  (1u << 5)   /* a process, once it has ended */
#define ZDEX_SIGNAL_USER(n)     (1u << (24 + (n)))   /* n 0-7 */

#define ZDEX_TIME_INFINITE (~(uint64_t)0)

#define ZDEX_WAIT_ONCE   0u
#define ZDEX_WAIT_REPEAT 1u

#define ZDEX_PACKET_SIGNAL 1u
#define ZDEX_PACKET_USER   2u

typedef struct zdex_packet {
    uint64_t key;
    uint32_t type;          /* ZDEX_PACKET_SIGNAL or ZDEX_PACKET_USER */
    int32_t status;
    union {
        struct {
            uint32_t trigger;   /* the signals asked for */
            uint32_t observed;  /* the object's signals when it fired */
            uint64_t count;
        } signal;
        uint8_t user[48];
    };
} zdex_packet;

typedef struct zdex_wait_item {
    zdex_handle_t handle;
    uint32_t wait_for;
    uint32_t pending;       /* set by zdex_object_wait_many */
} zdex_wait_item;

enum {
    ZDEX__SYS_EVENT_CREATE = 1025,
    ZDEX__SYS_OBJECT_SIGNAL = 1026,
    ZDEX__SYS_OBJECT_WAIT_ONE = 1027,
    ZDEX__SYS_OBJECT_WAIT_MANY = 1028,
    ZDEX__SYS_PORT_CREATE = 1029,
    ZDEX__SYS_PORT_QUEUE = 1030,
    ZDEX__SYS_PORT_WAIT = 1031,
    ZDEX__SYS_OBJECT_WAIT_ASYNC = 1032,
    ZDEX__SYS_PORT_CANCEL = 1033,
    ZDEX__SYS_CLOCK_MONOTONIC = 1034,
};

static inline uint64_t zdex_clock_monotonic(void) {
    return (uint64_t)zdex__syscall(ZDEX__SYS_CLOCK_MONOTONIC, 0, 0, 0, 0, 0);
}

/* A deadline `ns` from now. */
static inline uint64_t zdex_deadline_after(uint64_t ns) {
    return zdex_clock_monotonic() + ns;
}

/* A new event, no signals set; its handle (Signal, Wait, Duplicate, Transfer). */
static inline int64_t zdex_event_create(void) {
    return zdex__syscall(ZDEX__SYS_EVENT_CREATE, 0, 0, 0, 0, 0);
}

/* Clears then sets an event's SIGNALED and USER bits; needs Signal. */
static inline int64_t zdex_object_signal(zdex_handle_t handle, uint32_t clear_mask, uint32_t set_mask) {
    return zdex__syscall(ZDEX__SYS_OBJECT_SIGNAL, handle, clear_mask, set_mask, 0, 0);
}

static inline int64_t zdex_object_wait_one(zdex_handle_t handle, uint32_t signals, uint64_t deadline,
                                           uint32_t* observed) {
    return zdex__syscall(ZDEX__SYS_OBJECT_WAIT_ONE, handle, signals, deadline, (uint64_t)(uintptr_t)observed, 0);
}

static inline int64_t zdex_object_wait_many(zdex_wait_item* items, uint32_t count, uint64_t deadline) {
    return zdex__syscall(ZDEX__SYS_OBJECT_WAIT_MANY, (uint64_t)(uintptr_t)items, count, deadline, 0, 0);
}

static inline int64_t zdex_port_create(void) {
    return zdex__syscall(ZDEX__SYS_PORT_CREATE, 0, 0, 0, 0, 0);
}

/* Queues a user packet (its key and user bytes; up to 256 wait). */
static inline int64_t zdex_port_queue(zdex_handle_t port, const zdex_packet* packet) {
    return zdex__syscall(ZDEX__SYS_PORT_QUEUE, port, (uint64_t)(uintptr_t)packet, 0, 0, 0);
}

static inline int64_t zdex_port_wait(zdex_handle_t port, uint64_t deadline, zdex_packet* packet) {
    return zdex__syscall(ZDEX__SYS_PORT_WAIT, port, deadline, (uint64_t)(uintptr_t)packet, 0, 0);
}

/* A ZDEX_PACKET_SIGNAL packet with `key` on `port` when `handle`'s signals
   meet `signals`: once (ZDEX_WAIT_ONCE) or each time they come up again
   (ZDEX_WAIT_REPEAT). */
static inline int64_t zdex_object_wait_async(zdex_handle_t handle, zdex_handle_t port, uint64_t key,
                                             uint32_t signals, uint32_t options) {
    return zdex__syscall(ZDEX__SYS_OBJECT_WAIT_ASYNC, handle, port, key, signals, options);
}

static inline int64_t zdex_port_cancel(zdex_handle_t port, zdex_handle_t handle, uint64_t key) {
    return zdex__syscall(ZDEX__SYS_PORT_CANCEL, port, handle, key, 0, 0);
}

#ifdef __cplusplus
}
#endif

#endif
