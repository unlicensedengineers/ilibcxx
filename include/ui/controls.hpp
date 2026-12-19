#pragma once

// Controls: rectangles inside a window that draw themselves and take input
// (Win32's child windows, without a kernel window each). They form a tree
// under the window; a control is made with its parent (the window or a
// Panel) and lives as long as it is in scope, usually as a member of the
// app's window class:
//
//     class App : public ui::Window {
//         ui::Button ok_{this, "OK"};
//         void on_create() override {
//             ok_.set_bounds({ 8, 8, 80, 30 }).set_anchor(ui::AnchorRight | ui::AnchorBottom);
//             ok_.on_click = [this] { close(); };
//         }
//     };
//
// The window routes input: the mouse to the control under it (a press holds
// it until release), keys to the focused control and then to the window;
// Tab and Shift+Tab move the focus, Enter presses the default button and
// Escape the cancel button.

#include <cstddef.hpp>
#include <cstdint.hpp>
#include <new.hpp>
#include <ui/theme.hpp>
#include <ui/window.hpp>

namespace ui {

// ---- callbacks ---------------------------------------------------------------

// A callable kept by value (a lambda with a few captures); empty until set.
template <typename Signature>
class Callback;

template <typename R, typename... Args>
class Callback<R(Args...)> {
public:
    Callback() = default;
    Callback(const Callback&) = delete;
    Callback& operator=(const Callback&) = delete;
    ~Callback() { reset(); }

    template <typename F>
    Callback& operator=(F function) {
        static_assert(sizeof(F) <= sizeof(storage_), "ui::Callback: the lambda captures too much");
        static_assert(alignof(F) <= alignof(void*), "ui::Callback: over-aligned lambda");
        reset();
        new (storage_) F(static_cast<F&&>(function));
        invoke_ = [](void* self, Args... args) -> R { return (*static_cast<F*>(self))(args...); };
        destroy_ = [](void* self) { static_cast<F*>(self)->~F(); };
        return *this;
    }

    explicit operator bool() const { return invoke_ != nullptr; }
    R operator()(Args... args) const { return invoke_(const_cast<unsigned char*>(storage_), args...); }

    void reset() {
        if (destroy_) {
            destroy_(storage_);
        }
        invoke_ = nullptr;
        destroy_ = nullptr;
    }

private:
    alignas(void*) unsigned char storage_[48] = {};
    R (*invoke_)(void*, Args...) = nullptr;
    void (*destroy_)(void*) = nullptr;
};

// ---- the base ----------------------------------------------------------------

// Which parent edges a control keeps its distance to as the parent resizes
// (WinForms anchors). Left|Right stretches it, Top|Bottom too.
enum Anchor : std::uint32_t {
    AnchorLeft = 1,
    AnchorTop = 2,
    AnchorRight = 4,
    AnchorBottom = 8,
    AnchorAll = 15,
};

// Docked controls take a strip of their parent's remaining space, in the
// order they were made; Fill takes what is left (WinForms docking).
enum class Dock : std::uint8_t { None, Top, Bottom, Left, Right, Fill };

class Control {
public:
    explicit Control(Window* window);
    explicit Control(Control* parent);
    Control(const Control&) = delete;
    Control& operator=(const Control&) = delete;
    virtual ~Control();

    // Where it is in its parent. Setting it also records the distances the
    // anchors keep.
    Control& set_bounds(const Rect& bounds);
    const Rect& bounds() const { return bounds_; }
    Control& set_anchor(std::uint32_t anchor);
    Control& set_dock(Dock dock);
    Control& set_visible(bool visible);
    Control& set_enabled(bool enabled);
    bool visible() const { return visible_; }
    bool enabled() const;

    bool focused() const;
    void focus();
    // Marks the control (or part of it, in its own coordinates) for repaint.
    void invalidate();
    void invalidate(const Rect& rect);

    // Its rectangle in the window's content.
    Rect window_rect() const;
    Window* window() const { return window_; }
    Control* parent() const { return parent_; }
    Control* first_child() const { return firstChild_; }
    Control* next_sibling() const { return next_; }
    // A RadioButton (its group is its siblings).
    virtual bool is_radio() const { return false; }

