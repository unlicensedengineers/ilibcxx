// _syscall_impl on another system: the calls of <syscall.hpp> that the UI
// library and the desktop's apps make, with the numbers, structures and
// results they have on Zandex. A call that is not here returns -ENOSYS and is
// named once in the log.

#include "host.hpp"

#include <instantos/accounts.h>
#include <instantos/audio.h>
#include <zandex/process.h>
#include <zandex/pty.h>

#include <stdarg.h>
#include <stdlib.h>

namespace host {

SDL_Mutex* lock;
SDL_Condition* changed;

void log(const char* format, ...) {
    char text[512];
    va_list args;
    va_start(args, format);
    SDL_vsnprintf(text, sizeof(text), format, args);
    va_end(args);
    SDL_Log("[zandex] %s", text);
}

// ---- queues and surfaces --------------------------------------------------------

void queue_release(Queue* queue) {
    if (queue && --queue->references == 0) {
        SDL_free(queue);
    }
}

bool queue_push(Queue* queue, const std::IPCMessage& message) {
    if (queue->count == Queue::kCapacity) {
        return false;
    }
    queue->messages[(queue->first + queue->count) % Queue::kCapacity] = message;
    ++queue->count;
    SDL_BroadcastCondition(changed);
    return true;
}

void surface_release(Surface* surface) {
    if (surface && --surface->references == 0) {
        SDL_free(surface->pixels);
        SDL_free(surface);
    }
}

namespace {

// ---- handles --------------------------------------------------------------------

enum class Kind : std::uint8_t { Free, File, Text, Window, Surface, Queue, Service, Thread, Pipe, Socket, Process, Region };

struct Entry {
    Kind kind;
    int fd;                 // File
    std::uint32_t at;       // Text: how far it was read
    void* object;           // the rest; Text and Service: a static string
};

constexpr int kMaxHandles = 1024;
constexpr int kFirstHandle = 3;     // 0, 1 and 2 are the standard streams
Entry gHandles[kMaxHandles];

std::HandleType type_of(Kind kind) {
    switch (kind) {
    case Kind::Window: return std::HandleType::Window;
    case Kind::Surface: return std::HandleType::Surface;
    case Kind::Queue: return std::HandleType::EventQueue;
    case Kind::Service: return std::HandleType::Service;
    case Kind::Thread: return std::HandleType::Thread;
    case Kind::Pipe: return std::HandleType::Pipe;
    case Kind::Socket: return std::HandleType::Socket;
    case Kind::Process: return std::HandleType::Process;
    case Kind::Region: return std::HandleType::SharedMemory;
    default: return std::HandleType::None;   // files are small numbers
    }
}

// With the lock held, as everything here that takes or gives an Entry.
std::uint64_t add_handle(Kind kind, void* object, int fd = -1) {
    for (int slot = kFirstHandle; slot < kMaxHandles; ++slot) {
        if (gHandles[slot].kind == Kind::Free) {
            gHandles[slot] = { kind, fd, 0, object };
            return std::make_handle(type_of(kind), static_cast<std::uint64_t>(slot));
        }
    }
    return error(kTooManyFiles);
}

Entry* entry_of(std::uint64_t handle) {
    const std::uint64_t slot = handle & std::HANDLE_SLOT_MASK;
    if (slot < kFirstHandle || slot >= kMaxHandles || gHandles[slot].kind == Kind::Free ||
        handle != std::make_handle(type_of(gHandles[slot].kind), slot)) {
        return nullptr;
    }
    return &gHandles[slot];
}

template <typename T>
T* object_of(std::uint64_t handle, Kind kind) {
    const Entry* entry = entry_of(handle);
    return entry && entry->kind == kind ? static_cast<T*>(entry->object) : nullptr;
}

struct Locked {
    Locked() { SDL_LockMutex(lock); }
    ~Locked() { SDL_UnlockMutex(lock); }
    Locked(const Locked&) = delete;
    Locked& operator=(const Locked&) = delete;
};

// The file behind a handle (the standard streams too), or -1.
int fd_of(std::uint64_t handle) {
    if (handle < kFirstHandle) {
        return static_cast<int>(handle);
    }
    const Locked locked;
    const Entry* entry = entry_of(handle);
    return entry && entry->kind == Kind::File ? entry->fd : -1;
}

std::uint64_t close_handle(std::uint64_t handle) {
    Entry closed;
    {
        const Locked locked;
        Entry* entry = entry_of(handle);
        if (!entry) {
            return error(kBadHandle);
        }
        closed = *entry;
        *entry = {};
        if (closed.kind == Kind::Queue) {
            queue_release(static_cast<Queue*>(closed.object));
        } else if (closed.kind == Kind::Surface) {
            surface_release(static_cast<Surface*>(closed.object));
        } else if (closed.kind == Kind::Region) {
            region_release(static_cast<Region*>(closed.object));
        }
    }
    if (closed.kind == Kind::File) {
        return static_cast<std::uint64_t>(static_cast<std::int64_t>(file_close(closed.fd)));
    }
    if (closed.kind == Kind::Window) {
        window_destroy(static_cast<Window*>(closed.object));
    } else if (closed.kind == Kind::Thread) {
        SDL_DetachThread(static_cast<SDL_Thread*>(closed.object));
    } else if (closed.kind == Kind::Pipe) {
        pipe_close(static_cast<Pipe*>(closed.object));
    } else if (closed.kind == Kind::Socket) {
        socket_close(static_cast<Socket*>(closed.object));
    } else if (closed.kind == Kind::Process) {
        process_release(static_cast<Process*>(closed.object));
    }
    return 0;
}

// ---- files ----------------------------------------------------------------------

constexpr std::uint64_t result(std::int64_t value) {
    return static_cast<std::uint64_t>(value);
}

// The theme an account without a choice of its own has: this system's light
// or dark. It stands in for ~/.config/theme.json (ui/theme.cpp) while there
// is none.
const char* system_theme(const char* path) {
    char own[kMaxPath];
    const char* home = getenv("HOME");
    SDL_snprintf(own, sizeof(own), "%s/.config/theme.json", home ? home : "");
    if (SDL_strcmp(path, own) != 0) {
        return nullptr;
    }
    return system_prefers_dark() ? "{ \"mode\": \"dark\" }" : "{ \"mode\": \"light\" }";
}

std::uint64_t open_file(const char* path, std::uint64_t flags, std::uint64_t mode) {
    char native[kMaxPath];
    if (!path) {
        return error(kInvalid);
    }
    const int fd = resolve_path(path, native, sizeof(native)) ? file_open(native, flags, mode) : -kNoEntry;
    if (fd == -kNoEntry && (flags & 3) == 0) {
        if (const char* text = system_theme(path)) {
            const Locked locked;
            return add_handle(Kind::Text, const_cast<char*>(text));
        }
    }
    if (fd < 0) {
        return result(fd);
    }
    std::uint64_t handle;
    {
        const Locked locked;
        handle = add_handle(Kind::File, nullptr, fd);
    }
    if (std::syscall_failed(handle)) {
        file_close(fd);
    }
    return handle;
}

// A pipe or socket for one call, which may take long: another thread can
// close its handle meanwhile.
struct Used {
    Pipe* pipe = nullptr;
    Socket* socket = nullptr;

