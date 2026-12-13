/*
 * Files and directories as capabilities (plans/native-abi.md step 5). C and C++.
 *
 * A directory handle reaches what lies beneath it and nothing else: a path
 * under it may not climb out with "..", and symlinks are followed inside it
 * (an absolute target starts at the directory itself). Its rights:
 * ZDEX_RIGHT_READ lists, stats and opens for reading; ZDEX_RIGHT_WRITE
 * creates, removes, renames and opens for writing. The file's own
 * permissions still apply.
 *
 * Your namespace binds names to directories. A native program starts with
 * /Apps, /System, /Users (read and write) and /XTDrives; zdex_ns_open("/Users/maya/notes.txt", ...)
 * opens the rest of the path under the longest bound name. The Unix
 * directories (/bin, /etc, /usr ...) are not in it, and listing "/" shows
 * only the namespace's names. A spawner may hand a child a namespace of its
 * own (ZDEX_ROLE_NAMESPACE in <zandex/process.h>).
 *
 * Files come back as file handles: read, write and seek them with the usual
 * calls. They are not inherited by programs a native program starts; give
 * them by spawn.
 */
#ifndef ZANDEX_DIR_H
#define ZANDEX_DIR_H

#include <zandex/abi.h>

#ifdef __cplusplus
extern "C" {
#endif

#define ZDEX_OPEN_READ       1u
#define ZDEX_OPEN_WRITE      2u
#define ZDEX_OPEN_CREATE     4u
#define ZDEX_OPEN_EXCLUSIVE  8u
#define ZDEX_OPEN_TRUNCATE   16u
#define ZDEX_OPEN_APPEND     32u
#define ZDEX_OPEN_DIRECTORY  64u   /* a directory handle */
#define ZDEX_OPEN_NOFOLLOW   128u  /* the last component may not be a symlink */

#define ZDEX_NODE_FILE       0u
#define ZDEX_NODE_DIRECTORY  1u
#define ZDEX_NODE_CHAR       2u
#define ZDEX_NODE_BLOCK      3u
#define ZDEX_NODE_PIPE       4u
#define ZDEX_NODE_SYMLINK    5u
#define ZDEX_NODE_SOCKET     6u

typedef struct zdex_dirent {
    char name[256];
    uint64_t inode;
    uint32_t type;       /* ZDEX_NODE_* */
    uint32_t reserved;
} zdex_dirent;

typedef struct zdex_stat {
    uint64_t size;
    uint64_t inode;
    uint64_t modified;   /* seconds since 1970 */
    uint32_t type;       /* ZDEX_NODE_* */
    uint32_t mode;       /* permission bits */
    uint32_t uid;
    uint32_t gid;
} zdex_stat;

enum {
    ZDEX__SYS_DIR_OPEN = 1046,
    ZDEX__SYS_DIR_READ = 1047,
    ZDEX__SYS_DIR_STAT = 1048,
    ZDEX__SYS_DIR_MAKE = 1049,
    ZDEX__SYS_DIR_REMOVE = 1050,
    ZDEX__SYS_DIR_RENAME = 1051,
    ZDEX__SYS_NS_BIND = 1052,
    ZDEX__SYS_NS_UNBIND = 1053,
    ZDEX__SYS_NS_OPEN = 1054,
    ZDEX__SYS_DIR_FROM_PATH = 1055,
};

/* A file (or with ZDEX_OPEN_DIRECTORY a directory) handle; rights 0 keeps
   what the flags and the directory allow. */
static inline int64_t zdex_dir_open(zdex_handle_t dir, const char* path, uint32_t flags, uint32_t rights) {
    return zdex__syscall(ZDEX__SYS_DIR_OPEN, dir, (uint64_t)(uintptr_t)path, flags, rights, 0);
}

/* Up to `count` entries from *cookie on (start it at 0); 0 at the end. */
static inline int64_t zdex_dir_read(zdex_handle_t dir, zdex_dirent* entries, uint32_t count, uint64_t* cookie) {
    return zdex__syscall(ZDEX__SYS_DIR_READ, dir, (uint64_t)(uintptr_t)entries, count, (uint64_t)(uintptr_t)cookie, 0);
}

static inline int64_t zdex_dir_stat(zdex_handle_t dir, const char* path, zdex_stat* out) {
    return zdex__syscall(ZDEX__SYS_DIR_STAT, dir, (uint64_t)(uintptr_t)path, (uint64_t)(uintptr_t)out, 0, 0);
}

static inline int64_t zdex_dir_make(zdex_handle_t dir, const char* path) {
    return zdex__syscall(ZDEX__SYS_DIR_MAKE, dir, (uint64_t)(uintptr_t)path, 0, 0, 0);
}

static inline int64_t zdex_dir_remove(zdex_handle_t dir, const char* path) {
    return zdex__syscall(ZDEX__SYS_DIR_REMOVE, dir, (uint64_t)(uintptr_t)path, 0, 0, 0);
}

static inline int64_t zdex_dir_rename(zdex_handle_t from_dir, const char* from, zdex_handle_t to_dir, const char* to) {
    return zdex__syscall(ZDEX__SYS_DIR_RENAME, from_dir, (uint64_t)(uintptr_t)from, to_dir, (uint64_t)(uintptr_t)to, 0);
}

static inline int64_t zdex_ns_bind(const char* path, zdex_handle_t dir) {
    return zdex__syscall(ZDEX__SYS_NS_BIND, (uint64_t)(uintptr_t)path, dir, 0, 0, 0);
}

static inline int64_t zdex_ns_unbind(const char* path) {
    return zdex__syscall(ZDEX__SYS_NS_UNBIND, (uint64_t)(uintptr_t)path, 0, 0, 0, 0);
}

static inline int64_t zdex_ns_open(const char* path, uint32_t flags, uint32_t rights) {
    return zdex__syscall(ZDEX__SYS_NS_OPEN, (uint64_t)(uintptr_t)path, flags, rights, 0, 0);
}

/* Posix programs and root only: a directory handle for any absolute path. */
static inline int64_t zdex_dir_from_path(const char* path, uint32_t rights) {
    return zdex__syscall(ZDEX__SYS_DIR_FROM_PATH, (uint64_t)(uintptr_t)path, rights, 0, 0, 0);
}

#ifdef __cplusplus
}
#endif

#endif
