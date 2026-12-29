// The parts of libinstant the UI library and apps link against, compiled with
// libinstant's own headers like they are, on the host's C library.

#include <cstring.hpp>
#include <memory.hpp>
#include <stdlib.h>
#include <syscall.hpp>

#ifdef _WIN32
// <syscall.hpp> names it for spawn; Windows' C library has only _environ.
extern "C" {
static char* gNoEnvironment[] = { nullptr };
char** environ = gNoEnvironment;
}
#endif

#ifndef __GLIBC__
extern "C" void __assert_fail(const char* expression, const char* file, int line, const char*) {
    std::serial_write("assertion failed: ", 18);
    std::serial_write(expression, std::strlen(expression));
    std::serial_write(file, std::strlen(file));
    (void)line;
    ::abort();
}
#endif

namespace std {

void* malloc(size_t size) noexcept {
    return ::malloc(size ? size : 1);
}

void* calloc(size_t count, size_t size) noexcept {
    return ::calloc(count ? count : 1, size ? size : 1);
}

void* realloc(void* pointer, size_t size) noexcept {
    return ::realloc(pointer, size ? size : 1);
}

void free(void* pointer) noexcept {
    ::free(pointer);
}

ThreadHandle thread_create(ThreadStartRoutine start, void* arg, std::uint64_t stackSize) noexcept {
    if (!start) {
        return static_cast<ThreadHandle>(-1);
    }
    return _syscall_impl(static_cast<std::uint64_t>(Syscall::ThreadCreate), reinterpret_cast<std::uint64_t>(start),
                         reinterpret_cast<std::uint64_t>(arg), stackSize);
}

[[noreturn]] void thread_exit(std::uint64_t code) noexcept {
    _syscall_impl(static_cast<std::uint64_t>(Syscall::ThreadExit), code);
    for (;;) {
        asm volatile("");
    }
}

std::uint64_t thread_join(ThreadHandle handle, int* status) noexcept {
    return _syscall_impl(static_cast<std::uint64_t>(Syscall::ThreadJoin), handle, reinterpret_cast<std::uint64_t>(status));
}

}  // namespace std