    // Places the children (anchors and docking) in this control's size; the
    // window does it on every resize.
    void layout();
    // Puts it last among its parent's children: drawn over its siblings and
    // hit before them.
    void bring_to_front();

protected:
    // Paints the control at (0,0)..(width,height) of the canvas.
    virtual void paint(Canvas& canvas);
    virtual bool key_down(const KeyEvent& key) { (void)key; return false; }
    virtual bool char_typed(const char* text) { (void)text; return false; }
    // Mouse positions are in the control's own coordinates.
    virtual void mouse_down(const MouseEvent& mouse) { (void)mouse; }
    virtual void mouse_up(const MouseEvent& mouse) { (void)mouse; }
    virtual void mouse_move(const MouseEvent& mouse) { (void)mouse; }
    virtual void mouse_enter() {}
    virtual void mouse_leave() {}
    virtual bool wheel(int delta) { (void)delta; return false; }
    virtual void focus_changed(bool focused) { (void)focused; }
    virtual bool focusable() const { return false; }
    // Where the window draws the focus ring while the keyboard moves the
    // focus (in the control's coordinates; it may reach past the bounds),
    // and its corner radius. Empty: the control shows focus itself.
    virtual Rect focus_ring(int* radius) const { (void)radius; return {}; }
    // The control's size changed (it may place its own parts).
    virtual void resized() {}
    // A control inside this one took the keyboard focus (a scrolling area
    // brings it into view).
    virtual void child_focused(Control* control) { (void)control; }
    // This control was the window's popup (Window::open_popup) and is closed.
    virtual void popup_closed() {}
    // The theme was read again (light/dark changed): remake whatever was
    // made from its colours (a tinted icon, a scaled copy). The window
    // repaints everything afterwards.
    virtual void theme_changed() {}

    bool hovered() const;
    bool pressed_capture() const;

private:
    friend class Window;

    void attach(Control* parent);
    Control* hit(int x, int y);
    void theme_changed_tree();
    void paint_tree(Canvas& canvas);
    void apply_anchor(const Size& parent);
    void record_anchor();

    Window* window_ = nullptr;
    Control* parent_ = nullptr;
    Control* firstChild_ = nullptr;
    Control* lastChild_ = nullptr;
    Control* next_ = nullptr;
    Control* previous_ = nullptr;
    Rect bounds_ = {};
    std::uint32_t anchor_ = AnchorLeft | AnchorTop;
    Dock dock_ = Dock::None;
    bool visible_ = true;
    bool enabled_ = true;
    // Distances to the parent's right and bottom when the bounds were set.
    int rightGap_ = 0;
    int bottomGap_ = 0;
};

// ---- controls ---------------------------------------------------------------

// Groups controls; can paint a background and a border.
class Panel : public Control {
public:
    using Control::Control;
    Panel& set_background(Color color) { background_ = color; token_ = nullptr; hasBackground_ = true; invalidate(); return *this; }
    // A theme colour (&Theme::panel): follows a change of theme.
    Panel& set_background(ThemeColor token) { token_ = token; hasBackground_ = true; invalidate(); return *this; }
    Panel& set_border(bool border) { border_ = border; invalidate(); return *this; }

protected:
    void paint(Canvas& canvas) override;

private:
    Color background_ = {};
    ThemeColor token_ = nullptr;
    bool hasBackground_ = false;
    bool border_ = false;
};

// One line of text (cut with ".." when it does not fit).
class Label : public Control {
public:
    Label(Window* window, const char* text = "");
    Label(Control* parent, const char* text = "");
    Label& set_text(const char* text);
    const char* text() const { return text_; }
    Label& set_align(std::uint32_t align) { align_ = align; invalidate(); return *this; }
    Label& set_color(Color color) { color_ = color; token_ = nullptr; hasColor_ = true; invalidate(); return *this; }
    // A theme colour (&Theme::textDim): follows a change of theme.
    Label& set_color(ThemeColor token) { token_ = token; hasColor_ = true; invalidate(); return *this; }
    // One of the theme's fonts (theme().fontLabel() ...); the body font by default.
    Label& set_font(const Font* font) { font_ = font; invalidate(); return *this; }

protected:
    void paint(Canvas& canvas) override;

private:
    char text_[160] = {};
    std::uint32_t align_ = AlignLeft | AlignMiddle;
    Color color_ = {};
    ThemeColor token_ = nullptr;
    bool hasColor_ = false;
    const Font* font_ = nullptr;
};

class Button : public Control {
public:
    Button(Window* window, const char* text = "");
    Button(Control* parent, const char* text = "");
    Button& set_text(const char* text);
    const char* text() const { return text_; }
    // An icon, drawn left of the text (or alone, centred); `disabled` is the
    // one shown while the button is disabled. Not copied: they must outlive it.
    Button& set_icon(const Image* icon, const Image* disabled = nullptr);
    // How it looks (Aster's buttons). Standard: an outline that fills when
    // pointed at; Primary: the accent (the window's default button always
    // is); Secondary: the soft accent; Ghost: nothing until pointed at, as
    // set_flat; Danger: a destructive action.
    // Link: deep-accent text, no fill until hovered; Crumb: a breadcrumb's
    // small dim text.
    // OnAccent / GhostOnAccent: on the deep accent (the Store's editor's
    // pick): the light fill with deep-accent text, or light text alone.
    enum class Style : std::uint8_t { Standard, Primary, Secondary, Ghost, Danger, Link, Crumb, OnAccent, GhostOnAccent };
    Button& set_style(Style style) { style_ = style; invalidate(); return *this; }
    Style style() const { return style_; }
    // A toolbar button: no face or border until the pointer is on it.
    Button& set_flat(bool flat) { style_ = flat ? Style::Ghost : Style::Standard; invalidate(); return *this; }
    // Pressed by the mouse, Space or Enter when focused, or Enter (the
    // window's default button) / Escape (its cancel button) anywhere.
    void click();

