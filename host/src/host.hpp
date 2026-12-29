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
    kNoProcess = 3,
    kInterrupted = 4,
    kIo = 5,
    kBadHandle = 9,
    kNoChild = 10,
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
    kBrokenPipe = 32,
    kNameTooLong = 36,
    kNoSyscall = 38,
    kNotEmpty = 39,
    kNotSocket = 88,
    kNeedsAddress = 89,
    kMessageSize = 90,
    kWrongProtocol = 91,
    kNoOption = 92,
    kNoProtocol = 93,
    kNotSupported = 95,
    kNoFamily = 97,
    kAddressInUse = 98,
    kNoAddress = 99,
    kNetUnreachable = 101,
    kAborted = 103,
    kReset = 104,
    kConnected = 106,
    kNotConnected = 107,
    kTimedOut = 110,
    kRefused = 111,
    kHostUnreachable = 113,
    kAlready = 114,
    kInProgress = 115,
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

// ---- processes.cpp, processes_posix.cpp, processes_windows.cpp ------------------

// A file descriptor, or a Windows HANDLE.
using Native = std::intptr_t;
constexpr Native kNoNative = -1;

// One end of a pipe, or a terminal: its master (read and written here), or
// its slave, which is given to a program as its stdin, stdout and stderr.
struct Pipe {
    int references;
    Native in;              // read from here, or kNoNative
    Native out;             // written to there, or kNoNative
    void* console;          // a master's, on Windows: its HPCON
    Pipe* terminal;         // a slave's master
    // What was read and nobody has taken yet.
    char* buffer;
    int first;
    int count;
    bool started;           // a thread reads
    bool ended;             // and has come to the end
    bool closed;            // the program has closed it
    Native wake[2];         // ends the thread's read (POSIX)
};

Pipe* pipe_new(Native in, Native out);
void pipe_retain(Pipe* pipe);
void pipe_release(Pipe* pipe);
void pipe_close(Pipe* pipe);            // the program's handle to it
bool pipe_start(Pipe* pipe);            // with the lock held: from now on it is read
std::int64_t pipe_read(Pipe* pipe, void* buffer, std::uint64_t count);

struct Process {
    int references;
    std::uint32_t pid;
    Native native;          // Windows: its HANDLE
    bool child;             // Wait has yet to be told of it
    bool ended;
    bool killed;
    int exitCode;
    int signal;
    Pipe* terminal;         // on Windows, the master of the terminal it runs in
};

// A program's stdin, stdout or stderr: a pipe or slave, a file, or (neither)
// this program's own.
struct Stdio {
    Pipe* pipe;
    int fd;                 // or -1
};

struct Launch {
    const char* path;
    const char* const* argv;
    const char* const* envp;
    const char* cwd;
    Stdio stdio[3];
};

int process_start(const Launch& launch, Process** out);
void process_release(Process* process);
bool find_program(const char* path, char* out, std::size_t size, bool* ours);
const char* native_argument(const char* argument, char* room, std::size_t size);

extern const char* const kProgramSuffix;
bool native_can_run(const char* path);
bool native_search(const char* name, char* out, std::size_t size);  // in PATH
int native_start(const Launch& launch, const char* program, bool ours, Process* process);
void native_wait(Process* process);
void native_kill(Process* process);     // with the lock held, not ended yet
void native_forget(Process* process);
int native_pipe(Native* in, Native* out);
int native_terminal(Pipe** master, Pipe** slave);
int native_terminal_size(Pipe* master, int rows, int columns);
void native_hang_up(Pipe* master);
std::int64_t native_read(Pipe* pipe, void* buffer, std::size_t count);
std::int64_t native_write(Pipe* pipe, const void* buffer, std::uint64_t count);
bool native_wakeable(Pipe* pipe);
void native_stop_reading(Pipe* pipe);
void native_free(Pipe* pipe);
// A file's descriptor as a Native (not a new one).
Native native_of(int fd);

// ---- sockets.cpp ------------------------------------------------------------------

struct Socket;

// Poll's bits, Linux's.
constexpr int kPollIn = 0x0001;
constexpr int kPollOut = 0x0004;
constexpr int kPollError = 0x0008;
constexpr int kPollHangUp = 0x0010;
constexpr int kPollInvalid = 0x0020;

std::int64_t socket_create(std::uint64_t domain, std::uint64_t type, std::uint64_t protocol, Socket** out);
void socket_retain(Socket* socket);     // with the lock held
void socket_release(Socket* socket);
void socket_close(Socket* socket);      // the program's handle to it
// The calls on a socket: a to d are what follows the handle.
std::int64_t socket_call(std::Syscall call, Socket* socket, std::uint64_t a, std::uint64_t b, std::uint64_t c,
                         std::uint64_t d);
std::int64_t socket_accept(Socket* socket, void* address, std::uint32_t* length, Socket** out);
int socket_ready(Socket* socket, int events);   // without waiting
// With the lock held: `changed` is signalled once `socket` has one of
// `events`, until the watch is taken back.
struct SocketWatch {
    SocketWatch* next;
    Socket* socket;
    std::uint64_t serial;
    int events;
    bool fired;
};
void socket_watch(SocketWatch* watch, Socket* socket, int events);
void socket_unwatch(SocketWatch* watch);

// ---- audio.cpp ----------------------------------------------------------------------

std::uint64_t audio_request(const std::IPCMessage* message, void* response, std::uint64_t capacity,
                            std::uint64_t* size);
std::uint64_t audio_device(std::uint64_t command, std::uint64_t index, void* info);

// Memory shared with a service, by handle.
struct Region {
    int references;
    void* memory;
};
std::uint64_t region_handle(Region* region);    // a new handle to it
void region_release(Region* region);            // with the lock held
void futex_changed();                           // wakes who sleeps on a futex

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
