/*
 * InstantOS audio client (audio plan step 5): play sound through
 * audio-manager, which mixes every program's streams into the audio device.
 *
 * Self-contained (raw syscalls, <stdint.h> only), C and C++, so native
 * programs and mlibc ones (Ladybird) use the same header.
 *
 *     ia_stream s;
 *     if (ia_open(&s, 44100, 2, IA_FORMAT_S16, 0) == IA_OK) {
 *         ia_write(&s, frames, count, 1);     // blocks while the ring is full
 *         ia_drain(&s, 2000);                 // until audio-manager took it all
 *         ia_close(&s);
 *     }
 *
 * How it works: audio-manager (a service, "audio-manager") makes each
 * stream's ring in shared memory and gives the client a handle to it
 * (SharedGrant). The client writes interleaved frames and moves write_pos;
 * audio-manager reads at the device's pace, moves read_pos and bumps
 * read_seq, a futex word the client sleeps on when the ring is full. Rates
 * other than 48000 Hz are resampled there; mono plays on both channels.
 * Positions count frames from the stream's start and never wrap.
 */
#ifndef INSTANTOS_AUDIO_H
#define INSTANTOS_AUDIO_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define IA_SERVICE "audio-manager"
#define IA_VERSION 1u
#define IA_DEVICE_RATE 48000u

enum { IA_FORMAT_S16 = 1, IA_FORMAT_F32 = 2 };

/* Status codes: IA_OK or a negative errno. */
enum {
    IA_OK = 0,
    IA_ERR_NO_SERVICE = -2,   /* audio-manager is not running */
    IA_ERR_IO = -5,
    IA_ERR_NO_MEMORY = -12,
    IA_ERR_BUSY = -16,        /* the device is used by someone else (AudioTest) */
    IA_ERR_NO_DEVICE = -19,   /* no audio device */
    IA_ERR_INVALID = -22,
    IA_ERR_CLOSED = -32,      /* audio-manager dropped the stream */
};

/* ---- The protocol (requests over the service's queue) ------------------- */

enum {
    IA_OP_HELLO = 1,
    IA_OP_OPEN = 2,           /* rate, channels, format, frames (ring size; 0: 200 ms) */
    IA_OP_CLOSE = 3,          /* stream */
    IA_OP_STREAM_VOLUME = 4,  /* stream, volume, mute */
    IA_OP_GET_STATE = 5,
    IA_OP_SET_MASTER = 6,     /* volume (0..100, or IA_KEEP), mute (0/1, or IA_KEEP) */
    IA_OP_SET_LATENCY = 7,    /* frames = how far ahead of the device to mix, in ms (0: default) */
    IA_OP_SET_DEVICE = 8,     /* stream = the output's device slot, or IA_KEEP for auto */
    IA_OP_OPEN_MONITOR = 9,   /* frames (ring size; 0: 1 s): a loopback of the mix */
};
#define IA_KEEP 0xFFFFFFFFu

typedef struct ia_request {
    uint32_t op;
    uint32_t version;         /* IA_VERSION */
    uint32_t tgid;            /* the client process (GetTgid): dropped when it exits */
    uint32_t stream;
    uint32_t rate;
    uint32_t channels;
    uint32_t format;
    uint32_t frames;
    uint32_t volume;          /* stream: 0..65536 = 0..1.0; master: 0..100 */
    uint32_t mute;
    uint32_t reserved[6];
} ia_request;

typedef struct ia_reply {
    int32_t status;
    uint32_t stream;
    uint64_t ring_handle;     /* a SharedMemory handle in the client's table */
    uint32_t ring_bytes;
    uint32_t master_volume;   /* 0..100 */
    uint32_t master_mute;
    uint32_t device_rate;     /* 48000 */
    uint32_t has_device;
    uint32_t device_open;     /* audio-manager holds the device now */
    uint32_t jacks;           /* 1 headphone, 2 line-out */
    uint32_t streams;         /* open streams */
    uint32_t latency_frames;  /* what audio-manager keeps queued on the device */
    uint32_t underruns;       /* device underruns since audio-manager started */
    uint32_t device;          /* the output's device slot (ia_device), IA_KEEP: none */
    uint32_t device_auto;     /* 1: auto (the device plugged in last), 0: chosen */
} ia_reply;