    Callback<void()> on_click;

protected:
    void paint(Canvas& canvas) override;
    bool key_down(const KeyEvent& key) override;
    void mouse_down(const MouseEvent& mouse) override;
    void mouse_up(const MouseEvent& mouse) override;
    void mouse_move(const MouseEvent& mouse) override;
    void mouse_enter() override { invalidate(); }
    void mouse_leave() override { invalidate(); }
    void focus_changed(bool) override { invalidate(); }
    bool focusable() const override { return true; }
    Rect focus_ring(int* radius) const override;

private:
    char text_[64] = {};
    const Image* icon_ = nullptr;
    const Image* disabledIcon_ = nullptr;
    Style style_ = Style::Standard;
    bool pressed_ = false;   // held down with the pointer still on it
};

class CheckBox : public Control {
public:
    CheckBox(Window* window, const char* text = "");
    CheckBox(Control* parent, const char* text = "");
    CheckBox& set_checked(bool checked);
    bool checked() const { return checked_; }
    CheckBox& set_text(const char* text);

    Callback<void(bool)> on_change;

protected:
    void paint(Canvas& canvas) override;
    bool key_down(const KeyEvent& key) override;
    void mouse_up(const MouseEvent& mouse) override;
    void mouse_enter() override { invalidate(); }
    void mouse_leave() override { invalidate(); }
    void focus_changed(bool) override { invalidate(); }
    bool focusable() const override { return true; }

    Rect focus_ring(int* radius) const override;

private:
    char text_[96] = {};
    bool checked_ = false;
};

// One of a group: choosing it unchecks the others with the same parent.
// The arrows move the choice within the group.
class RadioButton : public Control {
public:
    RadioButton(Window* window, const char* text = "");
    RadioButton(Control* parent, const char* text = "");
    RadioButton& set_checked(bool checked);
    bool checked() const { return checked_; }
    RadioButton& set_text(const char* text);
    bool is_radio() const override { return true; }

    Callback<void(bool)> on_change;

protected:
    void paint(Canvas& canvas) override;
    bool key_down(const KeyEvent& key) override;
    void mouse_up(const MouseEvent& mouse) override;
    void mouse_enter() override { invalidate(); }
    void mouse_leave() override { invalidate(); }
    void focus_changed(bool) override { invalidate(); }
    bool focusable() const override { return true; }
    Rect focus_ring(int* radius) const override;

private:
    void choose();

