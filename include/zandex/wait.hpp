// zdex::Event and zdex::Port (<zandex/wait.h>).
#pragma once

#include <zandex/handle.hpp>
#include <zandex/wait.h>

namespace zdex {

inline uint64_t now() { return zdex_clock_monotonic(); }
inline uint64_t deadline_after_ms(uint64_t ms) { return zdex_deadline_after(ms * 1000000ULL); }
constexpr uint64_t kInfinite = ZDEX_TIME_INFINITE;

// Waits for any handle's signals; `observed` gets them when it ends.
inline Status wait_one(const Handle& handle, uint32_t signals, uint64_t deadline, uint32_t* observed = nullptr) {
    return {zdex_object_wait_one(handle.get(), signals, deadline, observed)};
}

class Event : public Typed<Type::Event> {
public:
    using Typed::Typed;
    Event() = default;
    Event(Typed<Type::Event>&& h) : Typed(static_cast<Typed<Type::Event>&&>(h)) {}

    static Event create(Status* status = nullptr) {
        const int64_t r = zdex_event_create();
        if (status) status->value = r;
        return r < 0 ? Event() : Event(static_cast<zdex_handle_t>(r));
    }
    Status signal(uint32_t clear_mask, uint32_t set_mask) const {
        return {zdex_object_signal(raw_, clear_mask, set_mask)};
    }
    Status set() const { return signal(0, ZDEX_SIGNAL_SIGNALED); }
    Status clear() const { return signal(ZDEX_SIGNAL_SIGNALED, 0); }
    Status wait(uint64_t deadline = kInfinite) const {
        return {zdex_object_wait_one(raw_, ZDEX_SIGNAL_SIGNALED, deadline, nullptr)};
    }
};

class Port : public Typed<Type::Port> {
public:
    using Typed::Typed;
    Port() = default;
    Port(Typed<Type::Port>&& h) : Typed(static_cast<Typed<Type::Port>&&>(h)) {}

    static Port create(Status* status = nullptr) {
        const int64_t r = zdex_port_create();
        if (status) status->value = r;
        return r < 0 ? Port() : Port(static_cast<zdex_handle_t>(r));
    }
    // A packet with `key` when `handle`'s signals meet `signals` (once, or
    // each time again with ZDEX_WAIT_REPEAT).
    Status watch(const Handle& handle, uint64_t key, uint32_t signals, uint32_t options = ZDEX_WAIT_ONCE) const {
        return {zdex_object_wait_async(handle.get(), raw_, key, signals, options)};
    }
    Status unwatch(const Handle& handle, uint64_t key) const { return {zdex_port_cancel(raw_, handle.get(), key)}; }
    Status queue(const zdex_packet& packet) const { return {zdex_port_queue(raw_, &packet)}; }
    Status wait(zdex_packet* packet, uint64_t deadline = kInfinite) const {
        return {zdex_port_wait(raw_, deadline, packet)};
    }
};

} // namespace zdex
