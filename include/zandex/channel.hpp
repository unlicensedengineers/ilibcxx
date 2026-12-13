// zdex::Channel (<zandex/channel.h>).
#pragma once

#include <zandex/channel.h>
#include <zandex/wait.hpp>

namespace zdex {

class Channel : public Typed<Type::Channel> {
public:
    using Typed::Typed;
    Channel() = default;
    Channel(Typed<Type::Channel>&& h) : Typed(static_cast<Typed<Type::Channel>&&>(h)) {}

    // Both ends of a new channel.
    static Status create(Channel* a, Channel* b) {
        zdex_handle_t out[2] = {ZDEX_HANDLE_INVALID, ZDEX_HANDLE_INVALID};
        const int64_t r = zdex_channel_create(out);
        if (r >= 0) {
            *a = Channel(out[0]);
            *b = Channel(out[1]);
        }
        return {r};
    }

    // Writes bytes and moves `handles` (raw values; they are closed here).
    Status write(const void* bytes, uint32_t byte_count, const zdex_handle_t* handles = nullptr,
                 uint32_t handle_count = 0) const {
        return {zdex_channel_write(raw_, bytes, byte_count, handles, handle_count)};
    }
    Status read(zdex_channel_read_args* args) const { return {zdex_channel_read(raw_, args)}; }
    Status call(zdex_channel_call_args* args, uint64_t deadline = kInfinite) const {
        return {zdex_channel_call(raw_, args, deadline)};
    }
    // Waits until a message is there or the peer is gone.
    Status wait_readable(uint64_t deadline = kInfinite, uint32_t* observed = nullptr) const {
        return {zdex_object_wait_one(raw_, ZDEX_SIGNAL_READABLE | ZDEX_SIGNAL_PEER_CLOSED, deadline, observed)};
    }
};

} // namespace zdex