    char text_[96] = {};
    bool checked_ = false;
};

// On or off, applied at once (a setting); the label is on the left and the
// switch at the right edge, or the switch alone when there is no text.
class Switch : public Control {
public:
    Switch(Window* window, const char* text = "");
    Switch(Control* parent, const char* text = "");
    Switch& set_on(bool on);
    bool on() const { return on_; }
    Switch& set_text(const char* text);

    Callback<void(bool)> on_change;

protected:
    void paint(Canvas& canvas) override;
    bool key_down(const KeyEvent& key) override;
    void mouse_up(const MouseEvent& mouse) override;
    void mouse_enter() override { invalidate(); }
    void mouse_leave() override { invalidate(); }
    void focus_changed(bool) override { invalidate(); }
    bool focusable() const override { return true; }
    Rect focus_ring(int* radius) const override;

private:
    Rect track() const;

    char text_[96] = {};
    bool on_ = false;
};

// One line of editable text: caret, selection (Shift with the keys, or the
// mouse), Home/End, Ctrl+Left/Right by word, Ctrl+A, Ctrl+X/C/V (the
// clipboard), Backspace/Delete.
class TextBox : public Control {
public:
    static constexpr std::size_t kMaxLength = 2047;

    using Control::Control;
    TextBox& set_text(const char* text);
    const char* text() const { return text_; }
    TextBox& set_placeholder(const char* text);
    // An icon inside the field, left of the text (a search box's glass).
    TextBox& set_icon(const Image* icon) { icon_ = icon; invalidate(); return *this; }
    // Taking the focus selects everything (an address field).
    TextBox& set_select_on_focus(bool select) { selectOnFocus_ = select; return *this; }
    // A toolbar field (search, a path): the subtle fill and no border
    // until it has the focus.
    TextBox& set_filled(bool filled) { filled_ = filled; invalidate(); return *this; }
    // Plain: no fill and no frame, the text alone (a document's line, as in
    // Notes); with its own font and colour.
    TextBox& set_plain(bool plain) { plain_ = plain; invalidate(); return *this; }
    TextBox& set_font(const Font* font) { font_ = font; invalidate(); return *this; }
    TextBox& set_text_color(Color color) { textColor_ = color; hasTextColor_ = true; invalidate(); return *this; }
    TextBox& set_strike(bool strike) { strike_ = strike; invalidate(); return *this; }
    // Shows the field as wrong (a red border); the message is the app's.
    TextBox& set_error(bool error) { error_ = error; invalidate(); return *this; }
    // A password: dots instead of the text, which cannot be copied out.
    TextBox& set_password(bool password) { password_ = password; scroll_ = 0; invalidate(); return *this; }
    void select_all();

    Callback<void(const char*)> on_change;
    Callback<void(const char*)> on_enter;
    // A key before the box handles it: true takes it (Notes: Enter, Backspace
    // on an empty line, Up and Down between lines).
    Callback<bool(const KeyEvent&)> on_key;
    std::size_t caret() const { return caret_; }
    void set_caret(std::size_t at) { caret_ = anchor_ = at > length_ ? length_ : at; invalidate(); }
    Callback<void(bool)> on_focus_change;

protected:
    void paint(Canvas& canvas) override;
    bool key_down(const KeyEvent& key) override;
    bool char_typed(const char* text) override;
    void mouse_down(const MouseEvent& mouse) override;
    void mouse_move(const MouseEvent& mouse) override;
    void focus_changed(bool focused) override;
    bool focusable() const override { return true; }

private:
    std::size_t index_at(int x) const;
    void move_caret(std::size_t to, bool extend);
    void erase_selection();
    void insert(const char* text);
    void keep_caret_visible();
    void changed();

    int text_left() const;
    // Where the text before byte `index` ends (dots in a password).
    int x_of(std::size_t index) const;

