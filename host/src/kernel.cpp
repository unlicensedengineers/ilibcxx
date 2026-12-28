// _syscall_impl on another system: the calls of <syscall.hpp> that the UI
// library and the desktop's apps make, with the numbers, structures and
// results they have on Zandex. A call that is not here returns -ENOSYS and is
// named once in the log.

#include "host.hpp"

#include <instantos/accounts.h>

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

enum class Kind : std::uint8_t { Free, File, Text, Window, Surface, Queue, Service, Thread };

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
        }
    }
    if (closed.kind == Kind::File) {
        return static_cast<std::uint64_t>(static_cast<std::int64_t>(file_close(closed.fd)));
    }
    if (closed.kind == Kind::Window) {
        window_destroy(static_cast<Window*>(closed.object));
    } else if (closed.kind == Kind::Thread) {
        SDL_DetachThread(static_cast<SDL_Thread*>(closed.object));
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
    return fd < 0 ? error(kBadHandle) : result(file_read(fd, buffer, count));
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

constexpr std::int16_t kPollIn = 0x0001;
constexpr std::int16_t kPollOut = 0x0004;
constexpr std::int16_t kPollInvalid = 0x0020;

// What is left until `deadline` (ms since the start), for a condition wait.
std::int32_t wait_ms(std::uint64_t deadline) {
    const std::uint64_t now = SDL_GetTicks();
    const std::uint64_t left = deadline > now ? deadline - now : 0;
    return left > 0x7FFFFFFF ? 0x7FFFFFFF : static_cast<std::int32_t>(left);
}

std::uint64_t poll_handles(std::PollFD* fds, std::uint64_t count, std::uint64_t timeout) {
    if (!fds && count > 0) {
        return error(kInvalid);
    }
    const std::uint64_t now = SDL_GetTicks();
    const std::uint64_t deadline = timeout > ~0ull - now ? ~0ull : now + timeout;
    const Locked locked;
    for (;;) {
        std::uint64_t ready = 0;
        for (std::uint64_t i = 0; i < count; ++i) {
            const std::uint64_t handle = static_cast<std::uint64_t>(fds[i].fd);
            const Entry* entry = entry_of(handle);
            fds[i].revents = 0;
            if (fds[i].fd < 0) {
                continue;   // left out, as in poll(2)
            }
            if (!entry) {
                fds[i].revents = kPollInvalid;
            } else if (entry->kind == Kind::Queue) {
                const Queue* queue = static_cast<const Queue*>(entry->object);
                fds[i].revents = static_cast<std::int16_t>(queue->count > 0 ? fds[i].events & kPollIn : 0);
            } else if (entry->kind == Kind::File || entry->kind == Kind::Text) {
                fds[i].revents = static_cast<std::int16_t>(fds[i].events & (kPollIn | kPollOut));
            }
            ready += fds[i].revents != 0 ? 1 : 0;
        }
        if (ready > 0 || SDL_GetTicks() >= deadline) {
            return ready;
        }
        SDL_WaitConditionTimeout(changed, lock, deadline == ~0ull ? -1 : wait_ms(deadline));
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
    static const char* const kServices[] = { "graphics.compositor", "settings-manager" };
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
                                                        : error(kNoSyscall);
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
    static SDL_AtomicInt told[256];
    if (number < 256 && SDL_AddAtomicInt(&told[number], 1) == 0) {
        log("system call %llu is not available on this system", static_cast<unsigned long long>(number));
    }
    return error(kNoSyscall);
}

}  // namespace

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
    case Call::Write: {
        const int fd = fd_of(a);
        return fd < 0 ? error(kBadHandle) : result(file_write(fd, reinterpret_cast<const void*>(b), c));
    }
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
        return missing(number);
    }
}