    explicit Used(std::uint64_t handle) {
        const Locked locked;
        pipe = object_of<Pipe>(handle, Kind::Pipe);
        socket = object_of<Socket>(handle, Kind::Socket);
        if (pipe) {
            pipe_retain(pipe);
        } else if (socket) {
            socket_retain(socket);
        }
    }
    ~Used() {
        if (pipe) {
            pipe_release(pipe);
        } else if (socket) {
            socket_release(socket);
        }
    }
    Used(const Used&) = delete;
    Used& operator=(const Used&) = delete;
};

std::uint64_t write_handle(std::uint64_t handle, const void* buffer, std::uint64_t count) {
    const int fd = fd_of(handle);
    if (fd >= 0) {
        return result(file_write(fd, buffer, count));
    }
    const Used used(handle);
    if (used.pipe && used.pipe->out != kNoNative) {
        // All of it, as a pipe takes it on Zandex.
        std::uint64_t done = 0;
        while (done < count) {
            const std::int64_t put = native_write(used.pipe, static_cast<const char*>(buffer) + done, count - done);
            if (put <= 0) {
                return done > 0 ? done : result(put);
            }
            done += static_cast<std::uint64_t>(put);
        }
        return done;
    }
    return used.socket ? result(socket_call(std::Syscall::Send, used.socket, reinterpret_cast<std::uint64_t>(buffer),
                                            count, 0, 0))
                       : error(kBadHandle);
}

std::uint64_t read_handle(std::uint64_t handle, void* buffer, std::uint64_t count) {
    {
        const Locked locked;
        Entry* entry = handle < kFirstHandle ? nullptr : entry_of(handle);
        if (entry && entry->kind == Kind::Text) {
            const char* rest = static_cast<const char*>(entry->object) + entry->at;
            const std::uint64_t left = SDL_strlen(rest);
            const std::uint64_t n = count < left ? count : left;
            SDL_memcpy(buffer, rest, n);
            entry->at += static_cast<std::uint32_t>(n);
            return n;
        }
    }
    const int fd = fd_of(handle);
    if (fd >= 0) {
        return result(file_read(fd, buffer, count));
    }
    const Used used(handle);
    return used.pipe     ? result(pipe_read(used.pipe, buffer, count))
           : used.socket ? result(socket_call(std::Syscall::Recv, used.socket, reinterpret_cast<std::uint64_t>(buffer),
                                              count, 0, 0))
                         : error(kBadHandle);
}

std::uint64_t stat_path(const char* path, std::Stat* out) {
    char native[kMaxPath];
    if (!path || !out) {
        return error(kInvalid);
    }
    if (virtual_directory(path)) {
        *out = {};
        out->st_mode = 0040555;
        out->st_nlink = 1;
        return 0;
    }
    const int status = resolve_path(path, native, sizeof(native)) ? file_stat(native, out) : -kNoEntry;
    if (status == -kNoEntry) {
        if (const char* text = system_theme(path)) {
            *out = {};
            out->st_mode = 0100444;
            out->st_size = SDL_strlen(text);
            return 0;
        }
    }
    return result(status);
}

std::uint64_t read_directory(const char* path, std::DirEntry* entries, std::uint64_t count) {
    char native[kMaxPath];
    if (!path || !entries) {
        return error(kInvalid);
    }
    if (virtual_directory(path)) {
        return result(virtual_readdir(path, entries, count));
    }
    return resolve_path(path, native, sizeof(native)) ? result(path_readdir(native, entries, count)) : error(kNoEntry);
}

// One call on one path.
template <typename Call>
std::uint64_t on_path(const char* path, Call call) {
    char native[kMaxPath];
    if (!path) {
        return error(kInvalid);
    }
    return resolve_path(path, native, sizeof(native)) ? result(call(native)) : error(kNoEntry);
}

std::uint64_t rename_path(const char* from, const char* to) {
    char target[kMaxPath];
    if (!to || !resolve_path(to, target, sizeof(target))) {
        return error(to ? kNoEntry : kInvalid);
    }
    return on_path(from, [&](const char* source) { return path_rename(source, target); });
}

// ---- waiting ----------------------------------------------------------------------

// What is left until `deadline` (ms since the start), for a condition wait.
std::int32_t wait_ms(std::uint64_t deadline) {
    const std::uint64_t now = SDL_GetTicks();
    const std::uint64_t left = deadline > now ? deadline - now : 0;
    return left > 0x7FFFFFFF ? 0x7FFFFFFF : static_cast<std::int32_t>(left);
}

// A process that has ended: no bit of poll's, for zdex_object_wait_* alone.
constexpr int kPollEnded = 0x4000;

// Which of `events` (and of what is told unasked) a handle has now; a socket
// is asked itself. With the lock held.
int ready_events(const Entry* entry, int events) {
    switch (entry->kind) {
    case Kind::Queue:
        return static_cast<const Queue*>(entry->object)->count > 0 ? events & kPollIn : 0;
    case Kind::File:
    case Kind::Text:
        return events & (kPollIn | kPollOut);
    case Kind::Pipe: {
        Pipe* pipe = static_cast<Pipe*>(entry->object);
        int ready = pipe->out != kNoNative ? events & kPollOut : 0;
        if (pipe->in != kNoNative && pipe_start(pipe)) {
            ready |= pipe->count > 0 ? events & kPollIn : pipe->ended ? kPollHangUp | (events & kPollIn) : 0;
        }
        return ready;
    }
    case Kind::Socket:
        return socket_ready(static_cast<Socket*>(entry->object), events);
    case Kind::Process:
        return static_cast<const Process*>(entry->object)->ended ? events & kPollEnded : 0;
    default:
        return 0;
    }
}

std::uint64_t poll_handles(std::PollFD* fds, std::uint64_t count, std::uint64_t timeout) {
    constexpr std::uint64_t kMost = 1024;
    if ((!fds && count > 0) || count > kMost) {
        return error(kInvalid);
    }
    const std::uint64_t now = SDL_GetTicks();
    const std::uint64_t deadline = timeout > ~0ull - now ? ~0ull : now + timeout;
    SocketWatch* watches = nullptr;
    const Locked locked;
    for (;;) {
        std::uint64_t ready = 0;
        std::uint64_t sockets = 0;
        for (std::uint64_t i = 0; i < count; ++i) {
            fds[i].revents = 0;
            if (fds[i].fd < 0) {
                continue;   // left out, as in poll(2)
            }
            const Entry* entry = entry_of(static_cast<std::uint64_t>(fds[i].fd));
            fds[i].revents = static_cast<std::int16_t>(entry ? ready_events(entry, fds[i].events) : kPollInvalid);
            ready += fds[i].revents != 0 ? 1 : 0;
            sockets += entry && entry->kind == Kind::Socket ? 1 : 0;
        }
        if (ready > 0 || SDL_GetTicks() >= deadline) {
            SDL_free(watches);
            return ready;
        }
        if (sockets > 0 && !watches) {
            watches = static_cast<SocketWatch*>(SDL_calloc(count, sizeof(SocketWatch)));
            if (!watches) {
                return error(kNoMemory);
            }
        }
        std::uint64_t watched = 0;
        for (std::uint64_t i = 0; sockets > 0 && i < count; ++i) {
            const Entry* entry = fds[i].fd < 0 ? nullptr : entry_of(static_cast<std::uint64_t>(fds[i].fd));
            if (entry && entry->kind == Kind::Socket) {
                Socket* socket = static_cast<Socket*>(entry->object);
                socket_retain(socket);
                socket_watch(&watches[watched++], socket, fds[i].events);
            }
        }
        SDL_WaitConditionTimeout(changed, lock, deadline == ~0ull ? -1 : wait_ms(deadline));
        while (watched > 0) {
            Socket* socket = watches[--watched].socket;
            socket_unwatch(&watches[watched]);
            socket_release(socket);     // the lock may be taken twice
        }
    }
}

std::uint64_t receive(std::uint64_t handle, std::IPCMessage* message, bool wait) {
    const Locked locked;
    for (;;) {
        Queue* queue = object_of<Queue>(handle, Kind::Queue);
        if (!queue || !message) {
            return error(kBadHandle);
        }
        if (queue->count > 0) {
            *message = queue->messages[queue->first];
            queue->first = (queue->first + 1) % Queue::kCapacity;
            --queue->count;
            return 0;
        }
        if (!wait) {
            return ~0ull;
        }
        SDL_WaitCondition(changed, lock);
    }
}

SDL_Mutex* gFutexLock;
SDL_Condition* gFutexWoken;

std::uint64_t futex_wait(const volatile int* word, int expected, std::uint64_t timeoutNs) {
    SDL_LockMutex(gFutexLock);
    std::uint64_t status = 0;
    if (__atomic_load_n(word, __ATOMIC_SEQ_CST) != expected) {
        status = error(kAgain);
    } else {
        const std::uint64_t ms = timeoutNs / 1000000 + (timeoutNs % 1000000 != 0 ? 1 : 0);
        const std::int32_t wait = timeoutNs == ~0ull ? -1 : ms > 0x7FFFFFFF ? 0x7FFFFFFF : static_cast<std::int32_t>(ms);
        if (!SDL_WaitConditionTimeout(gFutexWoken, gFutexLock, wait)) {
            status = error(kTimedOut);
        }
    }
    SDL_UnlockMutex(gFutexLock);
    return status;
}

// Wakes everyone: a waiter looks at its word again, as it must anyway.
std::uint64_t futex_wake(std::uint64_t count) {
    SDL_LockMutex(gFutexLock);
    SDL_BroadcastCondition(gFutexWoken);
    SDL_UnlockMutex(gFutexLock);
    return count;
}

// ---- threads ------------------------------------------------------------------------

struct ThreadStart {
    void (*entry)(void*);
    void* argument;
};

int SDLCALL run_thread(void* raw) {
    const ThreadStart start = *static_cast<ThreadStart*>(raw);
    SDL_free(raw);
    start.entry(start.argument);
    return 0;
}

std::uint64_t create_thread(std::uint64_t entry, std::uint64_t argument, std::uint64_t stack) {
    ThreadStart* start = static_cast<ThreadStart*>(SDL_malloc(sizeof(ThreadStart)));
    if (!start) {
        return ~0ull;
    }
    *start = { reinterpret_cast<void (*)(void*)>(entry), reinterpret_cast<void*>(argument) };
    const SDL_PropertiesID properties = SDL_CreateProperties();
    SDL_SetPointerProperty(properties, SDL_PROP_THREAD_CREATE_ENTRY_FUNCTION_POINTER,
                           reinterpret_cast<void*>(&run_thread));
    SDL_SetPointerProperty(properties, SDL_PROP_THREAD_CREATE_USERDATA_POINTER, start);
    SDL_SetStringProperty(properties, SDL_PROP_THREAD_CREATE_NAME_STRING, "zandex");
    SDL_SetNumberProperty(properties, SDL_PROP_THREAD_CREATE_STACKSIZE_NUMBER, static_cast<Sint64>(stack));
    SDL_Thread* thread = SDL_CreateThreadWithProperties(properties);
    SDL_DestroyProperties(properties);
    if (!thread) {
        SDL_free(start);
        return ~0ull;
    }
    const Locked locked;
    return add_handle(Kind::Thread, thread);
}

std::uint64_t join_thread(std::uint64_t handle, int* status) {
    SDL_Thread* thread = nullptr;
    {
        const Locked locked;
        thread = object_of<SDL_Thread>(handle, Kind::Thread);
        if (!thread) {
            return ~0ull;
        }
        *entry_of(handle) = {};
    }
    SDL_WaitThread(thread, status);
    return 0;
}

// ---- windows ------------------------------------------------------------------------

std::uint64_t create_window(std::uint64_t width, std::uint64_t height) {
    if (width == 0 || height == 0 || width > 8192 || height > 8192) {
        return error(kInvalid);
    }
    Window* window = window_create(static_cast<int>(width), static_cast<int>(height));
    if (!window) {
        return error(kIo);
    }
    std::uint64_t handle;
    {
        const Locked locked;
        handle = add_handle(Kind::Window, window);
    }
    if (std::syscall_failed(handle)) {
        window_destroy(window);
    }
    return handle;
}

std::uint64_t create_surface(std::uint64_t width, std::uint64_t height) {
    if (width == 0 || height == 0 || width > 16384 || height > 16384) {
        return error(kInvalid);
    }
    Surface* surface = static_cast<Surface*>(SDL_calloc(1, sizeof(Surface)));
    std::uint32_t* pixels = static_cast<std::uint32_t*>(SDL_calloc(width * height, sizeof(std::uint32_t)));
    if (!surface || !pixels) {
        SDL_free(surface);
        SDL_free(pixels);
        return error(kNoMemory);
    }
    *surface = { 1, static_cast<int>(width), static_cast<int>(height), pixels };
    const Locked locked;
    const std::uint64_t handle = add_handle(Kind::Surface, surface);
    if (std::syscall_failed(handle)) {
        surface_release(surface);
    }
    return handle;
}

std::uint64_t create_queue() {
    Queue* queue = static_cast<Queue*>(SDL_calloc(1, sizeof(Queue)));
    if (!queue) {
        return error(kNoMemory);
    }
    queue->references = 1;
    const Locked locked;
    const std::uint64_t handle = add_handle(Kind::Queue, queue);
    if (std::syscall_failed(handle)) {
        queue_release(queue);
    }
    return handle;
}

std::uint64_t event_queue_of(std::uint64_t handle) {
    const Locked locked;
    Window* window = object_of<Window>(handle, Kind::Window);
    if (!window) {
        return error(kBadHandle);
    }
    Queue* queue = window_queue(window);
    const std::uint64_t made = add_handle(Kind::Queue, queue);
    if (!std::syscall_failed(made)) {
        ++queue->references;
    }
    return made;
}

Window* window_of(std::uint64_t handle) {
    const Locked locked;
    return object_of<Window>(handle, Kind::Window);
}

std::uint64_t connect_service(const char* name) {
    static const char* const kServices[] = { "graphics.compositor", "settings-manager", IA_SERVICE };
    for (const char* service : kServices) {
        if (name && SDL_strcmp(name, service) == 0) {
            const Locked locked;
            return add_handle(Kind::Service, const_cast<char*>(service));
        }
    }
    return error(kNoEntry);
}

std::uint64_t request(std::uint64_t handle, const std::IPCMessage* message, void* response, std::uint64_t capacity,
                      std::uint64_t* size) {
    const char* service = nullptr;
    {
        const Locked locked;
        service = object_of<const char>(handle, Kind::Service);
    }
    if (!service) {
        return error(kBadHandle);
    }
    return SDL_strcmp(service, "settings-manager") == 0 ? settings_request(message, response, capacity, size)
           : SDL_strcmp(service, IA_SERVICE) == 0       ? audio_request(message, response, capacity, size)
                                                        : error(kNoSyscall);
}

// ---- programs ---------------------------------------------------------------------

// What Spawn has started and Wait has not told of.
constexpr int kMaxChildren = 256;
Process* gChildren[kMaxChildren];

// A handle's part as a new program's stream; false if it cannot be one.
bool stream_of(std::uint64_t handle, Stdio* out) {
    const Entry* entry = handle < kFirstHandle ? nullptr : entry_of(handle);
    out->pipe = entry && entry->kind == Kind::Pipe ? static_cast<Pipe*>(entry->object) : nullptr;
    out->fd = entry && entry->kind == Kind::File ? entry->fd : handle < kFirstHandle ? static_cast<int>(handle) : -1;
    return out->pipe || out->fd >= 0;
}

std::uint64_t spawn(const char* path, const char* const* argv, const char* const* envp) {
    const Launch launch = { path, argv, envp, nullptr, { { nullptr, -1 }, { nullptr, -1 }, { nullptr, -1 } } };
    Process* process = nullptr;
    const int status = process_start(launch, &process);
    if (status < 0) {
        return result(status);
    }
    const std::uint64_t pid = process->pid;
    const Locked locked;
    int slot = 0;
    // Programs nobody waits for (the apps Files opens) make room once ended.
    while (slot < kMaxChildren && gChildren[slot]) {
        ++slot;
    }
    for (int i = 0; slot == kMaxChildren && i < kMaxChildren; ++i) {
        if (gChildren[i]->ended) {
            process_release(gChildren[i]);
            slot = i;
        }
    }
    if (slot < kMaxChildren) {
        gChildren[slot] = process;
    } else {
        process_release(process);
    }
    return pid;
}

// The child `pid` (or any, for -1) once it has ended: its id and status.
std::uint64_t wait_child(std::int64_t pid, int* status, std::uint64_t options) {
    constexpr std::uint64_t kNoHang = 1;
    if (pid < -1 || pid == 0 || (options & ~kNoHang) != 0) {
        return error(kInvalid);
    }
    const Locked locked;
    for (;;) {
        bool any = false;
        for (Process*& child : gChildren) {
            if (!child || (pid != -1 && child->pid != static_cast<std::uint64_t>(pid))) {
                continue;
            }
            any = true;
            if (child->ended) {
                const std::uint64_t id = child->pid;
                if (status) {
                    *status = child->signal ? child->signal : (child->exitCode & 0xFF) << 8;
                }
                process_release(child);
                child = nullptr;
                return id;
            }
        }
        if (!any || options != 0) {
            return any ? 0 : error(kNoChild);
        }
        SDL_WaitCondition(changed, lock);
    }
}

// Ends a child of this program, whichever way it was started.
std::uint64_t end_child(std::uint64_t pid, std::uint64_t signal) {
    const Locked locked;
    Process* found = nullptr;
    for (Process* child : gChildren) {
        found = child && child->pid == pid ? child : found;
    }
    for (const Entry& entry : gHandles) {
        found = entry.kind == Kind::Process && static_cast<Process*>(entry.object)->pid == pid
                    ? static_cast<Process*>(entry.object)
                    : found;
    }
    if (!found) {
        return error(kNoProcess);
    }
    if (signal != 0 && !found->ended) {
        found->killed = true;
        native_kill(found);
    }
    return 0;
}

std::uint64_t spawn_native(const zdex_spawn_args* args) {
    if (!args || !args->path || args->handle_count > 16 || (args->handle_count > 0 && !args->handles)) {
        return error(kInvalid);
    }
    Launch launch = { args->path, args->argv, args->envp, args->cwd, { { nullptr, -1 }, { nullptr, -1 }, { nullptr, -1 } } };
    {
        const Locked locked;
        for (std::uint32_t i = 0; i < args->handle_count; ++i) {
            const zdex_startup_handle& given = args->handles[i];
            // Other roles are Zandex's own: no program here takes them.
            if (given.role < ZDEX_ROLE_STDIN || given.role > ZDEX_ROLE_STDERR ||
                !stream_of(given.handle, &launch.stdio[given.role - ZDEX_ROLE_STDIN])) {
                return error(kInvalid);
            }
        }
    }
    Process* process = nullptr;
    const int status = process_start(launch, &process);
    if (status < 0) {
        return result(status);
    }
    std::uint64_t handle;
    {
        const Locked locked;
        handle = add_handle(Kind::Process, process);
    }
    // They have moved to the program; one may have been given three times.
    for (std::uint32_t i = 0; i < args->handle_count; ++i) {
        close_handle(args->handles[i].handle);
    }
    if (std::syscall_failed(handle)) {
        process_release(process);
    }
    return handle;
}

std::uint64_t process_info(std::uint64_t handle, zdex_process_info* out) {
    const Locked locked;
    const Process* process = object_of<Process>(handle, Kind::Process);
    if (!process || !out) {
        return error(process ? kInvalid : kBadHandle);
    }
    *out = { process->pid, process->ended ? 1u : 0u, process->exitCode, process->signal };
    return 0;
}

std::uint64_t open_process(std::uint64_t pid) {
    const Locked locked;
    for (Process* child : gChildren) {
        if (child && child->pid == pid && !child->ended) {
            const std::uint64_t handle = add_handle(Kind::Process, child);
            child->references += std::syscall_failed(handle) ? 0 : 1;
            return handle;
        }
    }
    return error(kNoProcess);
}

// Two ends as handles, or none.
std::uint64_t add_pair(Pipe* first, Pipe* second, std::uint64_t* out) {
    std::uint64_t handles[2];
    {
        const Locked locked;
        handles[0] = add_handle(Kind::Pipe, first);
        handles[1] = add_handle(Kind::Pipe, second);
    }
    if (std::syscall_failed(handles[1])) {
        if (std::syscall_failed(handles[0])) {
            pipe_close(first);
        } else {
            close_handle(handles[0]);
        }
        pipe_close(second);
        return handles[1];
    }
    out[0] = handles[0];
    out[1] = handles[1];
    return 0;
}

std::uint64_t create_pipe(std::uint64_t* out) {
    Native in = kNoNative;
    Native to = kNoNative;
    if (!out) {
        return error(kInvalid);
    }
    const int status = native_pipe(&in, &to);
    if (status < 0) {
        return result(status);
    }
    Pipe* reads = pipe_new(in, kNoNative);
    Pipe* writes = pipe_new(kNoNative, to);
    if (!reads || !writes) {
        return error(kNoMemory);
    }
    return add_pair(reads, writes, out);
}

std::uint64_t create_terminal(std::uint64_t* out) {
    Pipe* master = nullptr;
    Pipe* slave = nullptr;
    if (!out) {
        return error(kInvalid);
    }
    const int status = native_terminal(&master, &slave);
    return status < 0 ? result(status) : add_pair(master, slave, out);
}

std::uint64_t control_terminal(std::uint64_t handle, std::uint64_t op, std::uint64_t a, std::uint64_t b) {
    const Used used(handle);
    if (!used.pipe || used.pipe->in == kNoNative) {
        return error(kBadHandle);
    }
    switch (op) {
    case 1:     // size
        return a == 0 || b == 0 || a > 32767 || b > 32767
                   ? error(kInvalid)
                   : result(native_terminal_size(used.pipe, static_cast<int>(a), static_cast<int>(b)));
    case 2:     // foreground: whoever got the slave is, from its start
        return 0;
    case 3:
        native_hang_up(used.pipe);
        return 0;
    default:
        return error(kNoSyscall);
    }
}

// ---- signals of objects (<zandex/wait.h>) --------------------------------------------

int events_of_signals(std::uint32_t signals) {
    return ((signals & ZDEX_SIGNAL_READABLE) ? kPollIn : 0) | ((signals & ZDEX_SIGNAL_WRITABLE) ? kPollOut : 0) |
           ((signals & ZDEX_SIGNAL_TERMINATED) ? kPollEnded : 0);
}

std::uint32_t signals_of_events(int events) {
    return ((events & kPollIn) ? ZDEX_SIGNAL_READABLE : 0) | ((events & kPollOut) ? ZDEX_SIGNAL_WRITABLE : 0) |
           ((events & kPollHangUp) ? ZDEX_SIGNAL_PEER_CLOSED : 0) | ((events & kPollError) ? ZDEX_SIGNAL_ERROR : 0) |
           ((events & kPollEnded) ? ZDEX_SIGNAL_TERMINATED : 0);
}

std::uint64_t wait_signals(zdex_wait_item* items, std::uint64_t count, std::uint64_t deadline) {
    constexpr std::uint64_t kMost = 64;
    std::PollFD fds[kMost];
    if (!items || count == 0 || count > kMost) {
        return error(kInvalid);
    }
    for (std::uint64_t i = 0; i < count; ++i) {
        fds[i] = { static_cast<std::int64_t>(items[i].handle),
                   static_cast<std::int16_t>(events_of_signals(items[i].wait_for)), 0 };
    }
    const std::uint64_t now = SDL_GetTicksNS();
    const std::uint64_t timeout = deadline == ZDEX_TIME_INFINITE ? ~0ull
                                  : deadline > now               ? (deadline - now + 999999) / 1000000
                                                                 : 0;
    const std::uint64_t ready = poll_handles(fds, count, timeout);
    if (std::syscall_failed(ready)) {
        return ready;
    }
    for (std::uint64_t i = 0; i < count; ++i) {
        if ((fds[i].revents & kPollInvalid) != 0) {
            return error(kBadHandle);
        }
        items[i].pending = signals_of_events(fds[i].revents);
    }
    return ready > 0 ? 0 : error(kTimedOut);
}

// ---- sockets ------------------------------------------------------------------------

std::uint64_t add_socket(std::int64_t status, Socket* socket) {
    if (status < 0) {
        return result(status);
    }
    std::uint64_t handle;
    {
        const Locked locked;
        handle = add_handle(Kind::Socket, socket);
    }
    if (std::syscall_failed(handle)) {
        socket_close(socket);
    }
    return handle;
}

std::uint64_t accept_socket(std::uint64_t handle, void* address, std::uint32_t* length) {
    const Used used(handle);
    Socket* made = nullptr;
    if (!used.socket) {
        return error(kBadHandle);
    }
    const std::int64_t status = socket_accept(used.socket, address, length, &made);
    return add_socket(status, made);
}

// ---- accounts ------------------------------------------------------------------------

constexpr std::uint32_t kUserId = 1000;

// One account: whoever runs the program.
std::uint64_t accounts(std::uint64_t op, std::uint64_t a, std::uint64_t b) {
    if (op == AC__LIST) {
        ac_account* out = reinterpret_cast<ac_account*>(a);
        if (out && b > 0) {
            *out = {};
            out->uid = kUserId;
            out->gid = kUserId;
            user_name(out->display_name, sizeof(out->display_name));
            // Sign-in names are a-z, 0-9, '-' and '_', starting with a letter.
            std::size_t n = 0;
            for (const char* c = out->display_name; *c && n + 1 < sizeof(out->name); ++c) {
                const char low = *c >= 'A' && *c <= 'Z' ? static_cast<char>(*c - 'A' + 'a') : *c;
                const bool letter = low >= 'a' && low <= 'z';
                if (letter || (n > 0 && ((low >= '0' && low <= '9') || low == '-' || low == '_'))) {
                    out->name[n++] = low;
                }
            }
            if (n == 0) {
                SDL_strlcpy(out->name, "user", sizeof(out->name));
            }
            const char* home = getenv("HOME");
            SDL_strlcpy(out->home, home ? home : "/", sizeof(out->home));
        }
        return 1;
    }
    if (op == AC__STATUS) {
        ac_status_info* out = reinterpret_cast<ac_status_info*>(a);
        if (!out) {
            return error(kInvalid);
        }
        *out = {};
        out->flags = AC_PERSISTENT;
        out->count = 1;
        return 0;
    }
    return error(kPerm);   // the accounts are this system's to change
}

std::uint64_t unix_time_ns() {
    SDL_Time now = 0;
    SDL_GetCurrentTime(&now);
    return static_cast<std::uint64_t>(now);
}

std::uint64_t missing(std::uint64_t number) {
    static SDL_AtomicInt told[1100];    // the native calls start at 1024
    if (number < 1100 && SDL_AddAtomicInt(&told[number], 1) == 0) {
        log("system call %llu is not available on this system", static_cast<unsigned long long>(number));
    }
    return error(kNoSyscall);
}

}  // namespace

std::uint64_t region_handle(Region* region) {
    const Locked locked;
    const std::uint64_t handle = add_handle(Kind::Region, region);
    region->references += std::syscall_failed(handle) ? 0 : 1;
    return handle;
}

void region_release(Region* region) {
    if (--region->references == 0) {
        SDL_aligned_free(region->memory);
        SDL_free(region);
    }
}

void futex_changed() {
    futex_wake(1);
}

void kernel_start() {
    lock = SDL_CreateMutex();
    changed = SDL_CreateCondition();
    gFutexLock = SDL_CreateMutex();
    gFutexWoken = SDL_CreateCondition();
}

}  // namespace host

