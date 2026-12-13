// zdex:: typed handles (plans/native-abi.md). A Handle owns one kernel handle
// and closes it when it goes; it can be moved, never copied. Typed<T> only
// ever holds a handle of type T: adopting another is refused (it is closed),
// so a Vmo can never be passed where a Window is wanted.
#pragma once

#include <zandex/abi.h>

namespace zdex {

enum class Type : uint32_t {
    None = ZDEX_TYPE_NONE,
    File = ZDEX_TYPE_FILE,
    Process = ZDEX_TYPE_PROCESS,
    Thread = ZDEX_TYPE_THREAD,
    Window = ZDEX_TYPE_WINDOW,
    Surface = ZDEX_TYPE_SURFACE,
    EventQueue = ZDEX_TYPE_EVENT_QUEUE,
    Service = ZDEX_TYPE_SERVICE,
    Timer = ZDEX_TYPE_TIMER,
    SharedMemory = ZDEX_TYPE_SHARED_MEMORY,
    GpuContext = ZDEX_TYPE_GPU_CONTEXT,
    Font = ZDEX_TYPE_FONT,
    Pipe = ZDEX_TYPE_PIPE,
    Socket = ZDEX_TYPE_SOCKET,
    Audio = ZDEX_TYPE_AUDIO,
    Vmo = ZDEX_TYPE_VMO,
    Port = ZDEX_TYPE_PORT,
    Event = ZDEX_TYPE_EVENT,
    Channel = ZDEX_TYPE_CHANNEL,
    Job = ZDEX_TYPE_JOB,
    Directory = ZDEX_TYPE_DIRECTORY,
};

// What a call gave back: a value, or a negative errno.
struct Status {
    int64_t value = 0;
    bool ok() const { return value >= 0; }
    int error() const { return value < 0 ? static_cast<int>(-value) : 0; }
};

class Handle {
public:
    Handle() = default;
    explicit Handle(zdex_handle_t raw) : raw_(raw) {}
    Handle(const Handle&) = delete;
    Handle& operator=(const Handle&) = delete;
    Handle(Handle&& other) : raw_(other.release()) {}
    Handle& operator=(Handle&& other) {
        if (this != &other) {
            reset(other.release());
        }
        return *this;
    }
    ~Handle() { reset(); }

    zdex_handle_t get() const { return raw_; }
    bool valid() const { return raw_ != ZDEX_HANDLE_INVALID; }
    explicit operator bool() const { return valid(); }
    Type type() const { return static_cast<Type>(zdex_handle_type(raw_)); }

    // Gives up ownership without closing.
    zdex_handle_t release() {
        const zdex_handle_t r = raw_;
        raw_ = ZDEX_HANDLE_INVALID;
        return r;
    }
    void reset(zdex_handle_t raw = ZDEX_HANDLE_INVALID) {
        if (raw_ != ZDEX_HANDLE_INVALID) {
            zdex_handle_close(raw_);
        }
        raw_ = raw;
    }

    Status info(zdex_handle_info* out) const { return {zdex_handle_get_info(raw_, out)}; }

protected:
    zdex_handle_t raw_ = ZDEX_HANDLE_INVALID;
};

template <Type T>
class Typed : public Handle {
public:
    static constexpr Type kType = T;

    Typed() = default;
    // Takes `raw` if it is a T; any other handle is closed and this stays empty.
    explicit Typed(zdex_handle_t raw) {
        if (raw != ZDEX_HANDLE_INVALID && static_cast<Type>(zdex_handle_type(raw)) != T) {
            zdex_handle_close(raw);
            return;
        }
        raw_ = raw;
    }
    Typed(Typed&&) = default;
    Typed& operator=(Typed&&) = default;

    // A second handle to the same object with `rights` (a subset).
    Typed duplicate(uint32_t rights = ZDEX_RIGHT_SAME, Status* status = nullptr) const {
        const int64_t r = zdex_handle_duplicate(raw_, rights);
        if (status) status->value = r;
        return r < 0 ? Typed() : Typed(static_cast<zdex_handle_t>(r));
    }
    // This handle with fewer rights; the old one is closed either way.
    Status restrict(uint32_t rights) {
        const int64_t r = zdex_handle_replace(release(), rights);
        if (r >= 0) raw_ = static_cast<zdex_handle_t>(r);
        return {r};
    }
};

} // namespace zdex