/* The shared ring: this header, then the frames at data_offset. */
#define IA_RING_MAGIC 0x52445541u /* "AUDR" */
typedef struct ia_ring {
    uint32_t magic;
    uint32_t version;
    uint32_t rate;
    uint32_t channels;
    uint32_t format;
    uint32_t frame_bytes;
    uint32_t capacity;        /* frames */
    uint32_t data_offset;
    volatile uint32_t paused;     /* client: audio-manager plays silence for it */
    volatile uint32_t draining;   /* client: no more data is coming (no underrun at the end) */
    volatile uint32_t closed;     /* audio-manager: the stream is gone */
    volatile int32_t read_seq;    /* futex word: bumped whenever read_pos moves */
    volatile uint64_t write_pos;  /* frames the client has written */
    volatile uint64_t read_pos;   /* frames audio-manager has consumed */
    volatile uint64_t underruns;  /* periods the stream ran dry while playing */
} ia_ring;
#define IA_RING_DATA_OFFSET 128u

/* ---- Raw syscalls ------------------------------------------------------ */

enum {
    IA_SYS_CLOSE = 6,
    IA_SYS_SHARED_MAP = 45,
    IA_SYS_SHARED_FREE = 46,
    IA_SYS_QUEUE_REQUEST = 64,
    IA_SYS_SERVICE_CONNECT = 66,
    IA_SYS_FUTEX_WAIT = 168,
    IA_SYS_FUTEX_WAKE = 169,
    IA_SYS_GET_TGID = 170,
    IA_SYS_AUDIO = 182,
};

#ifdef ZANDEX_HOST
/* Another system (host/README.md): the host runtime answers the calls. */
uint64_t _syscall_impl(uint64_t number, uint64_t arg1, uint64_t arg2, uint64_t arg3, uint64_t arg4, uint64_t arg5);
#endif

