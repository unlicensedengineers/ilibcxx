#include <cstdlib.hpp>
#include <runtime.hpp>
#include <zandex/abi.h>

// Programs started from here are native (plans/native-abi.md): the kernel reads
// this note at spawn and exec.
ZDEX_NATIVE_NOTE;

// The environment (libinstant's getenv reads it).
extern "C" void __instant_set_environ(char** envp) noexcept;

extern "C" [[noreturn]] void userland_entry(unsigned long long argc, char** argv, char** envp) noexcept {
    __instant_set_environ(envp);
    std::exit(static_cast<std::uint64_t>(main(static_cast<int>(argc), argv)));
}

extern "C" __attribute__((naked, noreturn)) void _start() {
    asm volatile(
        ".intel_syntax noprefix\n"
        "mov rdi, [rsp]\n"
        "lea rsi, [rsp + 8]\n"
        "lea rdx, [rsi + rdi * 8 + 8]\n"
        "and rsp, -16\n"
        "call userland_entry\n"
        "1:\n"
        "jmp 1b\n"
        ".att_syntax prefix\n"
    );
}
