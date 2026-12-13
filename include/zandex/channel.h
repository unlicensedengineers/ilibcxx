/*
 * Channels (plans/native-abi.md step 3). C and C++.
 *
 * zdex_channel_create makes two endpoints: what one writes, the other reads,
 * message by message (up to 65536 bytes and 64 handles each). Handles written
 * move: the writer's are closed and the reader gets new ones to the same
 * objects. Files, pipes, sockets, and VMOs, events and channels with the
 * Transfer right can move; ports and a channel's own endpoints cannot.
 *
 * Signals (<zandex/wait.h>): READABLE while a message waits, WRITABLE while
 * the peer is there and has room (256 messages), PEER_CLOSED once every
 * handle to the peer is gone.
 *
 * zdex_channel_call writes a request and waits for its reply: the kernel puts
 * a transaction id in the request's first 4 bytes; the server answers with a
 * message starting with the same 4 bytes, which only the caller receives.
 *
 * Errors: -EAGAIN (nothing to read / peer full), -EPIPE (32, peer closed),
 * -EMSGSIZE (90: buffers too small; actual_* say what is needed), -EBADF,
 * -EACCES, -EINVAL, -ETIMEDOUT.
 */
#ifndef ZANDEX_CHANNEL_H
#define ZANDEX_CHANNEL_H

#include <zandex/abi.h>

#ifdef __cplusplus
extern "C" {
#endif

#define ZDEX_CHANNEL_MAX_BYTES 65536u
#define ZDEX_CHANNEL_MAX_HANDLES 64u

typedef struct zdex_channel_read_args {
    void* bytes;
    zdex_handle_t* handles;
    uint32_t bytes_cap;
    uint32_t handles_cap;
    uint32_t actual_bytes;     /* set by the kernel */
    uint32_t actual_handles;
} zdex_channel_read_args;

typedef struct zdex_channel_call_args {
    const void* write_bytes;           /* at least 4 bytes: the transaction id goes first */
    const zdex_handle_t* write_handles;
    uint32_t write_byte_count;
    uint32_t write_handle_count;
    void* read_bytes;
    zdex_handle_t* read_handles;
    uint32_t read_bytes_cap;
    uint32_t read_handles_cap;
    uint32_t actual_bytes;             /* set by the kernel */
    uint32_t actual_handles;
} zdex_channel_call_args;

enum {
    ZDEX__SYS_CHANNEL_CREATE = 1035,
    ZDEX__SYS_CHANNEL_WRITE = 1036,
    ZDEX__SYS_CHANNEL_READ = 1037,
    ZDEX__SYS_CHANNEL_CALL = 1038,
};

static inline int64_t zdex_channel_create(zdex_handle_t out[2]) {
    return zdex__syscall(ZDEX__SYS_CHANNEL_CREATE, 0, (uint64_t)(uintptr_t)out, 0, 0, 0);
}

static inline int64_t zdex_channel_write(zdex_handle_t channel, const void* bytes, uint32_t byte_count,
                                         const zdex_handle_t* handles, uint32_t handle_count) {
    return zdex__syscall(ZDEX__SYS_CHANNEL_WRITE, channel, (uint64_t)(uintptr_t)bytes, byte_count,
                         (uint64_t)(uintptr_t)handles, handle_count);
}

static inline int64_t zdex_channel_read(zdex_handle_t channel, zdex_channel_read_args* args) {
    return zdex__syscall(ZDEX__SYS_CHANNEL_READ, channel, (uint64_t)(uintptr_t)args, 0, 0, 0);
}

static inline int64_t zdex_channel_call(zdex_handle_t channel, zdex_channel_call_args* args, uint64_t deadline) {
    return zdex__syscall(ZDEX__SYS_CHANNEL_CALL, channel, (uint64_t)(uintptr_t)args, deadline, 0, 0);
}

#ifdef __cplusplus
}
#endif

#endif