static inline uint64_t ia__syscall(uint64_t nr, uint64_t a, uint64_t b, uint64_t c, uint64_t d, uint64_t e) {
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

#define IA__FAILED(v) ((v) == (uint64_t)-1)

/* The kernel's IPCMessage. */
typedef struct ia__message {
    uint64_t id;
    uint32_t sender_pid;
    uint16_t flags;
    uint16_t reserved;
    uint64_t size;
    uint8_t data[256];
} ia__message;

static inline void ia__copy(void* dst, const void* src, uint64_t n) {
    uint8_t* d = (uint8_t*)dst;
    const uint8_t* s = (const uint8_t*)src;
    while (n--) *d++ = *s++;
}

static inline void ia__zero(void* dst, uint64_t n) {
    uint8_t* d = (uint8_t*)dst;
    while (n--) *d++ = 0;
}

/* A queue handle to audio-manager, or (uint64_t)-1. */
static inline uint64_t ia_connect(void) {
    return ia__syscall(IA_SYS_SERVICE_CONNECT, (uint64_t)(uintptr_t)IA_SERVICE, 0, 0, 0, 0);
}

static inline int ia_request_on(uint64_t queue, ia_request* request, ia_reply* reply) {
    ia__message message;
    ia__zero(&message, sizeof(message));
    message.flags = 1; /* IPC_MESSAGE_REQUEST */
    request->version = IA_VERSION;
    request->tgid = (uint32_t)ia__syscall(IA_SYS_GET_TGID, 0, 0, 0, 0, 0);
    message.size = sizeof(*request);
    ia__copy(message.data, request, sizeof(*request));
    uint64_t size = 0;
    ia__zero(reply, sizeof(*reply));
    const uint64_t r = ia__syscall(IA_SYS_QUEUE_REQUEST, queue, (uint64_t)(uintptr_t)&message,
                                   (uint64_t)(uintptr_t)reply, sizeof(*reply), (uint64_t)(uintptr_t)&size);
    if (IA__FAILED(r) || size < sizeof(int32_t)) return IA_ERR_NO_SERVICE;
    return reply->status;
}

/* ---- Streams ----------------------------------------------------------- */

typedef struct ia_stream {
    uint64_t queue;
    uint64_t ring_handle;
    ia_ring* ring;
    uint8_t* data;
    uint32_t id;
    uint32_t frame_bytes;
    uint32_t capacity;
} ia_stream;

/* Opens a stream: rate 8000..192000, 1 or 2 channels, IA_FORMAT_*, a ring
 * of `frames` (0: 200 ms). */
static inline int ia_open(ia_stream* s, uint32_t rate, uint32_t channels, uint32_t format, uint32_t frames) {
    ia__zero(s, sizeof(*s));
    s->queue = ia_connect();
    if (IA__FAILED(s->queue)) return IA_ERR_NO_SERVICE;
    ia_request request;
    ia_reply reply;
    ia__zero(&request, sizeof(request));
    request.op = IA_OP_OPEN;
    request.rate = rate;
    request.channels = channels;
    request.format = format;
    request.frames = frames;
    int status = ia_request_on(s->queue, &request, &reply);
    if (status == IA_OK) {
        const uint64_t address = ia__syscall(IA_SYS_SHARED_MAP, reply.ring_handle, 0, 0, 0, 0);
        if (IA__FAILED(address) || ((ia_ring*)(uintptr_t)address)->magic != IA_RING_MAGIC) {
            status = IA_ERR_IO;
        } else {
            s->ring_handle = reply.ring_handle;
            s->ring = (ia_ring*)(uintptr_t)address;
            s->data = (uint8_t*)(uintptr_t)address + s->ring->data_offset;
            s->id = reply.stream;
            s->frame_bytes = s->ring->frame_bytes;
            s->capacity = s->ring->capacity;
            return IA_OK;
        }
        request.op = IA_OP_CLOSE;
        request.stream = reply.stream;
        ia_request_on(s->queue, &request, &reply);
    }
    ia__syscall(IA_SYS_CLOSE, s->queue, 0, 0, 0, 0);
    s->queue = (uint64_t)-1;
    return status;
}

/* A loopback: what every program plays, mixed, before the master volume
 * (so whatever the volume or mute), at 48 kHz stereo float, read with
 * ia_read and closed with ia_close. Nothing comes while nothing plays or no
 * device is open (a recorder fills that time with silence by its clock);
 * ring->underruns counts periods lost because the reader fell a ring behind.
 * Here audio-manager writes write_pos and the reader moves read_pos. */
static inline int ia_open_monitor(ia_stream* s, uint32_t frames) {
    ia__zero(s, sizeof(*s));
    s->queue = ia_connect();
    if (IA__FAILED(s->queue)) return IA_ERR_NO_SERVICE;
    ia_request request;
    ia_reply reply;
    ia__zero(&request, sizeof(request));
    request.op = IA_OP_OPEN_MONITOR;
    request.frames = frames;
    int status = ia_request_on(s->queue, &request, &reply);
    if (status == IA_OK) {
        const uint64_t address = ia__syscall(IA_SYS_SHARED_MAP, reply.ring_handle, 0, 0, 0, 0);
        if (!IA__FAILED(address) && ((ia_ring*)(uintptr_t)address)->magic == IA_RING_MAGIC) {
            s->ring_handle = reply.ring_handle;
            s->ring = (ia_ring*)(uintptr_t)address;
            s->data = (uint8_t*)(uintptr_t)address + s->ring->data_offset;
            s->id = reply.stream;
            s->frame_bytes = s->ring->frame_bytes;
            s->capacity = s->ring->capacity;
            return IA_OK;
        }
        status = IA_ERR_IO;
        request.op = IA_OP_CLOSE;
        request.stream = reply.stream;
        ia_request_on(s->queue, &request, &reply);
    }
    ia__syscall(IA_SYS_CLOSE, s->queue, 0, 0, 0, 0);
    s->queue = (uint64_t)-1;
    return status;
}

/* A loopback's frames ready to read. */
static inline uint32_t ia_readable(const ia_stream* s) {
    return (uint32_t)(__atomic_load_n(&s->ring->write_pos, __ATOMIC_ACQUIRE) - s->ring->read_pos);
}

/* Reads up to `count` frames of a loopback into `out`; waits at most
 * timeout_ms for the first. The frames read, or IA_ERR_CLOSED. */
static inline long ia_read(ia_stream* s, void* out, uint32_t count, uint64_t timeout_ms) {
    uint8_t* dst = (uint8_t*)out;
    if (s->ring->closed) return IA_ERR_CLOSED;
    uint32_t ready = ia_readable(s);
    if (ready == 0 && timeout_ms) {
        const int32_t seen = s->ring->read_seq;
        ready = ia_readable(s);
        if (ready == 0) {
            ia__syscall(IA_SYS_FUTEX_WAIT, (uint64_t)(uintptr_t)&s->ring->read_seq, (uint64_t)(uint32_t)seen,
                        timeout_ms * 1000000ull, 0, 0);
            ready = ia_readable(s);
        }
    }
    if (ready > count) ready = count;
    const uint64_t at = s->ring->read_pos;
    uint32_t first = s->capacity - (uint32_t)(at % s->capacity);
    if (first > ready) first = ready;
    ia__copy(dst, s->data + (at % s->capacity) * s->frame_bytes, (uint64_t)first * s->frame_bytes);
    if (ready > first) ia__copy(dst + (uint64_t)first * s->frame_bytes, s->data, (uint64_t)(ready - first) * s->frame_bytes);
    __atomic_store_n(&s->ring->read_pos, at + ready, __ATOMIC_RELEASE);
    return (long)ready;
}

/* Frames the ring can take now. */
static inline uint32_t ia_writable(const ia_stream* s) {
    return s->capacity - (uint32_t)(s->ring->write_pos - s->ring->read_pos);
}

/* Frames played so far (taken by audio-manager; the device's own buffer
 * adds latency_frames on top). */
static inline uint64_t ia_position(const ia_stream* s) { return s->ring->read_pos; }

/* Sleeps until audio-manager moves read_pos (or timeout_ms passes). */
static inline void ia__wait(ia_stream* s, int32_t seen, uint64_t timeout_ms) {
    ia__syscall(IA_SYS_FUTEX_WAIT, (uint64_t)(uintptr_t)&s->ring->read_seq, (uint64_t)(uint32_t)seen,
                timeout_ms * 1000000ull, 0, 0);
}

/* Writes up to `frames` frames; with `block`, waits for room until all are
 * written. Returns the frames written, or a negative status. */
static inline long ia_write(ia_stream* s, const void* frames, uint32_t count, int block) {
    const uint8_t* src = (const uint8_t*)frames;
    uint32_t done = 0;
    s->ring->draining = 0;
    while (done < count) {
        if (s->ring->closed) return done ? (long)done : IA_ERR_CLOSED;
        const int32_t seen = s->ring->read_seq;
        uint32_t room = ia_writable(s);
        if (room == 0) {
            if (!block) break;
            ia__wait(s, seen, 100);
            continue;
        }
        if (room > count - done) room = count - done;
        const uint64_t at = s->ring->write_pos;
        uint32_t first = s->capacity - (uint32_t)(at % s->capacity);
        if (first > room) first = room;
        ia__copy(s->data + (at % s->capacity) * s->frame_bytes, src + (uint64_t)done * s->frame_bytes,
                 (uint64_t)first * s->frame_bytes);
        if (room > first) {
            ia__copy(s->data, src + (uint64_t)(done + first) * s->frame_bytes, (uint64_t)(room - first) * s->frame_bytes);
        }
        __atomic_store_n(&s->ring->write_pos, at + room, __ATOMIC_RELEASE);
        done += room;
    }
    return (long)done;
}

/* Waits until audio-manager has taken everything written (timeout_ms 0:
 * no limit). IA_OK, IA_ERR_CLOSED, or IA_ERR_IO on the timeout. */
static inline int ia_drain(ia_stream* s, uint64_t timeout_ms) {
    s->ring->draining = 1;
    uint64_t waited = 0;
    while (s->ring->read_pos < s->ring->write_pos) {
        if (s->ring->closed) return IA_ERR_CLOSED;
        if (timeout_ms && waited >= timeout_ms) return IA_ERR_IO;
        const int32_t seen = s->ring->read_seq;
        if (s->ring->read_pos >= s->ring->write_pos) break;
        ia__wait(s, seen, 50);
        waited += 50;   /* an upper bound: wakes come sooner */
    }
    return IA_OK;
}

static inline void ia_pause(ia_stream* s, int paused) { s->ring->paused = paused ? 1u : 0u; }

/* volume 0..1 (clamped), mute 0/1. */
static inline int ia_set_volume(ia_stream* s, float volume, int mute) {
    ia_request request;
    ia_reply reply;
    ia__zero(&request, sizeof(request));
    request.op = IA_OP_STREAM_VOLUME;
    request.stream = s->id;
    if (volume < 0.0f) volume = 0.0f;
    if (volume > 1.0f) volume = 1.0f;
    request.volume = (uint32_t)(volume * 65536.0f + 0.5f);
    request.mute = mute ? 1u : 0u;
    return ia_request_on(s->queue, &request, &reply);
}

static inline void ia_close(ia_stream* s) {
    if (IA__FAILED(s->queue) || !s->ring) return;
    ia_request request;
    ia_reply reply;
    ia__zero(&request, sizeof(request));
    request.op = IA_OP_CLOSE;
    request.stream = s->id;
    ia_request_on(s->queue, &request, &reply);
    ia__syscall(IA_SYS_SHARED_FREE, s->ring_handle, 0, 0, 0, 0);
    ia__syscall(IA_SYS_CLOSE, s->queue, 0, 0, 0, 0);
    s->ring = 0;
    s->queue = (uint64_t)-1;
}

/* ---- Devices ------------------------------------------------------------- */

/* The kernel's AudioDeviceInfo (the Audio syscall's Info): one device slot. */
typedef struct ia_device_info {
    char name[32];            /* the driver: "hda", "usb-audio" */
    uint32_t rate;            /* its preferred format */
    uint32_t channels;
    uint32_t bits;
    uint32_t busy;
    uint32_t volume_steps;
    int32_t volume_step_cdb;
    uint32_t volume_zero_step;
    uint32_t has_mute;
    uint32_t volume_step;
    uint32_t muted;
    uint32_t jacks;
    uint32_t present;         /* 0: unplugged */
    char label[64];           /* "Speakers (Realtek ALC221)" */
    uint32_t index;
    uint32_t reserved;
} ia_device_info;

/* Device slot `index`: IA_OK, or IA_ERR_NO_DEVICE past the last slot. */
static inline int ia_device(uint32_t index, ia_device_info* info) {
    const uint64_t r = ia__syscall(IA_SYS_AUDIO, 0 /* Info */, index, (uint64_t)(uintptr_t)info, 0, 0);
    if ((int64_t)r < 0) return (int)(int64_t)r;
    info->name[sizeof(info->name) - 1] = 0;
    info->label[sizeof(info->label) - 1] = 0;
    return IA_OK;
}

/* Plays through device slot `index` from now on (IA_KEEP: auto, the device
 * plugged in last). */
static inline int ia_set_device(uint32_t index, ia_reply* state) {
    const uint64_t queue = ia_connect();
    if (IA__FAILED(queue)) return IA_ERR_NO_SERVICE;
    ia_request request;
    ia__zero(&request, sizeof(request));
    request.op = IA_OP_SET_DEVICE;
    request.stream = index;
    const int status = ia_request_on(queue, &request, state);
    ia__syscall(IA_SYS_CLOSE, queue, 0, 0, 0, 0);
    return status;
}

/* ---- Master volume and state -------------------------------------------- */

/* How far ahead of the device audio-manager mixes, in ms (0: its default,
 * 30); it rounds to 10 ms periods, 20..70. */
static inline int ia_set_latency(uint32_t ms, ia_reply* state) {
    const uint64_t queue = ia_connect();
    if (IA__FAILED(queue)) return IA_ERR_NO_SERVICE;
    ia_request request;
    ia__zero(&request, sizeof(request));
    request.op = IA_OP_SET_LATENCY;
    request.frames = ms;
    const int status = ia_request_on(queue, &request, state);
    ia__syscall(IA_SYS_CLOSE, queue, 0, 0, 0, 0);
    return status;
}

/* audio-manager's state; and the master volume (0..100 or IA_KEEP) and mute
 * (0/1 or IA_KEEP) set first when given. */
static inline int ia_master(uint32_t volume, uint32_t mute, ia_reply* state) {
    const uint64_t queue = ia_connect();
    if (IA__FAILED(queue)) return IA_ERR_NO_SERVICE;
    ia_request request;
    ia__zero(&request, sizeof(request));
    request.op = (volume == IA_KEEP && mute == IA_KEEP) ? IA_OP_GET_STATE : IA_OP_SET_MASTER;
    request.volume = volume;
    request.mute = mute;
    const int status = ia_request_on(queue, &request, state);
    ia__syscall(IA_SYS_CLOSE, queue, 0, 0, 0, 0);
    return status;
}

#ifdef __cplusplus
}
#endif

#endif
