// Files on Windows. Zandex programs see a tree with one root:
//
//   /Users/<name>      the profile folder (HOME)
//   /Users             the folder it is in
//   /XTDrives/C        the drives
//   /tmp               the temporary folder
//   /System, /Apps     beside the program (paths.cpp)
//
// "C:\..." and "C:/..." work as they are (a file given on the command line).
#ifdef _WIN32

#include "host.hpp"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <errno.h>
#include <fcntl.h>
#include <io.h>
#include <process.h>
#include <shellapi.h>
#include <stdlib.h>
#include <sys/stat.h>

namespace host {

namespace {

char gProfile[kMaxPath];     // C:/Users/name
char gHome[kMaxPath];        // /Users/name

void forward_slashes(char* path) {
    for (; *path; ++path) {
        if (*path == '\\') {
            *path = '/';
        }
    }
}

bool narrow(const wchar_t* text, char* out, std::size_t size) {
    return WideCharToMultiByte(CP_UTF8, 0, text, -1, out, static_cast<int>(size), nullptr, nullptr) > 0;
}

struct Wide {
    wchar_t text[kMaxPath];
    bool ok;

    explicit Wide(const char* path) {
        ok = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, text, static_cast<int>(kMaxPath)) > 0;
        // "C:/" keeps its slash; the C library's stat wants others without.
        std::size_t n = ok ? wcslen(text) : 0;
        while (n > 3 && (text[n - 1] == L'/' || text[n - 1] == L'\\')) {
            text[--n] = L'\0';
        }
    }
};

int failure() {
    switch (errno) {
    case EPERM: return -kPerm;
    case ENOENT: return -kNoEntry;
    case EBADF: return -kBadHandle;
    case ENOMEM: return -kNoMemory;
    case EACCES: return -kAccess;
    case EEXIST: return -kExists;
    case EINVAL: return -kInvalid;
    case EMFILE: return -kTooManyFiles;
    case ENOSPC: return -kNoSpace;
    case ENOTEMPTY: return -kNotEmpty;
    default: return -kIo;
    }
}

int windows_failure() {
    switch (GetLastError()) {
    case ERROR_FILE_NOT_FOUND:
    case ERROR_PATH_NOT_FOUND: return -kNoEntry;
    case ERROR_ACCESS_DENIED:
    case ERROR_SHARING_VIOLATION: return -kAccess;
    case ERROR_ALREADY_EXISTS:
    case ERROR_FILE_EXISTS: return -kExists;
    case ERROR_DIRECTORY: return -kNotDirectory;
    case ERROR_NOT_SAME_DEVICE: return -kCrossDevice;
    case ERROR_DISK_FULL: return -kNoSpace;
    default: return -kIo;
    }
}

void fill(const struct _stat64& in, std::Stat* out) {
    *out = {};
    out->st_dev = in.st_dev;
    // The C library has only the owner's bits; the format bits are Zandex's.
    const std::uint32_t owner = in.st_mode & 0700;
    out->st_mode = (in.st_mode & 0170000) | owner | (owner >> 3) | (owner >> 6);
    out->st_nlink = static_cast<std::uint32_t>(in.st_nlink);
    out->st_size = static_cast<std::uint64_t>(in.st_size);
    out->st_blksize = 4096;
    out->st_blocks = (static_cast<std::uint64_t>(in.st_size) + 511) / 512;
    out->st_atime = static_cast<std::uint64_t>(in.st_atime);
    out->st_mtime = static_cast<std::uint64_t>(in.st_mtime);
    out->st_ctime = static_cast<std::uint64_t>(in.st_ctime);
}

bool has_drive(const char* path) {
    return ((path[0] >= 'A' && path[0] <= 'Z') || (path[0] >= 'a' && path[0] <= 'z')) && path[1] == ':';
}

bool is_root(const char* path) {
    return SDL_strcmp(path, "/") == 0;
}

bool is_drives(const char* path) {
    return SDL_strcmp(path, "/XTDrives") == 0 || SDL_strcmp(path, "/XTDrives/") == 0;
}

}  // namespace

int file_open(const char* path, std::uint64_t flags, std::uint64_t) {
    const Wide wide(path);
    if (!wide.ok) {
        return -kNoEntry;
    }
    int native = _O_BINARY | _O_NOINHERIT;
    switch (flags & 3) {
    case 0: native |= _O_RDONLY; break;
    case 1: native |= _O_WRONLY; break;
    default: native |= _O_RDWR; break;
    }
    if (flags & 0100) native |= _O_CREAT;
    if (flags & 0200) native |= _O_EXCL;
    if (flags & 01000) native |= _O_TRUNC;
    if (flags & 02000) native |= _O_APPEND;
    int fd = -1;
    _wsopen_s(&fd, wide.text, native, _SH_DENYNO, _S_IREAD | _S_IWRITE);
    return fd >= 0 ? fd : failure();
}

