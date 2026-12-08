/*
 * Virtual memory objects and handles (the kernel's Vmo and Handle syscalls,
 * 193 and 194; plans/objects.md). C and C++, raw syscalls, so native and
 * mlibc programs can both use it.
 *
 * A VMO is memory held by handle: read and write it, map it (anywhere or at a
 * fixed address; munmap takes the mapping away), give it a size, and pass it
 * on with fewer rights (vmo_handle_duplicate, vmo_handle_send). A mapping can
 * never get a protection its handle's rights do not allow, also not later
 * through mprotect. Closing every handle leaves mappings working: they hold
 * the memory themselves. vmo_from_fd gives a VMO of a memfd's (or a /tmp,
 * /dev/shm file's) pages: the same memory.
 *
 * Children (vmo_create_child): a snapshot is a copy-on-write copy that reads
 * as its parent until it writes (a page of its own is made when it writes,
 * or when a mapping of it first touches the page; what the parent writes
 * later may or may not show, as Zircon's "snapshot at least on write"); a
 * slice is a window onto the same memory that cannot change size.
 *
 * Every call returns -errno on failure: EBADF (not a VMO), EACCES (the handle
 * lacks a right), EPERM (a memfd's seal forbids it), EINVAL, ENOMEM.
 */
#ifndef INSTANTOS_VMO_H
#define INSTANTOS_VMO_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef uint64_t vmo_handle_t;

/* Rights (the kernel's HandleRights). */
#define VMO_RIGHT_READ      (1u << 0)
#define VMO_RIGHT_WRITE     (1u << 1)
#define VMO_RIGHT_MAP       (1u << 2)
#define VMO_RIGHT_DUPLICATE (1u << 6)
#define VMO_RIGHT_TRANSFER  (1u << 7)
#define VMO_RIGHT_EXECUTE   (1u << 8)
#define VMO_RIGHT_RESIZE    (1u << 9)
#define VMO_RIGHT_SAME      0xFFFFFFFFu

/* Protection for vmo_map: any of these, or VMO_PROT_NONE alone. */
#define VMO_PROT_READ  (1u << 0)
#define VMO_PROT_WRITE (1u << 1)
#define VMO_PROT_EXEC  (1u << 2)
#define VMO_PROT_NONE  (1u << 8)

#define VMO_MAP_FIXED 1u          /* map at `addr`, replacing what is there */
#define VMO_CHILD_SNAPSHOT 1u     /* vmo_create_child: a copy-on-write copy (also vmo_info.flags) */
#define VMO_CHILD_SLICE 2u        /* vmo_create_child: a window onto the same memory */
#define VMO_CHILD_SNAPSHOT_STRICT 4u /* the parent's contents now, whatever either writes later */
#define VMO_OP_COMMIT 1u          /* vmo_op_range: make the pages now */
#define VMO_OP_DECOMMIT 2u        /* give them back: they read as zeros (not on a snapshot) */
#define VMO_OP_ZERO 3u            /* zero them */
#define VMO_INFO_FILE 4u          /* vmo_info.flags: a regular file's pages */
#define VMO_SEND_MOVE 1u          /* vmo_handle_send closes the sender's handle */
#define VMO_HANDLE_TYPE 15u       /* vmo_handle_info's type for a VMO */

typedef struct vmo_info {
    uint64_t id;                  /* the object's id: equal for handles to one VMO */
    uint64_t size;
    uint64_t committed;           /* bytes of memory it holds now */
    uint32_t rights;              /* this handle's */
    uint32_t flags;               /* VMO_CHILD_SNAPSHOT or VMO_CHILD_SLICE for a child */
    char name[32];
    uint64_t mappings;            /* regions of any process that map its pages */
} vmo_info;

typedef struct vmo_handle_info_t {
    uint32_t type;
    uint32_t rights;
    uint64_t id;
} vmo_handle_info_t;

typedef struct vmo__map_args {
    uint64_t addr, offset, length, prot, flags;
} vmo__map_args;

enum {
    VMO__SYS_VMO = 193,
    VMO__SYS_HANDLE = 194,
};

static inline int64_t vmo__syscall(uint64_t number, uint64_t op, uint64_t a, uint64_t b, uint64_t c, uint64_t d) {
    uint64_t r;
    register uint64_t rbx __asm__("rbx") = op;
    register uint64_t r10 __asm__("r10") = a;
    register uint64_t rdx __asm__("rdx") = b;
    register uint64_t r8 __asm__("r8") = c;
    register uint64_t r9 __asm__("r9") = d;
    __asm__ volatile("syscall"
                     : "=a"(r)
                     : "a"(number), "r"(rbx), "r"(r10), "r"(rdx), "r"(r8), "r"(r9)
                     : "rcx", "r11", "memory");
    return (int64_t)r;
}

/* A new VMO of `size` bytes (rounded up to pages), zeroed; its handle, which
   has every right. */
static inline int64_t vmo_create(uint64_t size) {
    return vmo__syscall(VMO__SYS_VMO, 0, size, 0, 0, 0);
}

