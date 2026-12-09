#include <ui/menu.hpp>
#include <ui/shadow.hpp>
#include <ui/theme.hpp>
#include <ui/window.hpp>

namespace ui {

namespace {
constexpr int kPad = 6;
constexpr int kItem = 32;
constexpr int kSeparator = 9;
constexpr int kWidth = 220;
}  // namespace

Menu::Menu(Window* window) : Control(window) { set_visible(false); }

Menu& Menu::clear() {
    count_ = 0;
    hover_ = -1;
    return *this;
}

Menu& Menu::add(const char* text, const Image* icon, bool danger, bool enabled) {
    if (count_ >= 12) return *this;
    Item& it = items_[count_++];
    std::size_t n = 0;
    for (; text[n] && n + 1 < sizeof(it.text); ++n) it.text[n] = text[n];
    it.text[n] = 0;
    it.icon = icon;
    it.danger = danger;
    it.enabled = enabled;
    it.separator = false;
    return *this;
}

Menu& Menu::add_separator() {
    if (count_ >= 12) return *this;
    items_[count_++] = { {}, nullptr, false, false, true };
    return *this;
}

int Menu::item_top(int i) const {
    int y = kPad;
    for (int k = 0; k < i; ++k) y += items_[k].separator ? kSeparator : kItem;
    return y;
}

int Menu::height() const { return item_top(count_) + kPad; }

int Menu::item_at(int y) const {
    for (int i = 0; i < count_; ++i) {
        if (items_[i].separator) continue;
        const int top = item_top(i);
        if (y >= top && y < top + kItem) return i;
    }
    return -1;
}

void Menu::open_at(Point at, bool alignRight) {
    Window* w = window();
    const Size size = w->client_size();
    int x = alignRight ? at.x - kWidth : at.x;
    int y = at.y;
    const int h = height();
    if (x + kWidth > size.width - 4) x = size.width - 4 - kWidth;
    if (x < 4) x = 4;
    if (y + h > size.height - 4) y = size.height - 4 - h;
    if (y < 4) y = 4;
    set_bounds({ x, y, kWidth, h });
    hover_ = -1;
    w->open_popup(this);
}

void Menu::paint(Canvas& canvas) {
    const Theme& t = theme();
    const Rect all = { 0, 0, bounds().width, bounds().height };
    canvas.fill_rounded(all, 10, t.color("overlay/bg", t.window));
    canvas.frame(all, t.color("overlay/border", t.border), 1, 10);
    for (int i = 0; i < count_; ++i) {
        const Item& it = items_[i];
        const int top = item_top(i);
        if (it.separator) {
            canvas.fill({ kPad, top + kSeparator / 2, all.width - 2 * kPad, 1 }, t.divider);
            continue;
        }
        if (i == hover_ && it.enabled) canvas.fill_rounded({ kPad, top, all.width - 2 * kPad, kItem }, 6, t.subtle);
        const Color ink = !it.enabled ? t.textDisabled : it.danger ? t.danger : t.text;
        if (it.icon && it.icon->valid()) canvas.image(*it.icon, Point { 16, top + (kItem - 16) / 2 });
        canvas.text({ 42, top, all.width - 50, kItem }, it.text, t.font(), ink, AlignLeft | AlignMiddle);
    }
}

void Menu::mouse_move(const MouseEvent& mouse) {
    const int h = item_at(mouse.y);
    if (h != hover_) {
        hover_ = h;
        invalidate();
    }
}

void Menu::mouse_leave() {
    hover_ = -1;
    invalidate();
}

void Menu::choose(int i) {
    if (i < 0 || i >= count_ || items_[i].separator || !items_[i].enabled) return;
    window()->close_popup();
    set_visible(false);
    if (on_choose) on_choose(i);
}

void Menu::mouse_up(const MouseEvent& mouse) {
    if (mouse.button == MouseLeft) choose(item_at(mouse.y));
}

bool Menu::key_down(const KeyEvent& key) {
    auto step = [this](int dir) {
        int i = hover_;
        for (int n = 0; n < count_; ++n) {
            i = (i + dir + count_) % count_;
            if (!items_[i].separator && items_[i].enabled) break;
        }
        hover_ = i;
        invalidate();
    };
    switch (key.key) {
    case std::KeyDown: step(1); return true;
    case std::KeyUp: step(-1); return true;
    case std::KeyEnter:
    case std::KeypadEnter: choose(hover_); return true;
    case std::KeyEscape:
        window()->close_popup();
        set_visible(false);
        return true;
    default: return false;
    }
}

}  // namespace ui