std::int64_t file_read(int fd, void* buffer, std::uint64_t count) {
    const unsigned most = count > 0x40000000ull ? 0x40000000u : static_cast<unsigned>(count);
    const int got = _read(fd, buffer, most);
    return got >= 0 ? got : failure();
}

std::int64_t file_write(int fd, const void* buffer, std::uint64_t count) {
    const unsigned most = count > 0x40000000ull ? 0x40000000u : static_cast<unsigned>(count);
    const int put = _write(fd, buffer, most);
    return put >= 0 ? put : failure();
}

std::int64_t file_seek(int fd, std::int64_t offset, int whence) {
    const std::int64_t at = _lseeki64(fd, offset, whence);
    return at >= 0 ? at : failure();
}

int file_close(int fd) {
    return _close(fd) == 0 ? 0 : failure();
}

int file_stat(const char* path, std::Stat* out) {
    const Wide wide(path);
    struct _stat64 info;
    if (!wide.ok) {
        return -kNoEntry;
    }
    if (_wstat64(wide.text, &info) != 0) {
        return failure();
    }
    fill(info, out);
    return 0;
}

int file_fstat(int fd, std::Stat* out) {
    struct _stat64 info;
    if (_fstat64(fd, &info) != 0) {
        return failure();
    }
    fill(info, out);
    return 0;
}

int path_mkdir(const char* path, std::uint64_t) {
    const Wide wide(path);
    return wide.ok && CreateDirectoryW(wide.text, nullptr) ? 0 : windows_failure();
}

int path_rmdir(const char* path) {
    const Wide wide(path);
    if (wide.ok && RemoveDirectoryW(wide.text)) {
        return 0;
    }
    return GetLastError() == ERROR_DIR_NOT_EMPTY ? -kNotEmpty : windows_failure();
}

int path_unlink(const char* path) {
    const Wide wide(path);
    return wide.ok && DeleteFileW(wide.text) ? 0 : windows_failure();
}

namespace {

// ~/.local/share/Trash/files is where Zandex programs put what is thrown away;
// here that is the Recycle Bin.
bool is_trash(const char* path) {
    char trash[kMaxPath];
    const int n = SDL_snprintf(trash, sizeof(trash), "%s/.local/share/Trash/files/", gProfile);
    if (n >= static_cast<int>(sizeof(trash)) || SDL_strlen(path) <= static_cast<std::size_t>(n)) {
        return false;
    }
    for (int i = 0; i < n; ++i) {
        if (SDL_tolower(path[i] == '\\' ? '/' : path[i]) != SDL_tolower(trash[i])) {
            return false;
        }
    }
    return true;
}

int recycle(const char* path) {
    wchar_t list[kMaxPath + 1] = {};    // ends with an empty name
    if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, list, static_cast<int>(kMaxPath)) <= 0) {
        return -kNoEntry;
    }
    for (wchar_t* c = list; *c; ++c) {
        if (*c == L'/') {
            *c = L'\\';
        }
    }
    if (GetFileAttributesW(list) == INVALID_FILE_ATTRIBUTES) {
        return windows_failure();
    }
    SHFILEOPSTRUCTW operation = {};
    operation.wFunc = FO_DELETE;
    operation.pFrom = list;
    // Asks before anything the bin cannot hold is gone for good.
    operation.fFlags = FOF_ALLOWUNDO | FOF_NOCONFIRMATION | FOF_WANTNUKEWARNING | FOF_SILENT;
    return SHFileOperationW(&operation) == 0 && !operation.fAnyOperationsAborted ? 0 : -kAccess;
}

}  // namespace

int path_rename(const char* from, const char* to) {
    if (is_trash(to)) {
        return recycle(from);
    }
    const Wide source(from);
    const Wide target(to);
    // Replaces a file that is there, as rename does on Zandex.
    return source.ok && target.ok && MoveFileExW(source.text, target.text, MOVEFILE_REPLACE_EXISTING)
               ? 0
               : windows_failure();
}

