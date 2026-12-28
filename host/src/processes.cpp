// Programs started from a program: pipes and terminals between them, waiting
// for them, ending them. The system's part is in processes_posix.cpp and
// processes_windows.cpp.
//
// What another program writes is read by a thread per pipe or terminal into a
// buffer here, so that one wait (poll) covers it, windows and sockets alike on
// every system. A pipe nobody has asked to read is left alone: its end may
// yet be given to another program.

#include "host.hpp"

namespace host {

namespace {

constexpr int kBuffer = 64 * 1024;

int SDLCALL read_pipe(void* raw) {
    Pipe* pipe = static_cast<Pipe*>(raw);
    char chunk[4096];
    for (;;) {
        const std::int64_t got = native_read(pipe, chunk, sizeof(chunk));
        SDL_LockMutex(lock);
        if (got <= 0) {
            break;
        }
        for (std::int64_t done = 0; done < got && !pipe->closed;) {
            if (pipe->count == kBuffer) {
                SDL_WaitCondition(changed, lock);
                continue;
            }
            pipe->buffer[(pipe->first + pipe->count) % kBuffer] = chunk[done++];
            ++pipe->count;
        }
        SDL_BroadcastCondition(changed);
        SDL_UnlockMutex(lock);
    }
    pipe->ended = true;
    SDL_BroadcastCondition(changed);
    SDL_UnlockMutex(lock);
    pipe_release(pipe);
    return 0;
}

int SDLCALL wait_process(void* raw) {
    Process* process = static_cast<Process*>(raw);
    native_wait(process);       // sets ended, exitCode and signal, with the lock held
    // Windows: its terminal is at the end with it, once told. Elsewhere the
    // terminal notices by itself, and nothing here may keep it open.
    if (process->terminal) {
        native_hang_up(process->terminal);
        pipe_release(process->terminal);
    }
    process_release(process);
    return 0;
}

}  // namespace

Pipe* pipe_new(Native in, Native out) {
    Pipe* pipe = static_cast<Pipe*>(SDL_calloc(1, sizeof(Pipe)));
    if (pipe) {
        pipe->references = 1;
        pipe->in = in;
        pipe->out = out;
        pipe->wake[0] = pipe->wake[1] = kNoNative;
    }
    return pipe;
}

void pipe_retain(Pipe* pipe) {
    SDL_LockMutex(lock);
    ++pipe->references;
    SDL_UnlockMutex(lock);
}

void pipe_release(Pipe* pipe) {
    SDL_LockMutex(lock);
    const bool last = --pipe->references == 0;
    SDL_UnlockMutex(lock);
    if (last) {
        native_free(pipe);
        if (pipe->terminal) {
            pipe_release(pipe->terminal);
        }
        SDL_free(pipe->buffer);
        SDL_free(pipe);
    }
}

bool pipe_start(Pipe* pipe) {
    if (pipe->started || pipe->in == kNoNative) {
        return pipe->started;
    }
    pipe->buffer = static_cast<char*>(SDL_malloc(kBuffer));
    if (!pipe->buffer || !native_wakeable(pipe)) {
        return false;
    }
    ++pipe->references;
    SDL_Thread* thread = SDL_CreateThread(read_pipe, "pipe", pipe);
    if (!thread) {
        --pipe->references;
        return false;
    }
    SDL_DetachThread(thread);
    pipe->started = true;
    return true;
}

std::int64_t pipe_read(Pipe* pipe, void* buffer, std::uint64_t count) {
    SDL_LockMutex(lock);
    std::int64_t got = 0;
    if (!pipe_start(pipe)) {
        got = -kBadHandle;
    } else {
        while (count > 0 && pipe->count == 0 && !pipe->ended && !pipe->closed) {
            SDL_WaitCondition(changed, lock);
        }
        while (pipe->count > 0 && static_cast<std::uint64_t>(got) < count) {
            static_cast<char*>(buffer)[got++] = pipe->buffer[pipe->first];
            pipe->first = (pipe->first + 1) % kBuffer;
            --pipe->count;
        }
        SDL_BroadcastCondition(changed);    // the reader may be waiting for room
    }
    SDL_UnlockMutex(lock);
    return got;
}

void pipe_close(Pipe* pipe) {
    SDL_LockMutex(lock);
    pipe->closed = true;
    const bool reading = pipe->console || (pipe->started && !pipe->ended);
    SDL_BroadcastCondition(changed);
    SDL_UnlockMutex(lock);
    if (reading) {
        native_stop_reading(pipe);
    }
    pipe_release(pipe);
}

void process_release(Process* process) {
    SDL_LockMutex(lock);
    const bool last = --process->references == 0;
    SDL_UnlockMutex(lock);
    if (last) {
        native_forget(process);
        SDL_free(process);
    }
}

int process_start(const Launch& launch, Process** out) {
    char program[kMaxPath];
    bool ours = false;
    if (!find_program(launch.path, program, sizeof(program), &ours)) {
        return -kNoEntry;
    }
    Process* process = static_cast<Process*>(SDL_calloc(1, sizeof(Process)));
    if (!process) {
        return -kNoMemory;
    }
    process->references = 2;    // the caller's and the waiting thread's
    const int status = native_start(launch, program, ours, process);
    if (status < 0) {
        SDL_free(process);
        return status;
    }
    for (const Stdio& stdio : launch.stdio) {
        if (stdio.pipe && stdio.pipe->terminal && stdio.pipe->terminal->console && !process->terminal) {
            process->terminal = stdio.pipe->terminal;
            pipe_retain(process->terminal);
        }
    }
    *out = process;
    SDL_Thread* thread = SDL_CreateThread(wait_process, "child", process);
    if (thread) {
        SDL_DetachThread(thread);
    } else {
        log("nothing waits for process %u: %s", process->pid, SDL_GetError());
    }
    return 0;
}

// The program a Zandex path names: an app's (/Apps/Notepad/notepad.app is
// notepad beside this program), one of /bin's by its name, or that file.
bool find_program(const char* path, char* out, std::size_t size, bool* ours) {
    if (!path || !path[0]) {
        return false;
    }
    const char* name = SDL_strrchr(path, '/');
    name = name ? name + 1 : path;
    const std::size_t length = SDL_strlen(name);
    const char* rest = nullptr;
    const bool app = length > 4 && SDL_strcmp(name + length - 4, ".app") == 0 && below(path, "/Apps", &rest);
    const bool bin = below(path, "/bin", &rest) || below(path, "/usr/bin", &rest);
    *ours = true;
    if (app || bin) {
        const char* base = SDL_GetBasePath();
        SDL_snprintf(out, size, "%s%.*s%s", base ? base : "./", static_cast<int>(app ? length - 4 : length), name,
                     kProgramSuffix);
        if (native_can_run(out)) {
            return true;
        }
    }
    *ours = false;
    return (resolve_path(path, out, size) && native_can_run(out)) || (bin && native_search(name, out, size));
}

// A path of this program's view given to a program of the system's.
const char* native_argument(const char* argument, char* room, std::size_t size) {
    return argument[0] == '/' && resolve_path(argument, room, size) ? room : argument;
}

}  // namespace host