/* Bytes read from `offset` (fewer at its end). */
static inline int64_t vmo_read(vmo_handle_t vmo, void* buffer, uint64_t count, uint64_t offset) {
    return vmo__syscall(VMO__SYS_VMO, 1, vmo, (uint64_t)(uintptr_t)buffer, count, offset);
}

/* Bytes written at `offset`; writing past the end makes it bigger. */
static inline int64_t vmo_write(vmo_handle_t vmo, const void* buffer, uint64_t count, uint64_t offset) {
    return vmo__syscall(VMO__SYS_VMO, 2, vmo, (uint64_t)(uintptr_t)buffer, count, offset);
}

static inline int64_t vmo_get_size(vmo_handle_t vmo) {
    return vmo__syscall(VMO__SYS_VMO, 3, vmo, 0, 0, 0);
}

/* Needs Write and Resize. A mapping past the new end reads zeros. */
static inline int64_t vmo_set_size(vmo_handle_t vmo, uint64_t size) {
    return vmo__syscall(VMO__SYS_VMO, 4, vmo, size, 0, 0);
}

/* Maps `length` bytes from `offset` (page-aligned); the address. Its pages
   are made as they are touched; munmap removes the mapping. */
static inline int64_t vmo_map(vmo_handle_t vmo, uint64_t addr, uint64_t offset, uint64_t length, uint32_t prot,
                              uint32_t flags) {
    vmo__map_args args;
    args.addr = addr;
    args.offset = offset;
    args.length = length;
    args.prot = prot;
    args.flags = flags;
    return vmo__syscall(VMO__SYS_VMO, 5, vmo, (uint64_t)(uintptr_t)&args, 0, 0);
}

/* A VMO of a file's pages. `fd` is the kernel's handle of the file (a native
   program's fd). A memfd's or RamFS file's (/tmp, /dev/shm) are its memory:
   Write and Resize only when it is open for writing and no seal forbids
   them. A regular file's on a disk or the initrd is read-only (Read, Map,
   Execute): its pages are the ones the system keeps for the file, read as they
   are touched and shared with every program mapping it; a snapshot child of
   it is a private, writable copy. A page already read keeps its contents if
   the file is written later. */
static inline int64_t vmo_from_fd(uint64_t fd) {
    return vmo__syscall(VMO__SYS_VMO, 6, fd, 0, 0, 0);
}

static inline int64_t vmo_get_info(vmo_handle_t vmo, vmo_info* info) {
    return vmo__syscall(VMO__SYS_VMO, 7, vmo, (uint64_t)(uintptr_t)info, 0, 0);
}

/* Up to 31 bytes; needs Write. */
static inline int64_t vmo_set_name(vmo_handle_t vmo, const char* name, uint64_t length) {
    return vmo__syscall(VMO__SYS_VMO, 8, vmo, (uint64_t)(uintptr_t)name, length, 0);
}

/* A child of `size` bytes from `offset` (page-aligned; size rounded up), kind
   VMO_CHILD_SNAPSHOT or VMO_CHILD_SLICE (inside the parent); its handle. Needs
   Read and Duplicate; a snapshot's handle also gets Write and Resize, a
   slice's loses Resize. */
static inline int64_t vmo_create_child(vmo_handle_t vmo, uint32_t kind, uint64_t offset, uint64_t size) {
    uint64_t args[3];
    args[0] = kind;
    args[1] = offset;
    args[2] = size;
    return vmo__syscall(VMO__SYS_VMO, 9, vmo, (uint64_t)(uintptr_t)args, 0, 0);
}

/* VMO_OP_COMMIT, VMO_OP_DECOMMIT or VMO_OP_ZERO on [offset, offset+length);
   needs Write. */
static inline int64_t vmo_op_range(vmo_handle_t vmo, uint32_t op, uint64_t offset, uint64_t length) {
    return vmo__syscall(VMO__SYS_VMO, 10, vmo, op, offset, length);
}

/* A second handle with `rights` (a subset of this one's, or VMO_RIGHT_SAME);
   needs Duplicate. */
static inline int64_t vmo_handle_duplicate(vmo_handle_t handle, uint32_t rights) {
    return vmo__syscall(VMO__SYS_HANDLE, 0, handle, rights, 0, 0);
}

/* The same, with this handle closed; needs no right. */
static inline int64_t vmo_handle_replace(vmo_handle_t handle, uint32_t rights) {
    return vmo__syscall(VMO__SYS_HANDLE, 1, handle, rights, 0, 0);
}

/* Puts a handle with the same rights into process `pid`; its value there
   (tell the receiver by any channel). Needs Transfer. */
static inline int64_t vmo_handle_send(vmo_handle_t handle, uint32_t pid, uint32_t flags) {
    return vmo__syscall(VMO__SYS_HANDLE, 2, handle, pid, flags, 0);
}

/* Any handle's type, rights and object id. */
static inline int64_t vmo_handle_info(uint64_t handle, vmo_handle_info_t* info) {
    return vmo__syscall(VMO__SYS_HANDLE, 3, handle, (uint64_t)(uintptr_t)info, 0, 0);
}

/* Closes any handle (the Close syscall). */
static inline int64_t vmo_handle_close(uint64_t handle) {
    return vmo__syscall(6, handle, 0, 0, 0, 0);
}

#ifdef __cplusplus
}
#endif

#endif
