// What the host runtime promises, asked the way an app asks: through
// libinstant's headers and a ui::Window. Runs without a display
// (SDL_VIDEO_DRIVER=dummy); exits with the number of failed checks.

#include <cstdio.hpp>
#include <cstring.hpp>
#include <fcntl.h>
#include <instantos/accounts.h>
#include <instantos/audio.h>
#include <instantos/paths.h>
#include <instantos/settings.h>
#include <poll.h>
#include <netinet/in.h>
#include <stdlib.h>
#include <syscall.hpp>
#include <timezone.hpp>
#include <ui/clipboard.hpp>
#include <ui/ui.hpp>
#include <zandex/process.h>
#include <zandex/pty.h>

namespace {

int gFailed = 0;
int gChecks = 0;

void check(bool ok, const char* what) {
    ++gChecks;
    if (!ok) {
        ++gFailed;
        char line[256];
        const int n = std::snprintf(line, sizeof(line), "FAILED: %s\n", what);
        std::write(std::STDOUT_HANDLE, line, static_cast<std::uint64_t>(n));
    }
}

bool same(const char* a, const char* b) { return std::strcmp(a, b) == 0; }
bool contains(const char* text, const char* part) {
    const std::size_t n = std::strlen(part);
    for (; *text; ++text) {
        if (std::strncmp(text, part, n) == 0) return true;
    }
    return false;
}
#define CHECK(condition) check((condition), #condition)

void test_files() {
    char base[200];
    std::snprintf(base, sizeof(base), "/tmp/zandex-host-test-%d", static_cast<int>(std::getpid()));
    char a[260];
    char b[260];
    std::snprintf(a, sizeof(a), "%s/one \xC3\xA9.txt", base);
    std::snprintf(b, sizeof(b), "%s/two.txt", base);
    const std::uint64_t failed = static_cast<std::uint64_t>(-1);

    CHECK(std::mkdir(base) == 0);
    CHECK(std::mkdir(base) == failed);
    CHECK(std::open(a, O_RDONLY) == failed);
    std::Handle file = std::open(a, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    CHECK(file != failed);
    CHECK(std::write(file, "line\r\n\x1A" "end", 10) == 10);   // binary: nothing is translated
    CHECK(std::close(file) == 0);
    CHECK(std::close(file) == failed);

    std::Stat stat = {};
    CHECK(std::stat(a, &stat) == 0 && stat.st_size == 10 && (stat.st_mode & 0170000) == 0100000);
    CHECK(std::stat(base, &stat) == 0 && (stat.st_mode & 0170000) == 0040000);
    CHECK(stat.st_mtime + 3600 > std::getunixtime() && stat.st_mtime < std::getunixtime() + 3600);

    char text[32] = {};
    file = std::open(a, O_RDONLY);
    CHECK(std::seek(file, 4, 0) == 4);
    CHECK(std::read(file, text, sizeof(text)) == 6 && std::memcmp(text, "\r\n\x1A" "end", 6) == 0);
    CHECK(std::read(file, text, sizeof(text)) == 0);
    std::close(file);

    // A rename replaces what is there.
    file = std::open(b, O_WRONLY | O_CREAT, 0644);
    std::close(file);
    const auto number = static_cast<std::uint64_t>(std::Syscall::Rename);
    CHECK(_syscall_impl(number, reinterpret_cast<std::uint64_t>(a), reinterpret_cast<std::uint64_t>(b)) == 0);
    std::DirEntry entries[8];
    CHECK(std::readdir(base, entries, 8) == 1 && same(entries[0].name, "two.txt") &&
          entries[0].type == std::FileType::Regular);
    CHECK(std::readdir(b, entries, 8) == failed);
    CHECK(std::rmdir(base) == failed);     // not empty
    CHECK(std::unlink(b) == 0);
    CHECK(std::rmdir(base) == 0);
    CHECK(std::stat(base, &stat) == failed);

    CHECK(std::stat(INSTANTOS_FONTS_DIR "Inter-Regular.ttf", &stat) == 0);
    CHECK(std::stat(INSTANTOS_THEMES_DIR "Aster.json", &stat) == 0);
    CHECK(std::stat("/System/Assets-not", &stat) == failed);
    CHECK(std::readdir("/", entries, 8) != failed);
    const char* home = getenv("HOME");
    CHECK(home && home[0] == '/' && std::stat(home, &stat) == 0 && (stat.st_mode & 0170000) == 0040000);
}

void test_settings() {
    char value[IS_VALUE_MAX];
    CHECK(is_get("test.none", value, sizeof(value)) == IS_ERR_NOT_FOUND);
    const std::int32_t before = is_sequence();
    CHECK(is_set("test.name", "a=b c") == IS_OK);
    CHECK(is_sequence() != before);
    CHECK(is_get("test.name", value, sizeof(value)) == 5 && same(value, "a=b c"));
    CHECK(is_set("test.name", "two\nlines") == IS_ERR_INVALID);
    CHECK(is_set("test.na", "shorter key") == IS_OK && is_set("test.name2", "longer key") == IS_OK);
    CHECK(is_get("test.name", value, sizeof(value)) == 5);
    CHECK(is_set_int("test.number", -42) == IS_OK && is_get_int("test.number", 0) == -42);
    CHECK(is_push("test.list", "a", 3) == IS_OK && is_push("test.list", "b", 3) == IS_OK &&
          is_push("test.list", "c", 3) == IS_OK && is_push("test.list", "a", 3) == IS_OK);
    char list[256];
    CHECK(is_list("test.list.", list, sizeof(list)) == 3 &&
          same(list, "test.list.0=a\ntest.list.1=c\ntest.list.2=b\n"));
    CHECK(is_push("test.list", "d", 3) == IS_OK && is_list("test.list.", list, sizeof(list)) == 3 &&
          same(list, "test.list.0=d\ntest.list.1=a\ntest.list.2=c\n"));
    CHECK(is_delete("test.none") == IS_ERR_NOT_FOUND);
    CHECK(is_delete_prefix("test.") == IS_OK && is_list("test.", list, sizeof(list)) == 0);
    CHECK(is_get("time.zone", value, sizeof(value)) != IS_ERR_NO_SERVICE);

    ac_account me = {};
    CHECK(ac_me(&me) == 0 && me.name[0] >= 'a' && me.name[0] <= 'z' && me.home[0] == '/');
}

int gThreadSum = 0;
volatile int gWord = 0;

void test_waiting() {
    const std::uint64_t start = std::gettime();
    std::sleep(30);
    CHECK(std::gettime() - start >= 29);
    CHECK(std::futex_wait(&gWord, 1) == -11);
    CHECK(std::futex_wait(&gWord, 0, 20000000) == -110);
    const std::ThreadHandle thread = std::thread_create([](void* argument) {
        std::sleep(20);
        gThreadSum += *static_cast<int*>(argument);
        __atomic_store_n(&gWord, 1, __ATOMIC_SEQ_CST);
        std::futex_wake(&gWord, 1);
    }, &gChecks);
    const int expected = gChecks;
    while (__atomic_load_n(&gWord, __ATOMIC_SEQ_CST) == 0) {
        std::futex_wait(&gWord, 0);
    }
    CHECK(std::thread_join(thread) == 0 && gThreadSum == expected);

    const std::Handle queue = std::queue_create();
    std::PollFD poll = { static_cast<std::int64_t>(queue), POLLIN, 0 };
    CHECK(std::poll(&poll, 1, 0) == 0);
    std::Event event = {};
    event.type = std::EventType::Key;
    event.key.keycode = std::KeyQ;
    CHECK(std::event_push(queue, &event) == 0);
    CHECK(std::poll(&poll, 1, std::kPollForever) == 1 && poll.revents == POLLIN);
    std::Event got = {};
    CHECK(std::event_poll(queue, &got) == 0 && got.key.keycode == std::KeyQ);
    CHECK(std::event_poll(queue, &got) != 0);
    std::close(queue);
    CHECK(std::poll(&poll, 1, 0) == 1 && poll.revents == POLLNVAL);
    CHECK(_syscall_impl(static_cast<std::uint64_t>(std::Syscall::Fork)) == static_cast<std::uint64_t>(-38));
}

// ---- other programs: this one again, as a child (main) --------------------------------

constexpr const char* kSelf = "/bin/runtime-test";     // a program beside this one
constexpr std::uint64_t kFail = static_cast<std::uint64_t>(-1);
const char* const kArguments[] = { kSelf, "echo", "", "two words", "a\"quote\\", "end\\ \\", "caf\xC3\xA9", "/c", nullptr };

void say(const char* text) { std::write(std::STDOUT_HANDLE, text, std::strlen(text)); }

int run_child(int argc, char** argv) {
    if (same(argv[1], "echo")) {        // the arguments, the environment, what comes in
        for (int i = 2; i < argc; ++i) {
            say(argv[i]);
            say("|");
        }
        const char* set = getenv("ZANDEX_TEST");
        say(set ? set : "(none)");
        say(getenv("SDL_VIDEO_DRIVER") ? "|kept|" : "|lost|");
        char text[64];
        std::uint64_t n = 0;
        while ((n = std::read(std::STDIN_HANDLE, text, sizeof(text))) != 0 && n != kFail) {
            std::write(std::STDOUT_HANDLE, text, n);
        }
        return 7;
    }
    if (same(argv[1], "terminal")) {
        say("ready>");
        char text[64];
        const std::uint64_t n = std::read(std::STDIN_HANDLE, text, sizeof(text));
        say(n != kFail && n >= 3 && std::memcmp(text, "yes", 3) == 0 ? "[heard]" : "[nothing]");
        return 3;
    }
    if (same(argv[1], "flood")) {       // more than any buffer on the way holds
        static char block[1000];
        for (char& c : block) c = 'x';
        for (int i = 0; i < 300; ++i) std::write(std::STDOUT_HANDLE, block, sizeof(block));
        return 0;
    }
    std::sleep(30000);
    return 0;
}

// Reads `from` until its end, `size` at most, giving up after ten seconds.
std::uint64_t read_all(std::Handle from, char* out, std::uint64_t size, const char* until = nullptr) {
    std::uint64_t length = 0;
    const std::uint64_t start = std::gettime();
    out[0] = '\0';
    while (length + 1 < size && std::gettime() - start < 10000 && !(until && contains(out, until))) {
        std::PollFD poll = { static_cast<std::int64_t>(from), POLLIN, 0 };
        if (std::poll(&poll, 1, 1000) == 0) continue;
        const std::uint64_t n = std::read(from, out + length, size - 1 - length);
        if (n == 0 || n == kFail) break;
        length += n;
        out[length] = '\0';
    }
    return length;
}

void test_programs() {
    static char text[400000];
    std::Handle in[2];
    std::Handle out[2];
    CHECK(std::pipe(in) == 0 && std::pipe(out) == 0);
    std::PollFD poll = { static_cast<std::int64_t>(out[0]), POLLIN, 0 };
    CHECK(std::poll(&poll, 1, 0) == 0);
    const char* const environment[] = { "ZANDEX_TEST=set here", nullptr };
    std::int64_t child = zdex_spawn_stdio(kSelf, kArguments, environment, in[0], out[1], ZDEX_HANDLE_INVALID, nullptr);
    CHECK(child > 0 && zdex_handle_type(static_cast<zdex_handle_t>(child)) == ZDEX_TYPE_PROCESS);
    CHECK(std::write(out[1], "x", 1) == kFail);     // the ends given have moved to the child
    CHECK(std::write(in[1], "sent\n", 5) == 5);
    std::close(in[1]);
    read_all(out[0], text, sizeof(text));
    CHECK(same(text, "|two words|a\"quote\\|end\\ \\|caf\xC3\xA9|/c|set here|kept|sent\n"));
    CHECK(zdex_process_wait_status(static_cast<zdex_handle_t>(child)) == 7 << 8);
    zdex_handle_close(static_cast<zdex_handle_t>(child));
    std::close(out[0]);

    // Waited for by its id, as Weather does.
    const char* const flood[] = { kSelf, "flood", nullptr };
    CHECK(std::pipe(out) == 0);
    child = zdex_spawn_stdio(kSelf, flood, nullptr, ZDEX_HANDLE_INVALID, out[1], ZDEX_HANDLE_INVALID, nullptr);
    std::sleep(200);
    CHECK(read_all(out[0], text, sizeof(text)) == 300000);
    CHECK(zdex_process_wait_status(static_cast<zdex_handle_t>(child)) == 0);
    zdex_handle_close(static_cast<zdex_handle_t>(child));
    std::close(out[0]);

    const char* const sleeper[] = { kSelf, "sleep", nullptr };
    int status = 0;
    const std::uint64_t pid = std::spawn(kSelf, sleeper);
    CHECK(pid != kFail && pid != std::getpid());
    CHECK(std::wait(pid, &status, 1) == 0);
    CHECK(zdex_process_alive(static_cast<std::uint32_t>(pid)) == 1);
    CHECK(zdex_process_end(static_cast<std::uint32_t>(pid)) == 0);
    CHECK(std::wait(pid, &status) == pid && (status & 0x7F) == 9);
    CHECK(std::wait(pid, &status) == kFail);
    CHECK(zdex_process_alive(static_cast<std::uint32_t>(pid)) == 0);

    CHECK(std::spawn("/bin/no-such-program-here") == kFail);
    CHECK(std::spawn("/System/Themes/Aster.json") == kFail);

    // A pipe closed while it is being read lets go of its writer.
    CHECK(std::pipe(out) == 0);
    child = zdex_spawn_stdio(kSelf, flood, nullptr, ZDEX_HANDLE_INVALID, out[1], ZDEX_HANDLE_INVALID, nullptr);
    poll = { static_cast<std::int64_t>(out[0]), POLLIN, 0 };
    CHECK(std::poll(&poll, 1, 10000) == 1);
    std::close(out[0]);
    CHECK(zdex_object_wait_one(static_cast<zdex_handle_t>(child), ZDEX_SIGNAL_TERMINATED,
                               zdex_deadline_after(10000000000ull), nullptr) == 0);
    zdex_handle_close(static_cast<zdex_handle_t>(child));
}

void test_terminal() {
    char text[4096];
    const char* const arguments[] = { kSelf, "terminal", nullptr };
    zdex_handle_t master = 0;
    zdex_handle_t slave = 0;
    CHECK(zdex_pty_create(&master, &slave) == 0);
    CHECK(zdex_pty_set_size(master, 30, 100) == 0);
    std::int64_t child = zdex_spawn_stdio(kSelf, arguments, nullptr, slave, slave, slave, nullptr);
    CHECK(child > 0 && zdex_pty_set_foreground(master, static_cast<zdex_handle_t>(child)) == 0);
    read_all(master, text, sizeof(text), "ready>");
    CHECK(contains(text, "ready>"));
    CHECK(std::write(master, "yes\r", 4) == 4);
    read_all(master, text, sizeof(text));       // to its end, which comes with the child's
    CHECK(contains(text, "[heard]"));
    CHECK(zdex_process_wait_status(static_cast<zdex_handle_t>(child)) == 3 << 8);
    zdex_handle_close(static_cast<zdex_handle_t>(child));
    std::close(master);

    // Closing the terminal ends what runs in it.
    const char* const sleeper[] = { kSelf, "sleep", nullptr };
    CHECK(zdex_pty_create(&master, &slave) == 0);
    child = zdex_spawn_stdio(kSelf, sleeper, nullptr, slave, slave, slave, nullptr);
    std::sleep(300);
    std::close(master);
    CHECK(zdex_object_wait_one(static_cast<zdex_handle_t>(child), ZDEX_SIGNAL_TERMINATED,
                               zdex_deadline_after(15000000000ull), nullptr) == 0);
    zdex_handle_close(static_cast<zdex_handle_t>(child));
}

// ---- sockets ---------------------------------------------------------------------------

template <typename... Args>
std::int64_t call(std::Syscall number, Args... args) {
    return static_cast<std::int64_t>(_syscall_impl(static_cast<std::uint64_t>(number), (std::uint64_t)(args)...));
}

std::uint16_t swapped(std::uint16_t port) { return static_cast<std::uint16_t>(port << 8 | port >> 8); }

void test_sockets() {
    using std::Syscall;
    constexpr std::uint32_t kLoopback = 0x0100007F;     // 127.0.0.1 as it lies in memory
    sockaddr_in address = {};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = kLoopback;
    std::uint32_t length = sizeof(address);
    CHECK(call(Syscall::Socket, AF_INET6, SOCK_STREAM, 0) == -97);
    const std::int64_t listener = call(Syscall::Socket, AF_INET, SOCK_STREAM, 0);
    CHECK(listener > 0 && call(Syscall::Bind, listener, &address, sizeof(address)) == 0);
    CHECK(call(Syscall::Listen, listener, 4) == 0);
    CHECK(call(Syscall::GetSockName, listener, &address, &length) == 0 && length == 16 && address.sin_port != 0 &&
          address.sin_family == AF_INET && address.sin_addr.s_addr == kLoopback);
    std::PollFD poll = { listener, POLLIN, 0 };
    CHECK(std::poll(&poll, 1, 20) == 0);

    static sockaddr_in to;
    static char got[4];
    to = address;
    const std::ThreadHandle other = std::thread_create([](void*) {
        std::sleep(50);     // the wait below is under way
        const std::int64_t client = call(Syscall::Socket, AF_INET, SOCK_STREAM, 0);
        call(Syscall::Connect, client, &to, sizeof(to));
        call(Syscall::Send, client, "ping", 4, 0);
        call(Syscall::Recv, client, got, 4, 0);
        std::close(static_cast<std::Handle>(client));
    });
    CHECK(std::poll(&poll, 1, 5000) == 1 && poll.revents == POLLIN);
    sockaddr_in from = {};
    length = sizeof(from);
    const std::int64_t server = call(Syscall::Accept, listener, &from, &length);
    CHECK(server > 0 && from.sin_addr.s_addr == kLoopback && from.sin_port != 0);
    char text[16] = {};
    CHECK(call(Syscall::Recv, server, text, 4, MSG_PEEK) == 4 && call(Syscall::Recv, server, text, sizeof(text), 0) == 4 &&
          same(text, "ping"));
    CHECK(call(Syscall::Recv, server, text, 4, MSG_DONTWAIT) == -11);
    const int on = 1;
    int value = 0;
    length = sizeof(value);
    CHECK(call(Syscall::SetSockOpt, server, 6, 1, &on, sizeof(on)) == 0 &&
          call(Syscall::GetSockOpt, server, 6, 1, &value, &length) == 0 && value != 0);
    CHECK(std::write(static_cast<std::Handle>(server), "pong", 4) == 4);
    poll = { server, POLLIN, 0 };
    CHECK(std::poll(&poll, 1, 5000) == 1);          // the other end closes
    CHECK(std::read(static_cast<std::Handle>(server), text, sizeof(text)) == 0);
    CHECK(std::thread_join(other) == 0 && std::memcmp(got, "pong", 4) == 0);
    std::close(static_cast<std::Handle>(server));

    // A connection made without waiting.
    std::int64_t client = call(Syscall::Socket, AF_INET, SOCK_STREAM | 04000, 0);
    CHECK((call(Syscall::Fcntl, client, 3) & 04000) != 0);
    const std::int64_t status = call(Syscall::Connect, client, &to, sizeof(to));
    poll = { client, POLLOUT, 0 };
    length = sizeof(value);
    CHECK((status == 0 || status == -115) && std::poll(&poll, 1, 5000) == 1 && (poll.revents & POLLOUT) != 0);
    CHECK(call(Syscall::GetSockOpt, client, SOL_SOCKET, SO_ERROR, &value, &length) == 0 && value == 0);
    CHECK(call(Syscall::Recv, client, text, 4, 0) == -11);
    std::close(static_cast<std::Handle>(client));
    std::close(static_cast<std::Handle>(listener));
    client = call(Syscall::Socket, AF_INET, SOCK_STREAM, 0);
    CHECK(call(Syscall::Connect, client, &to, sizeof(to)) == -111);     // nobody listens now
    std::close(static_cast<std::Handle>(client));

    // Datagrams: whole ones, with their sender.
    const std::int64_t a = call(Syscall::Socket, AF_INET, SOCK_DGRAM, 0);
    const std::int64_t b = call(Syscall::Socket, AF_INET, SOCK_DGRAM, 0);
    address.sin_port = 0;
    CHECK(call(Syscall::Bind, a, &address, sizeof(address)) == 0 && call(Syscall::Bind, b, &address, sizeof(address)) == 0);
    length = sizeof(address);
    call(Syscall::GetSockName, a, &address, &length);
    CHECK(call(Syscall::SendTo, b, "datagram", 8, 0, &address) == 8);
    CHECK(call(Syscall::RecvFrom, a, text, 4, 0, &from) == 4 && std::memcmp(text, "data", 4) == 0);
    length = sizeof(address);
    call(Syscall::GetSockName, b, &address, &length);
    CHECK(from.sin_port == address.sin_port && swapped(from.sin_port) > 1023);
    CHECK(call(Syscall::Recv, a, text, 4, MSG_DONTWAIT) == -11);        // the rest of it is gone
    const std::int64_t wait[2] = { 0, 50000 };
    CHECK(call(Syscall::SetSockOpt, a, SOL_SOCKET, 20, wait, sizeof(wait)) == 0 && call(Syscall::Recv, a, text, 4, 0) == -11);
    std::close(static_cast<std::Handle>(a));
    std::close(static_cast<std::Handle>(b));
    poll = { a, POLLIN, 0 };
    CHECK(std::poll(&poll, 1, 0) == 1 && poll.revents == POLLNVAL);
}

// ---- sound (SDL_AUDIO_DRIVER=dummy: a device that plays into nothing) -------------------

void test_sound() {
    static std::int16_t samples[44100 / 2 * 2];
    ia_stream stream;
    ia_stream second;
    CHECK(ia_open(&stream, 44100, 3, IA_FORMAT_S16, 0) == IA_ERR_INVALID);
    CHECK(ia_open(&stream, 44100, 2, IA_FORMAT_S16, 0) == IA_OK && stream.capacity == 8820 && stream.frame_bytes == 4);
    CHECK(ia_open(&second, 8000, 1, IA_FORMAT_F32, 1000) == IA_OK && second.id != stream.id);
    ia_reply state;
    CHECK(ia_master(IA_KEEP, IA_KEEP, &state) == IA_OK && state.streams == 2 && state.has_device == 1);
    ia_close(&second);
    CHECK(ia_set_volume(&stream, 0.5f, 0) == IA_OK);
    ia_pause(&stream, 1);
    CHECK(ia_write(&stream, samples, 22050, 0) == 8820 && ia_writable(&stream) == 0);
    std::sleep(80);
    CHECK(ia_position(&stream) == 0);       // paused
    ia_pause(&stream, 0);
    const std::uint64_t start = std::gettime();
    CHECK(ia_write(&stream, samples, 22050, 1) == 22050);       // half a second more, at the device's pace
    CHECK(ia_drain(&stream, 5000) == IA_OK && ia_position(&stream) == 30870);
    const std::uint64_t took = std::gettime() - start;
    CHECK(took > 450 && took < 2500);
    ia_close(&stream);
    CHECK(ia_master(IA_KEEP, IA_KEEP, &state) == IA_OK && state.streams == 0);
    ia_device_info device;
    CHECK(ia_device(0, &device) == IA_OK && device.present == 1 && ia_device(1, &device) == IA_ERR_NO_DEVICE);
}

// The drawing half: a rounded shape, text and icons leave their marks.
void test_drawing() {
    static std::uint32_t page[60][120];
    ui::Canvas canvas(&page[0][0], 120, 60, 120);
    canvas.fill({ 0, 0, 120, 60 }, ui::rgb(0xFFFFFF));
    canvas.fill_rounded({ 10, 10, 40, 40 }, 12, ui::rgb(0x2050E0));
    const auto at = [](int x, int y) { return page[y][x] & 0xFFFFFF; };
    CHECK(at(30, 30) == 0x2050E0 && at(5, 5) == 0xFFFFFF && at(10, 10) == 0xFFFFFF);
    int smooth = 0;
    for (int x = 10; x < 22; ++x) {
        smooth += at(x, 12) != 0xFFFFFF && at(x, 12) != 0x2050E0 ? 1 : 0;
    }
    CHECK(smooth > 0);      // the corner's edge is anti-aliased
    canvas.text(60, 40, "Ag", ui::theme().font(), ui::rgb(0x000000));
    int dark = 0;
    for (int y = 0; y < 60; ++y) {
        for (int x = 55; x < 120; ++x) {
            dark += (at(x, y) & 0xFF) < 0x60 ? 1 : 0;
        }
    }
    CHECK(dark > 20);
    ui::Image picture;
    CHECK(picture.load_svg(INSTANTOS_ICONS_DIR "folder.svg", 16, 16) && picture.width() == 16);
    CHECK(picture.load(INSTANTOS_IMAGES_DIR "InstantOS_sapph.png") && picture.width() > 100);
    CHECK(!picture.load("/tmp/no-such-picture.png"));
}

void test_clipboard() {
    const char text[] = "caf\xC3\xA9 \xE2\x9C\x93\nsecond";
    CHECK(ui::clipboard_set(text, sizeof(text) - 1));
    std::size_t length = 0;
    CHECK(same(ui::clipboard_text(&length), text) && length == sizeof(text) - 1);
    CHECK(ui::clipboard_set("x", 1) && same(ui::clipboard_text(&length), "x") && length == 1);
}

// Drives a real ui::Window: events in through its queue, pixels and calls out.
class TestWindow : public ui::Window {
    ui::TextBox box_{this};
    ui::Button button_{this, "Press"};
    int clicks_ = 0;
    int step_ = 0;
    int ticks_ = 0;
    ui::Size sized_ = {};

    void send(const std::Event& event) { std::event_push(event_handle(), &event); }

    void type(std::uint16_t key, const char* text, std::uint16_t modifiers = 0) {
        std::Event event = {};
        event.type = std::EventType::Key;
        event.key.keycode = key;
        event.key.modifiers = modifiers;
        std::strncpy(event.key.text, text, sizeof(event.key.text) - 1);
        send(event);
        event.key.action = std::KeyEventAction::Release;
        event.key.text[0] = '\0';
        send(event);
    }

    void click(int x, int y) {
        std::Event event = {};
        event.type = std::EventType::Pointer;
        event.pointer = { std::PointerEventAction::Move, 0, x, y, 0, 0 };
        send(event);
        event.pointer = { std::PointerEventAction::Button, 1, x, y, 0, 0 };
        send(event);
        event.pointer.buttons = 0;
        send(event);
    }

    void on_create() override {
        CHECK(client_size().width == 400 && client_size().height == 200);
        CHECK(ui::theme().font().valid() && ui::theme().font().width("Zandex") > 20);
        box_.set_bounds({ 10, 10, 200, 32 });
        button_.set_bounds({ 10, 60, 100, 32 });
        button_.on_click = [this] { ++clicks_; };
        box_.focus();
        set_timer(50);
    }

    void on_paint(ui::Canvas& canvas, const ui::Rect& dirty) override {
        Window::on_paint(canvas, dirty);
    }

    void on_size(ui::Size size) override { sized_ = size; }

    void on_timer(int) override {
        ++ticks_;
        switch (step_++) {
        case 0:
            type(std::KeyH, "h");
            type(std::KeyI, "i");
            type(std::KeyNone, "\xC3\xA9");     // an input method's, without a key
            click(50, 75);
            break;
        case 1:
            CHECK(same(box_.text(), "hi\xC3\xA9"));
            CHECK(clicks_ == 1);
            CHECK(_syscall_impl(static_cast<std::uint64_t>(std::Syscall::WindowControl), 0, 17, 0, 500, 300) ==
                  static_cast<std::uint64_t>(-9));
            resize(500, 300);
            break;
        case 2:
            break;      // the resize comes back as an event
        case 3:
            CHECK(sized_.width == 500 && sized_.height == 300);
            CHECK(client_size().width == 500);
            box_.focus();
            type(std::KeyA, "a", std::KeyModifierControl);
            type(std::KeyC, "c", std::KeyModifierControl);
            break;
        case 4: {
            CHECK(same(ui::clipboard_text(), "hi\xC3\xA9"));
            std::Event event = {};
            event.type = std::EventType::Window;
            event.window.action = std::WindowEventAction::CloseRequested;
            send(event);
            break;
        }
        default:
            CHECK(!"the window did not close");
            close();
            break;
        }
    }

    // The window's own handle is the library's; ours is the first one made.
    void resize(int width, int height) {
        for (std::uint64_t slot = 3; slot < 64; ++slot) {
            const std::Handle window = std::make_handle(std::HandleType::Window, slot);
            if (!std::syscall_failed(_syscall_impl(
                    static_cast<std::uint64_t>(std::Syscall::WindowControl), window,
                    static_cast<std::uint64_t>(std::WindowControlAction::RequestResize), 0,
                    static_cast<std::uint64_t>(width), static_cast<std::uint64_t>(height)))) {
                return;
            }
        }
        CHECK(!"no window handle");
    }

    void on_destroy() override { CHECK(ticks_ == 5); }
};

}  // namespace

int main(int argc, char** argv) {
    if (argc > 1) {
        return run_child(argc, argv);
    }
    test_programs();
    test_terminal();
    test_sockets();
    test_sound();
    test_files();
    test_settings();
    test_waiting();
    test_drawing();
    test_clipboard();
    CHECK(ui::run<TestWindow>({ .width = 400, .height = 200, .title = "Runtime test" }) == 0);
    char line[64];
    const int n = std::snprintf(line, sizeof(line), "%d checks, %d failed\n", gChecks, gFailed);
    std::write(std::STDOUT_HANDLE, line, static_cast<std::uint64_t>(n));
    return gFailed;
}