    char text_[kMaxLength + 1] = {};
    char placeholder_[64] = {};
    const Font* font_ = nullptr;
    bool plain_ = false;
    bool strike_ = false;
    Color textColor_ = {};
    bool hasTextColor_ = false;
    const Image* icon_ = nullptr;
    bool selectOnFocus_ = false;
    bool filled_ = false;
    bool error_ = false;
    bool password_ = false;
    bool justSelected_ = false;  // by taking the focus: that press keeps it
    std::size_t length_ = 0;
    std::size_t caret_ = 0;
    std::size_t anchor_ = 0;     // the other end of the selection
    int scroll_ = 0;             // pixels of text hidden on the left
};

class ScrollBar : public Control {
public:
    ScrollBar(Window* window, bool vertical = true);
    ScrollBar(Control* parent, bool vertical = true);
    // `total` units, of which `page` show at a time, the first at `value`.
    ScrollBar& set_range(int total, int page);
    ScrollBar& set_value(int value);
    int value() const { return value_; }
    int max_value() const { return total_ > page_ ? total_ - page_ : 0; }

    Callback<void(int)> on_scroll;

protected:
    void paint(Canvas& canvas) override;
    void mouse_down(const MouseEvent& mouse) override;
    void mouse_move(const MouseEvent& mouse) override;
    void mouse_up(const MouseEvent& mouse) override;
    bool wheel(int delta) override;

private:
    Rect thumb() const;
    int length() const;
    void scroll_to(int value);

    bool vertical_;
    int total_ = 0;
    int page_ = 0;
    int value_ = 0;
    int dragOffset_ = -1;        // pointer to thumb start while dragging
};

// Rows from callbacks, so a long list costs nothing: `row_text` names a row
// (for the default drawing and type-to-jump), or `draw_row` draws it.
// Arrows, Page Up/Down, Home/End, a letter jumps; Enter or a double click
// activates.
class ListBox : public Control {
public:
    ListBox(Window* window);
    ListBox(Control* parent);
    ListBox& set_count(int count);
    int count() const { return count_; }
    ListBox& set_selected(int row);
    int selected() const { return selected_; }
    // No row selected (set_selected picks row 0 for -1); on_select is not
    // called. For a list that shows where you are only some of the time.
    ListBox& clear_selection();
    // A side panel's list: the panel colour behind it, the selected item in
    // the accent without the marker.
    ListBox& set_sidebar(bool sidebar) { sidebar_ = sidebar; invalidate(); return *this; }
    void ensure_visible(int row);
    // Several rows at once (Windows' extended selection): a click marks one
    // row, Ctrl+click adds or takes one away, Shift+click and Shift+arrows
    // mark the range from the last plain click, Ctrl+A every row. selected()
    // is the row with the cursor; on_select follows every change.
    ListBox& set_multiple(bool multiple);
    bool multiple() const { return multiple_; }
    bool marked(int row) const;
    int marked_count() const;
    ListBox& mark_all();

    Callback<const char*(int)> row_text;
    Callback<void(Canvas&, int, const Rect&, bool)> draw_row;
    Callback<void(int)> on_select;
    Callback<void(int)> on_activate;

protected:
    void paint(Canvas& canvas) override;
    bool key_down(const KeyEvent& key) override;
    bool char_typed(const char* text) override;
    void mouse_down(const MouseEvent& mouse) override;
    bool wheel(int delta) override;
    void focus_changed(bool) override { invalidate(); }
    bool focusable() const override { return true; }
    void resized() override;

private:
    int visible_rows() const;
    void set_top(int top);
    void update_scroll_bar();

    void mark_only(int row);
    void mark_range(int from, int to);
    void move_cursor(int row, bool extend);
    bool shift_held() const;
    bool ctrl_held() const;

    ScrollBar scrollBar_;
    bool sidebar_ = false;
    bool multiple_ = false;
    int count_ = 0;
    int selected_ = -1;
    int top_ = 0;
    int anchor_ = -1;               // where a Shift range starts
    std::uint8_t* marks_ = nullptr; // a byte per row, when multiple_
    int marksSize_ = 0;
public:
    ~ListBox() override;
};

// A scrolling area: its children go in content(), which is as wide as the
// view and `content_height` tall; the view shows part of it, with an overlay
// scroll bar on the right. The wheel scrolls (unless a child takes it), and
// a control inside that takes the keyboard focus is scrolled into view.
class ScrollView : public Control {
public:
    explicit ScrollView(Window* window);
    explicit ScrollView(Control* parent);
    Control* content() { return &content_; }
    ScrollView& set_content_height(int height);
    int content_height() const { return contentHeight_; }
    ScrollView& scroll_to(int y);
    int scroll() const { return scroll_; }
    int max_scroll() const;
    // Scrolls as little as needed to show `rect` (content coordinates).
    void ensure_visible(const Rect& rect);

