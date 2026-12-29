// Programs, pipes and terminals (pseudo consoles) on Windows.
#ifdef _WIN32

#include "host.hpp"

#define WIN32_LEAN_AND_MEAN
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#include <windows.h>

#include <io.h>
#include <stdlib.h>

namespace host {

const char* const kProgramSuffix = ".exe";

namespace {

int failure() {
    switch (GetLastError()) {
    case ERROR_FILE_NOT_FOUND:
    case ERROR_PATH_NOT_FOUND: return -kNoEntry;
    case ERROR_ACCESS_DENIED:
    case ERROR_ELEVATION_REQUIRED:
    case ERROR_BAD_EXE_FORMAT: return -kAccess;
    case ERROR_NOT_ENOUGH_MEMORY: return -kNoMemory;
    case ERROR_NO_DATA:
    case ERROR_BROKEN_PIPE: return -kBrokenPipe;
    case ERROR_DIRECTORY: return -kNotDirectory;
    default: return -kIo;
    }
}

HANDLE handle_of(Native native) {
    return reinterpret_cast<HANDLE>(native);
}

void close_native(Native* native) {
    if (*native != kNoNative) {
        CloseHandle(handle_of(*native));
        *native = kNoNative;
    }
}

wchar_t* widen(const char* text) {
    const int length = MultiByteToWideChar(CP_UTF8, 0, text, -1, nullptr, 0);
    wchar_t* out = length > 0 ? static_cast<wchar_t*>(SDL_malloc(static_cast<std::size_t>(length) * sizeof(wchar_t)))
                              : nullptr;
    if (out) {
        MultiByteToWideChar(CP_UTF8, 0, text, -1, out, length);
    }
    return out;
}

// Text that grows, in UTF-8.
struct Text {
    char* data = nullptr;
    std::size_t length = 0;
    std::size_t room = 0;
    bool ok = true;

    ~Text() { SDL_free(data); }

