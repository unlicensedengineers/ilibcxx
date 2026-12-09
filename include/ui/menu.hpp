#pragma once

#include <ui/controls.hpp>

namespace ui {

// A menu over the window (Figma's context menus: the overlay card, 32 px
// items with a 16 px icon, a line between groups, a red item for what
// deletes). Opened at a point; Up/Down and Enter, Escape or a press
// elsewhere close it.
class Menu : public Control {
public:
    explicit Menu(Window* window);
    Menu& clear();
    Menu& add(const char* text, const Image* icon = nullptr, bool danger = false, bool enabled = true);
    Menu& add_separator();
    // Opens with its top-left at `at` (window coordinates), kept on screen;
    // `alignRight` puts its right edge there instead.
    void open_at(Point at, bool alignRight = false);

    Callback<void(int)> on_choose;

protected:
    void paint(Canvas& canvas) override;
    void mouse_move(const MouseEvent& mouse) override;
    void mouse_leave() override;
    void mouse_up(const MouseEvent& mouse) override;
    bool key_down(const KeyEvent& key) override;
    bool focusable() const override { return true; }

private:
    struct Item {
        char text[48];
        const Image* icon;
        bool danger;
        bool enabled;
        bool separator;
    };
    int item_at(int y) const;
    int item_top(int i) const;
    int height() const;
    void choose(int i);

    Item items_[12] = {};
    int count_ = 0;
    int hover_ = -1;
};

}  // namespace ui
