// Files on Linux, macOS and other POSIX systems. Paths are the host's own,
// except /System's and /Apps's (paths.cpp).
#ifndef _WIN32

#include "host.hpp"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <pwd.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <unistd.h>

// The C library's st_atime ... are macros, and would rename std::Stat's too.
static std::uint64_t accessed(const struct stat& info) { return static_cast<std::uint64_t>(info.st_atime); }
static std::uint64_t modified(const struct stat& info) { return static_cast<std::uint64_t>(info.st_mtime); }
static std::uint64_t altered(const struct stat& info) { return static_cast<std::uint64_t>(info.st_ctime); }
#undef st_atime
#undef st_mtime
#undef st_ctime

namespace host {

namespace {

int failure() {
    switch (errno) {
    case EPERM: return -kPerm;
    case ENOENT: return -kNoEntry;
    case EBADF: return -kBadHandle;
    case ENOMEM: return -kNoMemory;
    case EACCES: return -kAccess;
    case EEXIST: return -kExists;
    case EXDEV: return -kCrossDevice;
    case ENOTDIR: return -kNotDirectory;
    case EISDIR: return -kIsDirectory;
    case EINVAL: return -kInvalid;
    case EMFILE:
    case ENFILE: return -kTooManyFiles;
    case ENOSPC: return -kNoSpace;
    case EROFS: return -kReadOnly;
    case ENAMETOOLONG: return -kNameTooLong;
    case ENOTEMPTY: return -kNotEmpty;
    default: return -kIo;
    }
}

void fill(const struct stat& in, std::Stat* out) {
    *out = {};
    out->st_dev = static_cast<std::uint64_t>(in.st_dev);
    out->st_ino = static_cast<std::uint64_t>(in.st_ino);
    out->st_mode = static_cast<std::uint32_t>(in.st_mode);
    out->st_nlink = static_cast<std::uint32_t>(in.st_nlink);
    out->st_uid = in.st_uid;
    out->st_gid = in.st_gid;
    out->st_size = static_cast<std::uint64_t>(in.st_size);
    out->st_blksize = static_cast<std::uint64_t>(in.st_blksize);
    out->st_blocks = static_cast<std::uint64_t>(in.st_blocks);
    out->st_atime = accessed(in);
    out->st_mtime = modified(in);
    out->st_ctime = altered(in);
}

std::FileType type_of(const char* directory, const struct dirent* entry) {
    switch (entry->d_type) {
    case DT_DIR: return std::FileType::Directory;
    case DT_REG: return std::FileType::Regular;
    case DT_CHR: return std::FileType::CharDevice;
    case DT_BLK: return std::FileType::BlockDevice;
    case DT_FIFO: return std::FileType::Pipe;
    case DT_SOCK: return std::FileType::Socket;
    default: break;
    }
    // A link shows as what it points to; some file systems do not say.
    char path[kMaxPath];
    struct stat info;
    SDL_snprintf(path, sizeof(path), "%s/%s", directory, entry->d_name);
    if (::stat(path, &info) != 0) {
        return entry->d_type == DT_LNK ? std::FileType::Symlink : std::FileType::Regular;
    }
    return S_ISDIR(info.st_mode) ? std::FileType::Directory : std::FileType::Regular;
}

}  // namespace

int file_open(const char* path, std::uint64_t flags, std::uint64_t mode) {
    int native = O_CLOEXEC;
    switch (flags & 3) {
    case 0: native |= O_RDONLY; break;
    case 1: native |= O_WRONLY; break;
    default: native |= O_RDWR; break;
    }
    if (flags & 0100) native |= O_CREAT;
    if (flags & 0200) native |= O_EXCL;
    if (flags & 01000) native |= O_TRUNC;
    if (flags & 02000) native |= O_APPEND;
    if (flags & 04000) native |= O_NONBLOCK;
    if (flags & 0200000) native |= O_DIRECTORY;
    if (flags & 0400000) native |= O_NOFOLLOW;
    // Programs written for Zandex often leave the mode out.
    const int fd = ::open(path, native, static_cast<mode_t>(mode ? mode & 07777 : 0644));
    return fd >= 0 ? fd : failure();
}

std::int64_t file_read(int fd, void* buffer, std::uint64_t count) {
    ssize_t got;
    do {
        got = ::read(fd, buffer, count);
    } while (got < 0 && errno == EINTR);
    return got >= 0 ? got : failure();
}

std::int64_t file_write(int fd, const void* buffer, std::uint64_t count) {
    ssize_t put;
    do {
        put = ::write(fd, buffer, count);
    } while (put < 0 && errno == EINTR);
    return put >= 0 ? put : failure();
}

std::int64_t file_seek(int fd, std::int64_t offset, int whence) {
    const off_t at = ::lseek(fd, static_cast<off_t>(offset), whence);
    return at >= 0 ? static_cast<std::int64_t>(at) : failure();
}

int file_close(int fd) {
    return ::close(fd) == 0 ? 0 : failure();
}

int file_stat(const char* path, std::Stat* out) {
    struct stat info;
    if (::stat(path, &info) != 0) {
        return failure();
    }
    fill(info, out);
    return 0;
}

int file_fstat(int fd, std::Stat* out) {
    struct stat info;
    if (::fstat(fd, &info) != 0) {
        return failure();
    }
    fill(info, out);
    return 0;
}

int path_mkdir(const char* path, std::uint64_t mode) {
    return ::mkdir(path, static_cast<mode_t>(mode & 07777)) == 0 ? 0 : failure();
}

int path_rmdir(const char* path) {
    return ::rmdir(path) == 0 ? 0 : failure();
}

int path_unlink(const char* path) {
    return ::unlink(path) == 0 ? 0 : failure();
}

int path_rename(const char* from, const char* to) {
    return ::rename(from, to) == 0 ? 0 : failure();
}

std::int64_t path_readdir(const char* path, std::DirEntry* entries, std::uint64_t count) {
    DIR* directory = ::opendir(path);
    if (!directory) {
        return failure();
    }
    std::uint64_t n = 0;
    while (n < count) {
        const struct dirent* entry = ::readdir(directory);
        if (!entry) {
            break;
        }
        if (SDL_strcmp(entry->d_name, ".") == 0 || SDL_strcmp(entry->d_name, "..") == 0) {
            continue;
        }
        std::DirEntry& out = entries[n++];
        SDL_strlcpy(out.name, entry->d_name, sizeof(out.name));
        out.inode = static_cast<std::uint64_t>(entry->d_ino);
        out.type = type_of(path, entry);
    }
    ::closedir(directory);
    return static_cast<std::int64_t>(n);
}

std::uint64_t process_id() {
    return static_cast<std::uint64_t>(::getpid());
}

[[noreturn]] void thread_end() {
    ::pthread_exit(nullptr);
}

void user_name(char* out, std::size_t size) {
    const struct passwd* user = ::getpwuid(::getuid());
    SDL_strlcpy(out, user && user->pw_name ? user->pw_name : "user", size);
}

void prepare_environment() {
    ::signal(SIGPIPE, SIG_IGN);     // a write to a closed pipe or socket fails instead
    const char* home = ::getenv("HOME");
    if (!home || home[0] != '/') {
        const struct passwd* user = ::getpwuid(::getuid());
        ::setenv("HOME", user && user->pw_dir ? user->pw_dir : "/tmp", 1);
    }
}

bool resolve_path(const char* path, char* out, std::size_t size) {
    return resolve_system_path(path, out, size) || SDL_strlcpy(out, path, size) < size;
}

bool virtual_directory(const char*) {
    return false;
}

std::int64_t virtual_readdir(const char*, std::DirEntry*, std::uint64_t) {
    return -kNoEntry;
}

}  // namespace host

#endif
