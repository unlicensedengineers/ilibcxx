// What the host runtime promises, asked the way an app asks: through
// libinstant's headers and a ui::Window. Runs without a display
// (SDL_VIDEO_DRIVER=dummy); exits with the number of failed checks.

#include <cstdio.hpp>
#include <cstring.hpp>
#include <fcntl.h>
#include <instantos/accounts.h>
#include <instantos/paths.h>
#include <instantos/settings.h>
#include <poll.h>
#include <stdlib.h>
#include <syscall.hpp>
#include <timezone.hpp>
#include <ui/clipboard.hpp>
#include <ui/ui.hpp>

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

int main(int, char**) {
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
