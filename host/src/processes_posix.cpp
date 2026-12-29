// Programs, pipes and terminals on Linux, macOS and other POSIX systems.
#ifndef _WIN32

#include "host.hpp"

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdlib.h>
#include <sys/ioctl.h>
#include <sys/wait.h>
#include <termios.h>
#include <unistd.h>

extern "C" char** environ;

namespace host {

const char* const kProgramSuffix = "";

namespace {

int failure() {
    switch (errno) {
    case EPERM: return -kPerm;
    case ENOENT: return -kNoEntry;
    case ENOMEM: return -kNoMemory;
    case EAGAIN: return -kAgain;
    case EACCES: return -kAccess;
    case ENOTDIR: return -kNotDirectory;
    case EMFILE:
    case ENFILE: return -kTooManyFiles;
    case EPIPE: return -kBrokenPipe;
    default: return -kIo;
    }
}

void keep_from_children(int fd) {
    ::fcntl(fd, F_SETFD, FD_CLOEXEC);
}

void close_native(Native* native) {
    if (*native != kNoNative) {
        ::close(static_cast<int>(*native));
        *native = kNoNative;
    }
}

int make_pipe(int* ends) {
#ifdef __linux__
    return ::pipe2(ends, O_CLOEXEC);
#else
    if (::pipe(ends) != 0) {
        return -1;
    }
    keep_from_children(ends[0]);
    keep_from_children(ends[1]);
    return 0;
#endif
}

int length_of_list(const char* const* list) {
    int n = 0;
    while (list && list[n]) {
        ++n;
    }
    return n;
}

std::size_t name_length(const char* variable) {
    const char* equals = SDL_strchr(variable, '=');
    return equals ? static_cast<std::size_t>(equals - variable) : SDL_strlen(variable);
}

// What a program gets: this program's own variables with the given ones on
// top (a program of the system's needs more than Zandex's do: the display,
// say). The given PATH is looked in first, then this program's own. `joined` holds the PATH.
char** make_environment(const char* const* given, char** joined) {
    const int own = length_of_list(environ);
    const int more = length_of_list(given);
    char** out = static_cast<char**>(SDL_calloc(static_cast<std::size_t>(own + more + 1), sizeof(char*)));
    if (!out) {
        return nullptr;
    }
    int n = 0;
    for (int i = 0; i < own; ++i) {
        const std::size_t length = name_length(environ[i]);
        bool replaced = false;
        for (int k = 0; k < more && !replaced; ++k) {
            replaced = name_length(given[k]) == length && SDL_strncmp(given[k], environ[i], length) == 0;
        }
        if (!replaced) {
            out[n++] = environ[i];
        }
    }
    for (int k = 0; k < more; ++k) {
        const char* path = ::getenv("PATH");
        if (SDL_strncmp(given[k], "PATH=", 5) == 0 && path && SDL_strcmp(given[k] + 5, path) != 0 && !*joined &&
            SDL_asprintf(joined, "%s:%s", given[k], path) > 0) {
            out[n++] = *joined;
        } else {
            out[n++] = const_cast<char*>(given[k]);
        }
    }
    return out;
}

// In the child, between fork and exec: only calls that are allowed there.
[[noreturn]] void run_child(const char* program, char** argv, char** environment, const char* cwd, const int* stdio,
                            bool terminal, int report) {
    sigset_t none;
    ::sigemptyset(&none);
    for (int signal = 1; signal < 32; ++signal) {
        if (signal != SIGKILL && signal != SIGSTOP) {
            ::signal(signal, SIG_DFL);
        }
    }
    ::sigprocmask(SIG_SETMASK, &none, nullptr);
    // Out of the way of 0, 1 and 2 first: one of them may be free here.
    int from[3];
    bool ready = true;
    for (int i = 0; i < 3; ++i) {
        from[i] = stdio[i] < 0 ? -1 : ::fcntl(stdio[i], F_DUPFD_CLOEXEC, 3);
        ready = ready && (stdio[i] < 0 || from[i] >= 0);
    }
    for (int i = 0; i < 3; ++i) {
        ready = ready && (from[i] < 0 || ::dup2(from[i], i) >= 0);
    }
    if (terminal) {
        ::setsid();
        ready = ready && ::ioctl(0, TIOCSCTTY, 0) == 0;
    }
    ready = ready && (!cwd || ::chdir(cwd) == 0);
    if (ready) {
        ::execve(program, argv, environment);
    }
    const int reason = errno;
    const ssize_t told = ::write(report, &reason, sizeof(reason));
    (void)told;
    ::_exit(127);
}

}  // namespace

bool native_can_run(const char* path) {
    SDL_PathInfo info = {};
    return SDL_GetPathInfo(path, &info) && info.type == SDL_PATHTYPE_FILE && ::access(path, X_OK) == 0;
}

bool native_search(const char* name, char* out, std::size_t size) {
    const char* path = ::getenv("PATH");
    for (const char* at = path ? path : "/usr/bin:/bin"; *at;) {
        const char* end = SDL_strchr(at, ':');
        const std::size_t length = end ? static_cast<std::size_t>(end - at) : SDL_strlen(at);
        if (length > 0) {
            SDL_snprintf(out, size, "%.*s/%s", static_cast<int>(length), at, name);
            if (native_can_run(out)) {
                return true;
            }
        }
        at += length + (end ? 1 : 0);
    }
    return false;
}

int native_start(const Launch& launch, const char* program, bool ours, Process* process) {
    const char* const alone[] = { launch.path, nullptr };
    const char* const* given = launch.argv && launch.argv[0] ? launch.argv : alone;
    const int argc = length_of_list(given);
    char* path = nullptr;
    char** environment = make_environment(launch.envp, &path);
    char** argv = static_cast<char**>(SDL_calloc(static_cast<std::size_t>(argc + 1), sizeof(char*)));
    // /System's paths are this program's own; others are the same everywhere.
    char(*rooms)[kMaxPath] = static_cast<char(*)[kMaxPath]>(SDL_malloc(static_cast<std::size_t>(argc) * kMaxPath));
    int report[2] = { -1, -1 };
    int status = 0;
    if (!environment || !argv || !rooms) {
        status = -kNoMemory;
    } else if (make_pipe(report) != 0) {
        status = failure();
    }
    if (status == 0) {
        for (int i = 0; i < argc; ++i) {
            argv[i] = const_cast<char*>(ours || i == 0 ? given[i] : native_argument(given[i], rooms[i], kMaxPath));
        }
        int stdio[3];
        bool terminal = false;
        for (int i = 0; i < 3; ++i) {
            const Pipe* pipe = launch.stdio[i].pipe;
            stdio[i] = pipe ? static_cast<int>(pipe->in != kNoNative ? pipe->in : pipe->out) : launch.stdio[i].fd;
            terminal = terminal || (i == 0 && pipe && pipe->terminal);
        }
        char folder[kMaxPath];
        const char* cwd = nullptr;
        if (launch.cwd) {
            cwd = resolve_path(launch.cwd, folder, sizeof(folder)) ? folder : launch.cwd;
        } else if (terminal) {
            cwd = ::getenv("HOME");     // where a shell starts, not where the program lies
            if (cwd && ::access(cwd, X_OK) != 0) {
                cwd = nullptr;
            }
        }
        // No signal may reach the child while it still has this program's handlers.
        sigset_t all;
        sigset_t before;
        ::sigfillset(&all);
        ::pthread_sigmask(SIG_SETMASK, &all, &before);
        const pid_t pid = ::fork();
        if (pid == 0) {
            run_child(program, argv, environment, cwd, stdio, terminal, report[1]);
        }
        status = pid < 0 ? failure() : 0;
        ::pthread_sigmask(SIG_SETMASK, &before, nullptr);
        ::close(report[1]);
        if (pid > 0) {
            int reason = 0;
            ssize_t got;
            do {
                got = ::read(report[0], &reason, sizeof(reason));   // nothing once exec has worked
            } while (got < 0 && errno == EINTR);
            if (got == static_cast<ssize_t>(sizeof(reason))) {
                while (::waitpid(pid, nullptr, 0) < 0 && errno == EINTR) {
                }
                errno = reason;
                status = failure();
            }
            process->pid = static_cast<std::uint32_t>(pid);
        }
        ::close(report[0]);
    }
    SDL_free(rooms);
    SDL_free(argv);
    SDL_free(environment);
    SDL_free(path);
    return status;
}

void native_wait(Process* process) {
    const pid_t pid = static_cast<pid_t>(process->pid);
    siginfo_t info;
    // First without taking it: until it is marked ended its id must stay its
    // own, or native_kill could end another program.
    while (::waitid(P_PID, static_cast<id_t>(pid), &info, WEXITED | WNOWAIT) < 0 && errno == EINTR) {
    }
    SDL_LockMutex(lock);
    int status = 0;
    ::waitpid(pid, &status, 0);
    process->exitCode = WIFEXITED(status) ? WEXITSTATUS(status) : 0;
    process->signal = WIFSIGNALED(status) ? WTERMSIG(status) : 0;
    process->ended = true;
    SDL_BroadcastCondition(changed);
    SDL_UnlockMutex(lock);
}

void native_kill(Process* process) {
    ::kill(static_cast<pid_t>(process->pid), SIGKILL);
}

void native_forget(Process*) {}

int native_pipe(Native* in, Native* out) {
    int ends[2];
    if (make_pipe(ends) != 0) {
        return failure();
    }
    *in = ends[0];
    *out = ends[1];
    return 0;
}

int native_terminal(Pipe** master, Pipe** slave) {
    const int ours = ::posix_openpt(O_RDWR | O_NOCTTY);
    if (ours < 0) {
        return failure();
    }
    keep_from_children(ours);
    const char* name = ::grantpt(ours) == 0 && ::unlockpt(ours) == 0 ? ::ptsname(ours) : nullptr;
    const int theirs = name ? ::open(name, O_RDWR | O_NOCTTY | O_CLOEXEC) : -1;
    if (theirs < 0) {
        const int status = failure();
        ::close(ours);
        return status;
    }
    *master = pipe_new(ours, ours);
    *slave = pipe_new(theirs, theirs);
    if (!*master || !*slave) {
        ::close(ours);
        ::close(theirs);
        SDL_free(*master);
        SDL_free(*slave);
        return -kNoMemory;
    }
    (*slave)->terminal = *master;
    ++(*master)->references;
    return 0;
}

int native_terminal_size(Pipe* master, int rows, int columns) {
    struct winsize size = {};
    size.ws_row = static_cast<unsigned short>(rows);
    size.ws_col = static_cast<unsigned short>(columns);
    return ::ioctl(static_cast<int>(master->in), TIOCSWINSZ, &size) == 0 ? 0 : failure();
}

void native_hang_up(Pipe* master) {
    // The foreground job hears it now; the shell when the master closes.
    SDL_LockMutex(lock);
    pid_t group = 0;
    if (master->in != kNoNative && !master->ended &&
        ::ioctl(static_cast<int>(master->in), TIOCGPGRP, &group) == 0 && group > 1) {
        ::kill(-group, SIGHUP);
    }
    SDL_UnlockMutex(lock);
}

std::int64_t native_read(Pipe* pipe, void* buffer, std::size_t count) {
    for (;;) {
        struct pollfd fds[2] = { { static_cast<int>(pipe->in), POLLIN, 0 },
                                 { static_cast<int>(pipe->wake[0]), POLLIN, 0 } };
        if (::poll(fds, 2, -1) < 0) {
            if (errno == EINTR) {
                continue;
            }
            return failure();
        }
        if (fds[1].revents != 0) {
            return 0;       // closed here
        }
        const ssize_t got = ::read(static_cast<int>(pipe->in), buffer, count);
        if (got >= 0) {
            return got;
        }
        if (errno != EINTR && errno != EAGAIN) {
            return failure();   // EIO from a terminal: its last program has gone
        }
    }
}

std::int64_t native_write(Pipe* pipe, const void* buffer, std::uint64_t count) {
    ssize_t put;
    do {
        put = ::write(static_cast<int>(pipe->out), buffer, count);
    } while (put < 0 && errno == EINTR);
    return put >= 0 ? put : failure();
}

bool native_wakeable(Pipe* pipe) {
    return pipe->wake[0] != kNoNative || native_pipe(&pipe->wake[0], &pipe->wake[1]) == 0;
}

void native_stop_reading(Pipe* pipe) {
    const char byte = 0;
    const ssize_t put = ::write(static_cast<int>(pipe->wake[1]), &byte, 1);
    (void)put;
}

void native_free(Pipe* pipe) {
    if (pipe->out == pipe->in) {
        pipe->out = kNoNative;
    }
    close_native(&pipe->in);
    close_native(&pipe->out);
    close_native(&pipe->wake[0]);
    close_native(&pipe->wake[1]);
}

Native native_of(int fd) {
    return fd;
}

}  // namespace host

#endif