    void add(const char* text, std::size_t n) {
        if (ok && length + n + 1 > room) {
            const std::size_t wanted = (length + n + 1) * 2;
            char* bigger = static_cast<char*>(SDL_realloc(data, wanted));
            ok = bigger != nullptr;
            data = ok ? bigger : data;
            room = ok ? wanted : room;
        }
        if (ok) {
            SDL_memcpy(data + length, text, n);
            length += n;
            data[length] = '\0';
        }
    }
    void add(char c) { add(&c, 1); }
};

// As the C library of the program that starts takes it apart again.
void add_argument(Text* line, const char* argument) {
    if (line->length > 0) {
        line->add(' ');
    }
    if (argument[0] && !SDL_strpbrk(argument, " \t\n\v\"")) {
        line->add(argument, SDL_strlen(argument));
        return;
    }
    line->add('"');
    std::size_t slashes = 0;
    for (const char* c = argument;; ++c) {
        if (*c == '\\') {
            ++slashes;
            continue;
        }
        // Backslashes count double before a quote, the closing one too.
        for (std::size_t i = *c == '\0' || *c == '"' ? slashes * 2 : slashes; i > 0; --i) {
            line->add('\\');
        }
        slashes = 0;
        if (*c == '\0') {
            break;
        }
        if (*c == '"') {
            line->add('\\');
        }
        line->add(*c);
    }
    line->add('"');
}

std::size_t name_length(const wchar_t* variable) {
    std::size_t n = 1;      // "=C:=C:\..." has a name that starts with '='
    while (variable[0] && variable[n] && variable[n] != L'=') {
        ++n;
    }
    return n;
}

// Not what a program for Zandex says of these: they are its paths and prompt.
bool is_zandex_only(const char* variable, std::size_t length) {
    static const char* const kNames[] = { "PATH", "HOME", "SHELL", "PS1" };
    for (const char* name : kNames) {
        if (SDL_strlen(name) == length && SDL_strncasecmp(name, variable, length) == 0) {
            return true;
        }
    }
    return false;
}

// This program's variables (Windows programs do not start without some of
// them) with the given ones on top, each NUL-terminated.
wchar_t* make_environment(const char* const* given) {
    wchar_t* own = GetEnvironmentStringsW();
    if (!own) {
        return nullptr;
    }
    std::size_t room = 2;
    for (const wchar_t* at = own; *at; at += wcslen(at) + 1) {
        room += wcslen(at) + 1;
    }
    int more = 0;
    for (; given && given[more]; ++more) {
        room += SDL_strlen(given[more]) + 1;
    }
    wchar_t* out = static_cast<wchar_t*>(SDL_malloc(room * sizeof(wchar_t)));
    wchar_t** wide = static_cast<wchar_t**>(SDL_calloc(static_cast<std::size_t>(more) + 1, sizeof(wchar_t*)));
    if (out && wide) {
        for (int i = 0; i < more; ++i) {
            const char* equals = SDL_strchr(given[i], '=');
            if (equals && !is_zandex_only(given[i], static_cast<std::size_t>(equals - given[i]))) {
                wide[i] = widen(given[i]);
            }
        }
        std::size_t used = 0;
        const auto add = [&](const wchar_t* variable) {
            const std::size_t n = wcslen(variable) + 1;
            SDL_memcpy(out + used, variable, n * sizeof(wchar_t));
            used += n;
        };
        for (const wchar_t* at = own; *at; at += wcslen(at) + 1) {
            bool replaced = false;
            const std::size_t length = name_length(at);
            for (int i = 0; i < more && !replaced; ++i) {
                replaced = wide[i] && name_length(wide[i]) == length && _wcsnicmp(wide[i], at, length) == 0;
            }
            if (!replaced) {
                add(at);
            }
        }
        for (int i = 0; i < more; ++i) {
            if (wide[i]) {
                add(wide[i]);
            }
        }
        if (used == 0) {
            out[used++] = L'\0';
        }
        out[used] = L'\0';
    }
    for (int i = 0; wide && i < more; ++i) {
        SDL_free(wide[i]);
    }
    SDL_free(wide);
    FreeEnvironmentStringsW(own);
    return out;
}

bool search(const wchar_t* name, char* out, std::size_t size) {
    SetSearchPathMode(BASE_SEARCH_PATH_ENABLE_SAFE_SEARCHMODE);     // the current folder last
    wchar_t found[kMaxPath];
    const DWORD length = SearchPathW(nullptr, name, L".exe", static_cast<DWORD>(kMaxPath), found, nullptr);
    return length > 0 && length < kMaxPath &&
           WideCharToMultiByte(CP_UTF8, 0, found, -1, out, static_cast<int>(size), nullptr, nullptr) > 0;
}

// Zandex's shells are bash; here a shell is $ZANDEX_SHELL or PowerShell. (A
// bash.exe in PATH is as often as not the one that starts a Linux.)
bool is_shell(const char* path) {
    static const char* const kShells[] = { "/bin/bash", "/bin/sh", "/bin/dash" };
    for (const char* shell : kShells) {
        if (SDL_strcmp(path, shell) == 0) {
            return true;
        }
    }
    return false;
}

bool find_shell(char* out, std::size_t size) {
    const char* chosen = SDL_getenv("ZANDEX_SHELL");
    if (chosen && chosen[0]) {
        wchar_t* wide = widen(chosen);
        const bool found = wide && search(wide, out, size);
        SDL_free(wide);
        if (found) {
            return true;
        }
        log("ZANDEX_SHELL=%s is not there", chosen);
    }
    return search(L"pwsh.exe", out, size) || search(L"powershell.exe", out, size) || search(L"cmd.exe", out, size);
}

bool is_powershell(const char* program) {
    const char* name = SDL_strrchr(program, '\\');
    name = name ? name + 1 : program;
    return SDL_strcasecmp(name, "pwsh.exe") == 0 || SDL_strcasecmp(name, "powershell.exe") == 0;
}

// The Terminal's "bash -c 'COMMAND; exec /bin/bash'": the command, then more.
void add_shell_command(Text* line, const char* program, const char* script) {
    const char* more = SDL_strstr(script, "; exec /");
    Text command;
    command.add(script, more ? static_cast<std::size_t>(more - script) : SDL_strlen(script));
    if (is_powershell(program)) {
        if (more) {
            add_argument(line, "-NoExit");
        }
        add_argument(line, "-Command");
    } else {
        add_argument(line, "-c");
    }
    add_argument(line, command.data ? command.data : "");
}

int SDLCALL close_console(void* console) {
    ClosePseudoConsole(static_cast<HPCON>(console));
    return 0;
}

}  // namespace

bool native_can_run(const char* path) {
    wchar_t* wide = widen(path);
    DWORD kind = 0;
    // Asked of the file itself: Windows would run a .txt's program too.
    const bool runs = wide && GetBinaryTypeW(wide, &kind);
    SDL_free(wide);
    return runs;
}

bool native_search(const char* name, char* out, std::size_t size) {
    if (SDL_strcmp(name, "bash") == 0 || SDL_strcmp(name, "sh") == 0 || SDL_strcmp(name, "dash") == 0) {
        return find_shell(out, size);
    }
    wchar_t* wide = widen(name);
    const bool found = wide && search(wide, out, size);
    SDL_free(wide);
    return found;
}

int native_start(const Launch& launch, const char* program, bool ours, Process* process) {
    Text line;
    add_argument(&line, program);
    if (launch.argv && launch.argv[0]) {
        const bool script = is_shell(launch.path) && launch.argv[1] && launch.argv[2] &&
                            SDL_strcmp(launch.argv[1], "-c") == 0;
        if (script) {
            add_shell_command(&line, program, launch.argv[2]);
        }
        for (int i = script ? 3 : 1; launch.argv[i]; ++i) {
            char room[kMaxPath];
            add_argument(&line, ours ? launch.argv[i] : native_argument(launch.argv[i], room, sizeof(room)));
        }
    }

    // What the program gets as its standard streams: a pseudo console, or
    // these handles and no others.
    void* console = nullptr;
    HANDLE streams[3] = {};
    HANDLE given[3];
    int count = 0;
    for (int i = 0; i < 3; ++i) {
        const Pipe* pipe = launch.stdio[i].pipe;
        if (pipe && pipe->terminal) {
            SDL_LockMutex(lock);
            console = pipe->terminal->console;
            SDL_UnlockMutex(lock);
            continue;
        }
        HANDLE from = pipe ? handle_of(pipe->in != kNoNative ? pipe->in : pipe->out)
                      : launch.stdio[i].fd >= 0
                          ? handle_of(native_of(launch.stdio[i].fd))
                          : GetStdHandle(i == 0 ? STD_INPUT_HANDLE : i == 1 ? STD_OUTPUT_HANDLE : STD_ERROR_HANDLE);
        if (from && from != INVALID_HANDLE_VALUE &&
            DuplicateHandle(GetCurrentProcess(), from, GetCurrentProcess(), &streams[i], 0, TRUE, DUPLICATE_SAME_ACCESS)) {
            given[count++] = streams[i];
        }
    }

    STARTUPINFOEXW startup = {};
    startup.StartupInfo.cb = sizeof(startup);
    startup.StartupInfo.dwFlags = STARTF_USESTDHANDLES;     // with a console, none: not this program's either
    SIZE_T size = 0;
    InitializeProcThreadAttributeList(nullptr, 1, 0, &size);
    startup.lpAttributeList = static_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(SDL_malloc(size));
    bool ok = startup.lpAttributeList && InitializeProcThreadAttributeList(startup.lpAttributeList, 1, 0, &size);
    const bool listed = ok;
    if (ok && console) {
        ok = UpdateProcThreadAttribute(startup.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_PSEUDOCONSOLE, console,
                                       sizeof(HPCON), nullptr, nullptr);
    } else if (ok && count > 0) {
        startup.StartupInfo.hStdInput = streams[0];
        startup.StartupInfo.hStdOutput = streams[1];
        startup.StartupInfo.hStdError = streams[2];
        ok = UpdateProcThreadAttribute(startup.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, given,
                                       static_cast<SIZE_T>(count) * sizeof(HANDLE), nullptr, nullptr);
    }

    char folder[kMaxPath];
    const char* cwd = launch.cwd ? launch.cwd : !console ? nullptr : getenv("ZANDEX_START_DIR") ? getenv("ZANDEX_START_DIR")
                                                                                                 : getenv("HOME");
    wchar_t* directory = cwd && resolve_path(cwd, folder, sizeof(folder)) ? widen(folder) : nullptr;
    wchar_t* environment = make_environment(launch.envp);
    wchar_t* application = widen(program);
    wchar_t* command = line.ok ? widen(line.data) : nullptr;
    PROCESS_INFORMATION made = {};
    int status = 0;
    if (!ok || !environment || !application || !command) {
        status = -kNoMemory;
    } else if (!CreateProcessW(application, command, nullptr, nullptr, count > 0 && !console,
                               EXTENDED_STARTUPINFO_PRESENT | CREATE_UNICODE_ENVIRONMENT |
                                   (console ? 0 : CREATE_NO_WINDOW),
                               environment, directory, &startup.StartupInfo, &made)) {
        status = failure();
    } else {
        CloseHandle(made.hThread);
        process->native = reinterpret_cast<Native>(made.hProcess);
        process->pid = made.dwProcessId;
    }
    if (listed) {
        DeleteProcThreadAttributeList(startup.lpAttributeList);
    }
    for (int i = 0; i < count; ++i) {
        CloseHandle(given[i]);
    }
    SDL_free(startup.lpAttributeList);
    SDL_free(command);
    SDL_free(application);
    SDL_free(environment);
    SDL_free(directory);
    return status;
}

void native_wait(Process* process) {
    WaitForSingleObject(handle_of(process->native), INFINITE);
    DWORD code = 0;
    GetExitCodeProcess(handle_of(process->native), &code);
    SDL_LockMutex(lock);
    process->exitCode = static_cast<int>(code);
    // A crash's code is its exception's (0xC0000005: SIGSEGV's equal).
    process->signal = process->killed ? std::SIGKILL : code >= 0xC0000000u && code != 0xC000013Au ? std::SIGSEGV : 0;
    process->ended = true;
    SDL_BroadcastCondition(changed);
    SDL_UnlockMutex(lock);
}

void native_kill(Process* process) {
    TerminateProcess(handle_of(process->native), 1);
}

void native_forget(Process* process) {
    CloseHandle(handle_of(process->native));
}

int native_pipe(Native* in, Native* out) {
    HANDLE read = nullptr;
    HANDLE write = nullptr;
    if (!CreatePipe(&read, &write, nullptr, 0)) {
        return failure();
    }
    *in = reinterpret_cast<Native>(read);
    *out = reinterpret_cast<Native>(write);
    return 0;
}

int native_terminal(Pipe** master, Pipe** slave) {
    Native theirIn = kNoNative;
    Native ourOut = kNoNative;
    Native ourIn = kNoNative;
    Native theirOut = kNoNative;
    HPCON console = nullptr;
    int status = native_pipe(&theirIn, &ourOut);
    if (status == 0) {
        status = native_pipe(&ourIn, &theirOut);
    }
    if (status == 0 && FAILED(CreatePseudoConsole({ 80, 24 }, handle_of(theirIn), handle_of(theirOut), 0, &console))) {
        status = -kIo;
    }
    // The console has its own copies.
    close_native(&theirIn);
    close_native(&theirOut);
    if (status == 0) {
        *master = pipe_new(ourIn, ourOut);
        *slave = pipe_new(kNoNative, kNoNative);
        if (*master && *slave) {
            (*master)->console = console;
            (*slave)->terminal = *master;
            ++(*master)->references;
            return 0;
        }
        SDL_free(*master);
        SDL_free(*slave);
        ClosePseudoConsole(console);
        status = -kNoMemory;
    }
    close_native(&ourIn);
    close_native(&ourOut);
    return status;
}

int native_terminal_size(Pipe* master, int rows, int columns) {
    SDL_LockMutex(lock);
    const bool ok = master->console &&
                    SUCCEEDED(ResizePseudoConsole(static_cast<HPCON>(master->console),
                                                  { static_cast<SHORT>(columns), static_cast<SHORT>(rows) }));
    SDL_UnlockMutex(lock);
    return ok ? 0 : -kIo;
}

// Ends the console and the programs in it; what it still had to say is read
// first, and then the master is at its end. On a thread of its own: older
// Windows waits for the programs.
void native_hang_up(Pipe* master) {
    SDL_LockMutex(lock);
    void* console = master->console;
    master->console = nullptr;
    if (console) {
        pipe_start(master);
    }
    SDL_UnlockMutex(lock);
    if (console) {
        SDL_Thread* thread = SDL_CreateThread(close_console, "console", console);
        if (thread) {
            SDL_DetachThread(thread);
        }
    }
}

std::int64_t native_read(Pipe* pipe, void* buffer, std::size_t count) {
    DWORD got = 0;
    return ReadFile(handle_of(pipe->in), buffer, static_cast<DWORD>(count), &got, nullptr) ? static_cast<std::int64_t>(got) : failure();
}

std::int64_t native_write(Pipe* pipe, const void* buffer, std::uint64_t count) {
    DWORD put = 0;
    const DWORD most = count > 0x40000000ull ? 0x40000000u : static_cast<DWORD>(count);
    return WriteFile(handle_of(pipe->out), buffer, most, &put, nullptr) ? static_cast<std::int64_t>(put) : failure();
}

bool native_wakeable(Pipe*) {
    return true;
}

void native_stop_reading(Pipe* pipe) {
    if (pipe->console) {
        native_hang_up(pipe);
        return;
    }
    // Again until the reader has seen it: it may not have been in ReadFile yet.
    for (;;) {
        SDL_LockMutex(lock);
        const bool ended = pipe->ended;
        SDL_UnlockMutex(lock);
        if (ended) {
            return;
        }
        CancelIoEx(handle_of(pipe->in), nullptr);
        SDL_Delay(1);
    }
}

void native_free(Pipe* pipe) {
    if (pipe->console) {
        ClosePseudoConsole(static_cast<HPCON>(pipe->console));
    }
    close_native(&pipe->in);
    close_native(&pipe->out);
}

Native native_of(int fd) {
    return _get_osfhandle(fd);
}

}  // namespace host

#endif