std::int64_t path_readdir(const char* path, std::DirEntry* entries, std::uint64_t count) {
    std::Stat info = {};
    const int status = file_stat(path, &info);
    if (status < 0) {
        return status;
    }
    if ((info.st_mode & 0170000) != 0040000) {
        return -kNotDirectory;
    }
    char pattern[kMaxPath];
    if (SDL_snprintf(pattern, sizeof(pattern), "%s/*", path) >= static_cast<int>(sizeof(pattern))) {
        return -kNameTooLong;
    }
    const Wide wide(pattern);
    WIN32_FIND_DATAW found;
    const HANDLE search = wide.ok ? FindFirstFileW(wide.text, &found) : INVALID_HANDLE_VALUE;
    if (search == INVALID_HANDLE_VALUE) {
        return GetLastError() == ERROR_FILE_NOT_FOUND ? 0 : windows_failure();
    }
    std::uint64_t n = 0;
    do {
        if (n == count) {
            break;
        }
        std::DirEntry& out = entries[n];
        // Hidden and system files (desktop.ini, NTUSER.DAT) stay out, as
        // the dialogs leave out names with a dot on Zandex.
        if ((found.dwFileAttributes & (FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM)) != 0 ||
            wcscmp(found.cFileName, L".") == 0 || wcscmp(found.cFileName, L"..") == 0 ||
            !narrow(found.cFileName, out.name, sizeof(out.name))) {
            continue;
        }
        out.inode = n + 1;
        out.type = (found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0 ? std::FileType::Directory
                                                                            : std::FileType::Regular;
        ++n;
    } while (FindNextFileW(search, &found));
    FindClose(search);
    return static_cast<std::int64_t>(n);
}

std::uint64_t process_id() {
    return static_cast<std::uint64_t>(_getpid());
}

[[noreturn]] void thread_end() {
    ExitThread(0);
}

void user_name(char* out, std::size_t size) {
    const char* slash = SDL_strrchr(gHome, '/');
    SDL_strlcpy(out, slash && slash[1] ? slash + 1 : "user", size);
}

void prepare_environment() {
    // Nothing is translated, on the standard streams either.
    for (int fd = 0; fd < 3; ++fd) {
        if (_get_osfhandle(fd) >= 0) {
            _setmode(fd, _O_BINARY);
        }
    }
    wchar_t wide[kMaxPath];
    DWORD length = GetEnvironmentVariableW(L"USERPROFILE", wide, static_cast<DWORD>(kMaxPath));
    if (length == 0 || length >= kMaxPath || !narrow(wide, gProfile, sizeof(gProfile))) {
        SDL_strlcpy(gProfile, "C:/Users/Public", sizeof(gProfile));
    }
    forward_slashes(gProfile);
    const char* slash = SDL_strrchr(gProfile, '/');
    SDL_snprintf(gHome, sizeof(gHome), "/Users/%s", slash && slash[1] ? slash + 1 : "user");
    // Always: Git Bash sets a HOME of its own kind.
    _putenv_s("HOME", gHome);
    if (!getenv("LANG")) {
        wchar_t locale[LOCALE_NAME_MAX_LENGTH];
        char name[LOCALE_NAME_MAX_LENGTH * 3];
        if (GetUserDefaultLocaleName(locale, LOCALE_NAME_MAX_LENGTH) > 0 && narrow(locale, name, sizeof(name))) {
            for (char* c = name; *c; ++c) {
                *c = *c == '-' ? '_' : *c;
            }
            _putenv_s("LANG", name);
        }
    }
}

bool resolve_path(const char* path, char* out, std::size_t size) {
    const char* rest = nullptr;
    if (resolve_system_path(path, out, size)) {
        return true;
    }
    if (below(path, gHome, &rest)) {
        SDL_snprintf(out, size, "%s%s", gProfile, rest);
        return true;
    }
    if (below(path, "/Users", &rest)) {
        SDL_strlcpy(out, gProfile, size);
        char* slash = SDL_strrchr(out, '/');
        if (slash) {
            *slash = '\0';
        }
        SDL_strlcat(out, rest, size);
        return true;
    }
    if (below(path, "/XTDrives", &rest) && rest[0] == '/' && rest[1] != '\0' && (rest[2] == '\0' || rest[2] == '/')) {
        SDL_snprintf(out, size, "%c:%s", rest[1], rest[2] == '/' ? rest + 2 : "/");
        return true;
    }
    if (below(path, "/tmp", &rest)) {
        wchar_t wide[kMaxPath];
        if (GetTempPathW(static_cast<DWORD>(kMaxPath), wide) == 0 || !narrow(wide, out, size)) {
            return false;
        }
        forward_slashes(out);
        const std::size_t length = SDL_strlen(out);
        if (length > 0 && out[length - 1] == '/') {
            out[length - 1] = '\0';
        }
        SDL_strlcat(out, rest, size);
        return true;
    }
    // Any other absolute path is Zandex's or Unix's: not here.
    return (path[0] != '/' || has_drive(path)) && SDL_strlcpy(out, path, size) < size;
}

bool virtual_directory(const char* path) {
    return is_root(path) || is_drives(path);
}

std::int64_t virtual_readdir(const char* path, std::DirEntry* entries, std::uint64_t count) {
    std::uint64_t n = 0;
    auto add = [&](const char* name) {
        if (n < count) {
            entries[n] = {};
            SDL_strlcpy(entries[n].name, name, sizeof(entries[n].name));
            entries[n].inode = n + 1;
            entries[n].type = std::FileType::Directory;
            ++n;
        }
    };
    if (is_root(path)) {
        add("Users");
        add("XTDrives");
        add("tmp");
        return static_cast<std::int64_t>(n);
    }
    const DWORD drives = GetLogicalDrives();
    for (int i = 0; i < 26; ++i) {
        if ((drives & (1u << i)) != 0) {
            const char name[2] = { static_cast<char>('A' + i), '\0' };
            add(name);
        }
    }
    return static_cast<std::int64_t>(n);
}

}  // namespace host

#endif
