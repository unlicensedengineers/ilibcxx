# The UI library on Windows, Linux and macOS

`ui::` apps, unchanged, as programs of another system. The library and the app
are compiled from the same sources and with the same libinstant headers as for
Zandex; what differs is underneath. Every request to the system goes through
`_syscall_impl` (`<syscall.hpp>`), and here that function is ordinary code that
does what the kernel, the compositor and settings-manager do, on SDL 3.

| | |
|---|---|
| Windows 10/11 x64 | builds and runs |
| Linux x86_64, X11 and Wayland | builds and runs |
| macOS | written for, not yet built or run on a Mac |
| ARM (Apple silicon) | compiles; `arm/emmintrin.h` stands in for the few SSE2 calls |

## Building

Needs Clang (18 or later; the library uses its extensions), CMake 3.24 and
Ninja. SDL 3.4.22 is downloaded and linked in (`-DZANDEX_SYSTEM_SDL=ON` uses an
installed one). On Linux SDL wants the X11 and Wayland development packages:
`libx11-dev libxext-dev libxcursor-dev libxi-dev libxfixes-dev libxrandr-dev
libxss-dev libxtst-dev libxkbcommon-dev libwayland-dev wayland-protocols
libegl-dev`, and for sound `libasound2-dev libpulse-dev`. On Windows, run it from a Visual Studio x64 command prompt.

The desktop's apps, from the iUserApps repository:

    cmake -S host -B build-host -G Ninja -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++
    cmake --build build-host
    ctest --test-dir build-host

An app of your own:

    add_subdirectory(path/to/ilibcxx/host zandex)
    zandex_add_host_app(my-app src/main.cpp)
    # and for other apps to find it as /Apps/MyApp (its folder, app.json, icon):
    zandex_add_host_app(my-app src/main.cpp BUNDLE MyApp ${CMAKE_CURRENT_SOURCE_DIR}/app.json star)

The fonts and icons come from the Zandex repository's `assets`, found by itself
when this is its submodule, else given as `-DZANDEX_ASSETS_DIR`. They are copied
to `System/` beside the programs, which has to travel with them.

## What an app finds

- **Windows** are the system's own, title bar included, at the display's scale.
- **Paths** are `/`-paths. `/System` and `/Apps` are beside the program, and on
  Windows `HOME` is `/Users/<name>`, `/XTDrives/C/...` is a drive and `/tmp` the
  temporary folder.
- **Settings** (`is_get`, `is_set`) are kept in `settings.conf` in the user's
  application data folder. They belong to these programs, not to the system.
- **The theme** follows the system's light or dark, unless there is a
  `~/.config/theme.json`.
- **The clipboard** is the system's, for text.
- **Sound** (`ia_*`) plays on the system's output, mixed by the system.
- **Programs** (`std::spawn`, `zdex_spawn*`, pipes, waiting, ending children) are
  real processes. `/Apps/X/y.app` is the program `y` beside this one, `/bin/NAME`
  one beside it or else the system's own by that name (Windows has `curl`).
- **Terminals** (`zdex_pty_*`) are the system's: a pty, or a pseudoconsole on
  Windows. There `/bin/bash` is PowerShell, or what `ZANDEX_SHELL` names.
- **Sockets** are IPv4, TCP and UDP. No name lookup: libinstant's `getaddrinfo`
  has none on Zandex either; Weather uses `curl`.
- Files, threads, futexes, timers, `poll` and event queues work as on Zandex.

Not there: `fork` and `exec`, AF_UNIX and IPv6 sockets, recording what plays
(`ia_open_monitor`), desktop notifications, clipboard history, and what
manages the system itself. Such a call fails with
`-ENOSYS` and is named once on stderr.

On Windows what a program moves into `~/.local/share/Trash/files` goes to the
Recycle Bin.

`ZANDEX_START_DIR` is the folder a terminal's shell starts in on Windows (else
`HOME`), `ZANDEX_SCALE` (0.5 to 8) overrides the scale, `ZANDEX_DATA` the settings
folder, `ZANDEX_ROOT` the folder that has `System/`.

## The sources

`kernel.cpp` is the system calls, `windows.cpp` the compositor's part,
`settings.cpp` settings-manager's, `audio.cpp` audio-manager's, `processes*.cpp` programs,
pipes and terminals, `sockets.cpp` sockets, `paths.cpp` and `files_*.cpp` the file
system. They are compiled with the host's headers; `support.cpp`, the library
and the app with libinstant's. **Keep the two apart**: libinstant's `std::` has
the names of the host's C++ library and other contents, so the first group uses
no C++ library at all, only C and SDL.

SDL wants the main thread, so the app's `main` (renamed by `app_main.hpp`) runs
on a second one and what touches a window is handed over.