extern "C" std::uint64_t _syscall_impl(std::uint64_t number, std::uint64_t a, std::uint64_t b, std::uint64_t c,
                                       std::uint64_t d, std::uint64_t e) {
    using namespace host;
    using Call = std::Syscall;
    const auto text = [](std::uint64_t value) { return reinterpret_cast<const char*>(value); };

    switch (static_cast<Call>(number)) {
    // Files
    case Call::Open:
        return open_file(text(a), b, c);
    case Call::Close:
        return close_handle(a);
    case Call::Read:
        return read_handle(a, reinterpret_cast<void*>(b), c);
    case Call::Write:
        return write_handle(a, reinterpret_cast<const void*>(b), c);
    case Call::Seek: {
        const int fd = fd_of(a);
        return fd < 0 ? error(kBadHandle)
                      : result(file_seek(fd, static_cast<std::int64_t>(b), static_cast<int>(c)));
    }
    case Call::Fstat: {
        const int fd = fd_of(a);
        return fd < 0 ? error(kBadHandle) : result(file_fstat(fd, reinterpret_cast<std::Stat*>(b)));
    }
    case Call::Stat:
        return stat_path(text(a), reinterpret_cast<std::Stat*>(b));
    case Call::Readdir:
        return read_directory(text(a), reinterpret_cast<std::DirEntry*>(b), c);
    case Call::Mkdir:
        return on_path(text(a), [&](const char* path) { return path_mkdir(path, b); });
    case Call::Rmdir:
        return on_path(text(a), path_rmdir);
    case Call::Unlink:
        return on_path(text(a), path_unlink);
    case Call::Rename:
        return rename_path(text(a), text(b));
    case Call::MmapFile:
        return error(kNoSyscall);   // the font loader then reads the file

    // Waiting and queues
    case Call::Poll:
        return poll_handles(reinterpret_cast<std::PollFD*>(a), b, c);
    case Call::QueueCreate:
        return create_queue();
    case Call::QueueReceive:
        return receive(a, reinterpret_cast<std::IPCMessage*>(b), c != 0);
    case Call::QueueSend: {
        const Locked locked;
        Queue* queue = object_of<Queue>(a, Kind::Queue);
        if (!queue || !b) {
            return error(kBadHandle);
        }
        return queue_push(queue, *reinterpret_cast<const std::IPCMessage*>(b)) ? 0 : error(kAgain);
    }
    case Call::QueueRequest:
        return request(a, reinterpret_cast<const std::IPCMessage*>(b), reinterpret_cast<void*>(c), d,
                       reinterpret_cast<std::uint64_t*>(e));
    case Call::ServiceConnect:
        return connect_service(text(a));
    case Call::FutexWait:
        return futex_wait(reinterpret_cast<const volatile int*>(a), static_cast<int>(b), c);
    case Call::FutexWake:
        return futex_wake(b);

    // Windows and surfaces
    case Call::CompositorCreateWindow:
        return create_window(b, c);
    case Call::WindowEventQueue:
        return event_queue_of(a);
    case Call::WindowSetTitle: {
        Window* window = window_of(a);
        if (!window) {
            return error(kBadHandle);
        }
        window_title(window, text(b));
        return 0;
    }
    case Call::WindowControl: {
        Window* window = window_of(a);
        return window ? window_control(window, static_cast<std::WindowControlAction>(b), c, static_cast<int>(d),
                                       static_cast<int>(e))
                      : error(kBadHandle);
    }
    case Call::WindowPostEvent:
        return b && window_post(a, *reinterpret_cast<const std::Event*>(b)) ? 0 : error(kInvalid);
    case Call::WindowAttachSurface: {
        const Locked locked;
        Window* window = object_of<Window>(a, Kind::Window);
        Surface* surface = object_of<Surface>(b, Kind::Surface);
        if (!window || !surface) {
            return error(kBadHandle);
        }
        window_attach(window, surface);
        return 0;
    }
    case Call::SurfaceCreate:
        return create_surface(a, b);
    case Call::SurfaceMap:
    case Call::SharedMap: {
        if (a == std::make_handle(std::HandleType::SharedMemory, 0)) {
            return reinterpret_cast<std::uint64_t>(settings_region());
        }
        const Locked locked;
        if (const Region* region = object_of<Region>(a, Kind::Region)) {
            return reinterpret_cast<std::uint64_t>(region->memory);
        }
        const Surface* surface = object_of<Surface>(a, Kind::Surface);
        return surface ? reinterpret_cast<std::uint64_t>(surface->pixels) : error(kBadHandle);
    }
    case Call::SharedFree:
        return close_handle(a);
    case Call::SurfaceCommit: {
        bool visible = false;
        {
            const Locked locked;
            Surface* surface = object_of<Surface>(a, Kind::Surface);
            if (!surface) {
                return error(kBadHandle);
            }
            visible = surface_committed(surface, static_cast<int>(b), static_cast<int>(c), static_cast<int>(d >> 32),
                                        static_cast<int>(d & 0xFFFFFFFFull));
        }
        if (visible) {
            frames_ready();
        }
        return 0;
    }
    case Call::Clipboard:
        return clipboard(a, b, c, d, e);

    // Sound
    case Call::Audio:
        return audio_device(a, b, reinterpret_cast<void*>(c));

    // Sockets
    case Call::Socket: {
        Socket* made = nullptr;
        const std::int64_t status = socket_create(a, b, c, &made);
        return add_socket(status, made);
    }
    case Call::Accept:
        return accept_socket(a, reinterpret_cast<void*>(b), reinterpret_cast<std::uint32_t*>(c));
    case Call::Bind:
    case Call::Connect:
    case Call::Listen:
    case Call::Send:
    case Call::SendTo:
    case Call::Recv:
    case Call::RecvFrom:
    case Call::Shutdown:
    case Call::GetSockOpt:
    case Call::SetSockOpt:
    case Call::GetSockName:
    case Call::GetPeerName:
    case Call::Fcntl: {
        const Used used(a);
        return used.socket ? result(socket_call(static_cast<Call>(number), used.socket, b, c, d, e))
               : static_cast<Call>(number) == Call::Fcntl ? missing(number)
                                                           : error(kBadHandle);
    }

    // Time
    case Call::GetTime:
        return SDL_GetTicks();
    case Call::GetTimeNs:
        return SDL_GetTicksNS();
    case Call::GetUnixTime:
        return unix_time_ns() / 1000000000ull;
    case Call::GetUnixTimeNs:
        return unix_time_ns();
    case Call::Sleep:
        SDL_Delay(static_cast<Uint32>(a));
        return 0;
    case Call::SleepNs:
        SDL_DelayNS(a);
        return 0;
    case Call::Yield:
        SDL_Delay(0);
        return 0;

    // Other programs
    case Call::Spawn:
        return spawn(text(a), reinterpret_cast<const char* const*>(b), reinterpret_cast<const char* const*>(c));
    case Call::Wait:
        return wait_child(static_cast<std::int64_t>(a), reinterpret_cast<int*>(b), c);
    case Call::Kill:
        return end_child(a, b);
    case Call::Pipe:
    case Call::Pipe2:
        return create_pipe(reinterpret_cast<std::uint64_t*>(a));

    // The program and its account
    case Call::Exit:
        quit(static_cast<int>(a));
    case Call::GetPID:
    case Call::GetTgid:
        return process_id();
    case Call::GetUID:
    case Call::GetGID:
        return kUserId;
    case Call::Accounts:
        return accounts(a, b, c);
    case Call::ThreadCreate:
        return create_thread(a, b, c);
    case Call::ThreadExit:
        thread_end();
    case Call::ThreadJoin:
        return join_thread(a, reinterpret_cast<int*>(b));
    case Call::SerialWrite:
        SDL_Log("%.*s", static_cast<int>(b > 0 && text(a)[b - 1] == '\n' ? b - 1 : b), text(a));
        return b;
    default:
        break;
    }

    // The native calls (<zandex/abi.h>)
    switch (number) {
    case ZDEX__SYS_PROCESS_SPAWN:
        return spawn_native(reinterpret_cast<const zdex_spawn_args*>(a));
    case ZDEX__SYS_PROCESS_INFO:
        return process_info(a, reinterpret_cast<zdex_process_info*>(b));
    case ZDEX__SYS_PROCESS_OPEN:
        return open_process(a);
    case ZDEX__SYS_TASK_KILL: {
        zdex_process_info info = {};
        const std::uint64_t status = process_info(a, &info);
        return std::syscall_failed(status) ? status : end_child(info.pid, std::SIGKILL);
    }
    case ZDEX__SYS_PTY_CREATE:
        return create_terminal(reinterpret_cast<std::uint64_t*>(a));
    case ZDEX__SYS_PTY_CONTROL:
        return control_terminal(a, b, c, d);
    case ZDEX__SYS_OBJECT_WAIT_ONE: {
        zdex_wait_item item = { a, static_cast<std::uint32_t>(b), 0 };
        const std::uint64_t status = wait_signals(&item, 1, c);
        if (d) {
            *reinterpret_cast<std::uint32_t*>(d) = item.pending;
        }
        return status;
    }
    case ZDEX__SYS_OBJECT_WAIT_MANY:
        return wait_signals(reinterpret_cast<zdex_wait_item*>(a), b, c);
    case ZDEX__SYS_CLOCK_MONOTONIC:
        return SDL_GetTicksNS();
    default:
        return missing(number);
    }
}
