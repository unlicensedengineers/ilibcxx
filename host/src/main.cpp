// The program's start on another system: SDL's main (WinMain on Windows)
// here, and the app's main (renamed by app_main.hpp) on a thread of its own.

#include "host.hpp"

#include <SDL3/SDL_main.h>

#include <stdlib.h>

int zandex_app_main(int argc, char** argv);

namespace {

struct Program {
    int argc;
    char** argv;
};

// Set once the app's main has returned, so that its thread is about to end.
SDL_AtomicInt gReturned;

int SDLCALL run_program(void* raw) {
    const Program& program = *static_cast<Program*>(raw);
    const int code = zandex_app_main(program.argc, program.argv);
    SDL_SetAtomicInt(&gReturned, 1);
    host::windows_stop(code);
    return 0;
}

}  // namespace

namespace host {

void quit(int code) {
    windows_stop(code);
    for (;;) {
        SDL_Delay(1000);    // until the main thread ends the process
    }
}

}  // namespace host

int main(int argc, char** argv) {
    host::prepare_environment();
    // Closing a window asks its program, once.
    SDL_SetHint(SDL_HINT_QUIT_ON_LAST_WINDOW_CLOSE, "0");
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        host::log("no display: %s", SDL_GetError());
        return 1;
    }
    host::find_system_root();
    host::kernel_start();
    host::settings_start();
    host::windows_start();

    Program program = { argc, argv };
    const SDL_PropertiesID properties = SDL_CreateProperties();
    SDL_SetPointerProperty(properties, SDL_PROP_THREAD_CREATE_ENTRY_FUNCTION_POINTER,
                           reinterpret_cast<void*>(&run_program));
    SDL_SetPointerProperty(properties, SDL_PROP_THREAD_CREATE_USERDATA_POINTER, &program);
    SDL_SetStringProperty(properties, SDL_PROP_THREAD_CREATE_NAME_STRING, "app");
    // A main thread's worth: apps keep whole pages of rows on the stack.
    SDL_SetNumberProperty(properties, SDL_PROP_THREAD_CREATE_STACKSIZE_NUMBER, 8 * 1024 * 1024);
    SDL_Thread* thread = SDL_CreateThreadWithProperties(properties);
    SDL_DestroyProperties(properties);
    if (!thread) {
        host::log("the program did not start: %s", SDL_GetError());
        return 1;
    }
    const int code = host::windows_run();
    if (SDL_GetAtomicInt(&gReturned) != 0) {
        SDL_WaitThread(thread, nullptr);    // it uses SDL to its very end
    }
    SDL_Quit();
    // Not return: a thread of the program may still be using its statics.
    _Exit(code);
}