    Callback<void(int)> on_scroll;

protected:
    bool wheel(int delta) override;
    void resized() override;
    void child_focused(Control* control) override;

private:
    void place();

    Panel content_;
    ScrollBar bar_;
    int scroll_ = 0;
    int contentHeight_ = 0;
};

// A value from a range, dragged along a track (Aster's slider: the filled
// part in the accent, a round thumb). Left/Right or Up/Down step, Page
// Up/Down ten steps, Home/End the ends; the wheel steps too.
class Slider : public Control {
public:
    explicit Slider(Window* window);
    explicit Slider(Control* parent);
    Slider& set_range(int minimum, int maximum);
    Slider& set_step(int step) { step_ = step > 0 ? step : 1; return *this; }
    // Sets it without calling on_change.
    Slider& set_value(int value);
    int value() const { return value_; }
    bool dragging() const { return dragging_; }

    // While it moves (a drag, a key); on_release once a drag or key ends.
    Callback<void(int)> on_change;
    Callback<void(int)> on_release;

protected:
    void paint(Canvas& canvas) override;
    bool key_down(const KeyEvent& key) override;
    void mouse_down(const MouseEvent& mouse) override;
    void mouse_move(const MouseEvent& mouse) override;
    void mouse_up(const MouseEvent& mouse) override;
    bool wheel(int delta) override;
    void mouse_enter() override { invalidate(); }
    void mouse_leave() override { invalidate(); }
    void focus_changed(bool) override { invalidate(); }
    bool focusable() const override { return true; }
    Rect focus_ring(int* radius) const override;

private:
    int value_at(int x) const;
    int thumb_x() const;
    void change(int value, bool release);

    int minimum_ = 0;
    int maximum_ = 100;
    int step_ = 1;
    int value_ = 0;
    bool dragging_ = false;
};

class SelectList;

// A drop-down list of choices (a combo box that cannot be typed into): the
// field shows the chosen one; a click, Enter, Space or Alt+Down opens the
// list over the window (Window::open_popup), where Up/Down, a letter, Enter
// or a click choose and Escape or a click elsewhere close it. Up/Down on the
// closed field change the choice at once.
class Select : public Control {
public:
    static constexpr int kMaxItems = 32;

    explicit Select(Window* window);
    explicit Select(Control* parent);
    ~Select() override;
    Select& clear();
    Select& add(const char* text);
    int count() const { return count_; }
    const char* text(int index) const { return index >= 0 && index < count_ ? items_[index] : ""; }
    // Sets the choice without calling on_change (-1: none, the placeholder).
    Select& set_selected(int index);
    int selected() const { return selected_; }
    Select& set_placeholder(const char* text);
    bool is_open() const;

    Callback<void(int)> on_change;

protected:
    void paint(Canvas& canvas) override;
    bool key_down(const KeyEvent& key) override;
    void mouse_down(const MouseEvent& mouse) override;
    void mouse_enter() override { invalidate(); }
    void mouse_leave() override { invalidate(); }
    void focus_changed(bool) override { invalidate(); }
    bool focusable() const override { return true; }
    Rect focus_ring(int* radius) const override;

private:
    friend class SelectList;
    void open();
    void choose(int index);

    char items_[kMaxItems][64] = {};
    char placeholder_[64] = {};
    int count_ = 0;
    int selected_ = -1;
    SelectList* list_ = nullptr;
};

class ImageView : public Control {
public:
    enum class Fit : std::uint8_t { Contain, Cover, Center, Stretch };

    using Control::Control;
    // The image is not copied: it must outlive the view.
    ImageView& set_image(const Image* image) { image_ = image; scaled_.reset(); invalidate(); return *this; }
    ImageView& set_fit(Fit fit) { fit_ = fit; invalidate(); return *this; }

protected:
    void paint(Canvas& canvas) override;
    void theme_changed() override { scaled_.reset(); }

private:
    const Image* image_ = nullptr;
    Fit fit_ = Fit::Contain;
    Image scaled_;          // image_ at the size last drawn, made once
};

}
