#pragma once

// The host runtime's own parts (see ../README.md). syscall.hpp comes first,
// before any system header: it is the interface being implemented, and its
// `environ` must not meet a macro of that name.
//
// These files are compiled against the host's C headers and SDL. They use no
// C++ library: libinstant's std:: templates are in the same program.

#include <syscall.hpp>

#include <SDL3/SDL.h>

namespace host {

// Zandex's errno values (Linux's), whatever the host's are.
enum Error : int {
    kPerm = 1,
    kNoEntry = 2,
    kIo = 5,
    kBadHandle = 9,
    kAgain = 11,
    kNoMemory = 12,
    kAccess = 13,
    kExists = 17,
    kCrossDevice = 18,
    kNotDirectory = 20,
    kIsDirectory = 21,
    kInvalid = 22,
    kTooManyFiles = 24,
    kNoSpace = 28,
    kReadOnly = 30,
    kNameTooLong = 36,
    kNoSyscall = 38,
    kNotEmpty = 39,
    kTimedOut = 110,
};

constexpr std::uint64_t error(int code) {
    return static_cast<std::uint64_t>(-static_cast<std::int64_t>(code));
}

constexpr std::size_t kMaxPath = 1024;

// ---- files (files_posix.cpp, files_windows.cpp) -------------------------------
//
// Paths here are Zandex paths already resolved to the host's (resolve_path).
// Everything returns a value >= 0, or -Error.

int file_open(const char* path, std::uint64_t flags, std::uint64_t mode);
std::int64_t file_read(int fd, void* buffer, std::uint64_t count);
std::int64_t file_write(int fd, const void* buffer, std::uint64_t count);
std::int64_t file_seek(int fd, std::int64_t offset, int whence);
int file_close(int fd);
int file_stat(const char* path, std::Stat* out);
int file_fstat(int fd, std::Stat* out);
int path_mkdir(const char* path, std::uint64_t mode);
int path_rmdir(const char* path);
int path_unlink(const char* path);
int path_rename(const char* from, const char* to);
std::int64_t path_readdir(const char* path, std::DirEntry* entries, std::uint64_t count);
std::uint64_t process_id();
// Ends the calling thread.
[[noreturn]] void thread_end();
// The signed-in user's name, as the host has it.
void user_name(char* out, std::size_t size);
// Before main: HOME and LANG as Zandex programs expect them.
void prepare_environment();
// A Zandex path as the host's; false when nothing can be there.
bool resolve_path(const char* path, char* out, std::size_t size);
// Whether a path names a directory that exists only in Zandex's view (the
// root and /XTDrives on Windows), and its entries.
bool virtual_directory(const char* path);
std::int64_t virtual_readdir(const char* path, std::DirEntry* entries, std::uint64_t count);

// ---- paths.cpp ------------------------------------------------------------------

void find_system_root();
// /System and /Apps: the folders shipped beside the program. False when the
// path is not in them.
bool resolve_system_path(const char* path, char* out, std::size_t size);
// Whether `path` is `prefix` or below it; `rest` gets what follows.
bool below(const char* path, const char* prefix, const char** rest);

// ---- settings.cpp ---------------------------------------------------------------

void settings_start();
std::uint64_t settings_request(const std::IPCMessage* request, void* response, std::uint64_t capacity,
                               std::uint64_t* size);
void* settings_region();

// ---- kernel.cpp, windows.cpp --------------------------------------------------

// One lock for every object; `changed` is signalled whenever a queue gets a
// message or a thread ends.
extern SDL_Mutex* lock;
extern SDL_Condition* changed;

struct Queue {
    static constexpr int kCapacity = 512;
    int references;
    int first;
    int count;
    std::IPCMessage messages[kCapacity];
};

struct Surface {
    int references;
    int width;
    int height;
    std::uint32_t* pixels;
};

struct Window;

void queue_release(Queue* queue);       // with the lock held
bool queue_push(Queue* queue, const std::IPCMessage& message);   // with the lock held
void surface_release(Surface* surface); // with the lock held

Window* window_create(int width, int height);
void window_destroy(Window* window);
Queue* window_queue(Window* window);
std::uint32_t window_id(const Window* window);
bool window_post(std::uint64_t id, const std::Event& event);
void window_title(Window* window, const char* title);
void window_attach(Window* window, Surface* surface);
// With the lock held; true when a window shows it, and then, with the lock
// given up (SDL takes locks of its own), frames_ready() is to be called.
bool surface_committed(Surface* surface, int x, int y, int width, int height);
void frames_ready();
std::uint64_t window_control(Window* window, std::WindowControlAction action, std::uint64_t xy, int width, int height);
std::uint64_t clipboard(std::uint64_t op, std::uint64_t a, std::uint64_t b, std::uint64_t c, std::uint64_t d);
bool system_prefers_dark();

// Ends the program with `code` (from any thread; the caller does not go on).
[[noreturn]] void quit(int code);

void kernel_start();
void windows_start();
// The event loop, on the main thread, until quit(); returns the exit code.
int windows_run();
// Ends windows_run from another thread.
void windows_stop(int code);

void log(const char* format, ...);

}  // namespace host
