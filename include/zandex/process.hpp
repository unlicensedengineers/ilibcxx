// zdex::Process and zdex::Job (<zandex/process.h>).
#pragma once

#include <zandex/channel.hpp>
#include <zandex/process.h>
#include <zandex/wait.hpp>

namespace zdex {

class Job : public Typed<Type::Job> {
public:
    using Typed::Typed;
    Job() = default;
    Job(Typed<Type::Job>&& h) : Typed(static_cast<Typed<Type::Job>&&>(h)) {}

    static Job create(const Job* parent = nullptr, Status* status = nullptr) {
        const int64_t r = zdex_job_create(parent ? parent->get() : ZDEX_HANDLE_INVALID);
        if (status) status->value = r;
        return r < 0 ? Job() : Job(static_cast<zdex_handle_t>(r));
    }
    Status kill() const { return {zdex_task_kill(raw_)}; }
    Channel exception_channel(Status* status = nullptr) const {
        const int64_t r = zdex_task_exception_channel(raw_);
        if (status) status->value = r;
        return r < 0 ? Channel() : Channel(static_cast<zdex_handle_t>(r));
    }
};

class Process : public Typed<Type::Process> {
public:
    using Typed::Typed;
    Process() = default;
    Process(Typed<Type::Process>&& h) : Typed(static_cast<Typed<Type::Process>&&>(h)) {}

    static Process spawn(const zdex_spawn_args& args, Status* status = nullptr) {
        const int64_t r = zdex_process_spawn(&args);
        if (status) status->value = r;
        return r < 0 ? Process() : Process(static_cast<zdex_handle_t>(r));
    }
    static Process self() {
        const int64_t r = zdex_process_self();
        return r < 0 ? Process() : Process(static_cast<zdex_handle_t>(r));
    }
    Status kill() const { return {zdex_task_kill(raw_)}; }
    Status info(zdex_process_info* out) const { return {zdex_process_get_info(raw_, out)}; }
    // Waits until it has ended; its exit code, or a negative errno.
    Status join(uint64_t deadline = kInfinite) const {
        const int64_t r = zdex_object_wait_one(raw_, ZDEX_SIGNAL_TERMINATED, deadline, nullptr);
        if (r < 0) return {r};
        zdex_process_info pi{};
        const int64_t q = zdex_process_get_info(raw_, &pi);
        return {q < 0 ? q : (pi.signal ? 128 + pi.signal : (pi.exit_code & 0xFF))};
    }
    Channel exception_channel(Status* status = nullptr) const {
        const int64_t r = zdex_task_exception_channel(raw_);
        if (status) status->value = r;
        return r < 0 ? Channel() : Channel(static_cast<zdex_handle_t>(r));
    }
};

// The handle the spawner gave for `role`, as type T (empty if none).
template <typename T>
T startup_take(uint32_t role) {
    const int64_t r = zdex_startup_take(role);
    return r < 0 ? T() : T(static_cast<zdex_handle_t>(r));
}

} // namespace zdex
